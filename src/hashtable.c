/*
 * hashtable.c
 * Implementation of the thread-safe hash table.
 *
 * Convention used in this file:
 *   - Public functions (ht_...) lock the mutex, call a helper, unlock.
 *   - Helpers ending in _locked assume the mutex is ALREADY held.
 *   This keeps every lock/unlock pair in one easy-to-check place.
 */
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <limits.h>
#include "hashtable.h"
#include "config.h"

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

/* Our own strdup (strdup is not part of standard C99). */
static char *copy_string(const char *source)
{
    size_t length = strlen(source) + 1;   /* +1 for the '\0' */
    char *copy = malloc(length);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, source, length);
    return copy;
}

/*
 * djb2 hash function by Dan Bernstein.
 * (hash << 5) + hash is the same as hash * 33, but uses a bit shift
 * (bit manipulation, Module 4).
 */
unsigned long ht_hash(const char *key)
{
    unsigned long hash = 5381;
    int c;
    while ((c = (unsigned char)*key++) != 0) {
        hash = ((hash << 5) + hash) + (unsigned long)c;
    }
    return hash;
}

/*
 * Because capacity is a power of two, "hash % capacity" can be
 * replaced by the faster "hash & (capacity - 1)".
 * Example: capacity 16 -> mask 0b1111 keeps only the last 4 bits.
 */
static size_t bucket_index(unsigned long hash, size_t capacity)
{
    return (size_t)(hash & (capacity - 1));
}

/* Round up to the next power of two using bit tricks. */
static size_t next_power_of_two(size_t n)
{
    size_t power = 1;
    while (power < n) {
        power <<= 1;
    }
    return power;
}

static int is_expired(const Entry *entry, time_t now)
{
    return entry->expires_at != 0 && now >= entry->expires_at;
}

static void free_entry(Entry *entry)
{
    free(entry->key);
    free(entry->value);
    free(entry);
}

/*
 * Simple glob matching used by the KEYS command.
 *   *  matches any number of characters (also zero)
 *   ?  matches exactly one character
 * Recursive version: short and easy to follow.
 */
int pattern_match(const char *pattern, const char *text)
{
    if (*pattern == '\0') {
        return *text == '\0';
    }
    if (*pattern == '*') {
        /* Either '*' matches nothing, or it eats one character of text. */
        return pattern_match(pattern + 1, text) ||
               (*text != '\0' && pattern_match(pattern, text + 1));
    }
    if (*text != '\0' && (*pattern == '?' || *pattern == *text)) {
        return pattern_match(pattern + 1, text + 1);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Internal helpers (mutex must already be held)                       */
/* ------------------------------------------------------------------ */

/*
 * Finds a live entry. If the entry exists but has expired, it is
 * removed right here ("lazy expiration", the same idea Redis uses).
 */
static Entry *find_locked(HashTable *table, const char *key)
{
    size_t index = bucket_index(ht_hash(key), table->capacity);
    Entry *previous = NULL;
    Entry *current = table->buckets[index];
    time_t now = time(NULL);

    while (current != NULL) {
        if (strcmp(current->key, key) == 0) {
            if (is_expired(current, now)) {
                if (previous == NULL) {
                    table->buckets[index] = current->next;
                } else {
                    previous->next = current->next;
                }
                free_entry(current);
                table->count--;
                return NULL;
            }
            return current;
        }
        previous = current;
        current = current->next;
    }
    return NULL;
}

/* Doubles the number of buckets and moves every entry to its new bucket. */
static Status grow_locked(HashTable *table)
{
    size_t new_capacity = table->capacity * 2;
    Entry **new_buckets = calloc(new_capacity, sizeof(Entry *));
    if (new_buckets == NULL) {
        return STATUS_NO_MEMORY;
    }

    for (size_t i = 0; i < table->capacity; i++) {
        Entry *current = table->buckets[i];
        while (current != NULL) {
            Entry *next = current->next;
            size_t index = bucket_index(ht_hash(current->key), new_capacity);
            current->next = new_buckets[index];   /* insert at head */
            new_buckets[index] = current;
            current = next;
        }
    }

    free(table->buckets);
    table->buckets = new_buckets;
    table->capacity = new_capacity;
    LOG_DEBUG("hash table grew to %zu buckets", new_capacity);
    return STATUS_OK;
}

static Status set_locked(HashTable *table, const char *key,
                         const char *value, time_t expires_at)
{
    Entry *existing = find_locked(table, key);

    if (existing != NULL) {
        /* Key already there: just replace the value. */
        char *new_value = copy_string(value);
        if (new_value == NULL) {
            return STATUS_NO_MEMORY;
        }
        free(existing->value);
        existing->value = new_value;
        existing->expires_at = expires_at;
        return STATUS_OK;
    }

    /* Grow first if the table is getting too full. */
    if ((double)(table->count + 1) / (double)table->capacity > MAX_LOAD_FACTOR) {
        if (grow_locked(table) != STATUS_OK) {
            return STATUS_NO_MEMORY;
        }
    }

    Entry *entry = malloc(sizeof(Entry));
    if (entry == NULL) {
        return STATUS_NO_MEMORY;
    }
    entry->key = copy_string(key);
    entry->value = copy_string(value);
    if (entry->key == NULL || entry->value == NULL) {
        free(entry->key);      /* free(NULL) is safe */
        free(entry->value);
        free(entry);
        return STATUS_NO_MEMORY;
    }
    entry->expires_at = expires_at;

    size_t index = bucket_index(ht_hash(key), table->capacity);
    entry->next = table->buckets[index];
    table->buckets[index] = entry;
    table->count++;
    return STATUS_OK;
}

/* Walks the whole table and removes every expired entry. */
static void purge_expired_locked(HashTable *table)
{
    time_t now = time(NULL);
    for (size_t i = 0; i < table->capacity; i++) {
        Entry **link = &table->buckets[i];   /* pointer to pointer trick */
        while (*link != NULL) {
            Entry *current = *link;
            if (is_expired(current, now)) {
                *link = current->next;
                free_entry(current);
                table->count--;
            } else {
                link = &current->next;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

HashTable *ht_create(size_t initial_capacity)
{
    if (initial_capacity == 0) {
        initial_capacity = INITIAL_CAPACITY;
    }

    HashTable *table = malloc(sizeof(HashTable));
    if (table == NULL) {
        return NULL;
    }

    table->capacity = next_power_of_two(initial_capacity);
    table->count = 0;
    table->buckets = calloc(table->capacity, sizeof(Entry *)); /* all NULL */
    if (table->buckets == NULL) {
        free(table);
        return NULL;
    }

    if (pthread_mutex_init(&table->lock, NULL) != 0) {
        free(table->buckets);
        free(table);
        return NULL;
    }
    return table;
}

void ht_clear(HashTable *table)
{
    if (table == NULL) {
        return;
    }
    pthread_mutex_lock(&table->lock);
    for (size_t i = 0; i < table->capacity; i++) {
        Entry *current = table->buckets[i];
        while (current != NULL) {
            Entry *next = current->next;
            free_entry(current);
            current = next;
        }
        table->buckets[i] = NULL;
    }
    table->count = 0;
    pthread_mutex_unlock(&table->lock);
}

void ht_destroy(HashTable *table)
{
    if (table == NULL) {
        return;
    }
    ht_clear(table);
    pthread_mutex_destroy(&table->lock);
    free(table->buckets);
    free(table);
}

Status ht_set(HashTable *table, const char *key, const char *value)
{
    return ht_set_with_expiry(table, key, value, 0);
}

Status ht_set_with_expiry(HashTable *table, const char *key,
                          const char *value, time_t expires_at)
{
    if (table == NULL || key == NULL || value == NULL) {
        return STATUS_INVALID_ARG;
    }
    pthread_mutex_lock(&table->lock);
    Status status = set_locked(table, key, value, expires_at);
    pthread_mutex_unlock(&table->lock);
    return status;
}

Status ht_get(HashTable *table, const char *key, char **out_value)
{
    if (table == NULL || key == NULL || out_value == NULL) {
        return STATUS_INVALID_ARG;
    }
    *out_value = NULL;

    pthread_mutex_lock(&table->lock);
    Status status = STATUS_NOT_FOUND;
    Entry *entry = find_locked(table, key);
    if (entry != NULL) {
        /* Return a copy: another thread could change the original
           right after we unlock. */
        *out_value = copy_string(entry->value);
        status = (*out_value != NULL) ? STATUS_OK : STATUS_NO_MEMORY;
    }
    pthread_mutex_unlock(&table->lock);
    return status;
}

Status ht_delete(HashTable *table, const char *key)
{
    if (table == NULL || key == NULL) {
        return STATUS_INVALID_ARG;
    }

    pthread_mutex_lock(&table->lock);
    Status status = STATUS_NOT_FOUND;
    /* find_locked first so an expired key counts as "not found". */
    if (find_locked(table, key) != NULL) {
        size_t index = bucket_index(ht_hash(key), table->capacity);
        Entry **link = &table->buckets[index];
        while (*link != NULL) {
            if (strcmp((*link)->key, key) == 0) {
                Entry *victim = *link;
                *link = victim->next;
                free_entry(victim);
                table->count--;
                status = STATUS_OK;
                break;
            }
            link = &(*link)->next;
        }
    }
    pthread_mutex_unlock(&table->lock);
    return status;
}

int ht_exists(HashTable *table, const char *key)
{
    if (table == NULL || key == NULL) {
        return 0;
    }
    pthread_mutex_lock(&table->lock);
    int found = (find_locked(table, key) != NULL);
    pthread_mutex_unlock(&table->lock);
    return found;
}

/*
 * Reads the current value as a number, adds delta, writes it back.
 * Everything happens while holding the lock, so two clients running
 * INCR at the same time can never lose an update (no data race).
 */
Status ht_incr_by(HashTable *table, const char *key,
                  long long delta, long long *out_result)
{
    if (table == NULL || key == NULL || out_result == NULL) {
        return STATUS_INVALID_ARG;
    }

    pthread_mutex_lock(&table->lock);
    Status status = STATUS_OK;
    long long current = 0;
    time_t expires_at = 0;
    Entry *entry = find_locked(table, key);

    if (entry != NULL) {
        char *end = NULL;
        errno = 0;
        current = strtoll(entry->value, &end, 10);
        if (errno != 0 || end == entry->value || *end != '\0') {
            status = STATUS_NOT_INTEGER;
        }
        expires_at = entry->expires_at;   /* INCR keeps the TTL */
    }

    if (status == STATUS_OK) {
        if ((delta > 0 && current > LLONG_MAX - delta) ||
            (delta < 0 && current < LLONG_MIN - delta)) {
            status = STATUS_OVERFLOW;
        }
    }

    if (status == STATUS_OK) {
        char buffer[32];
        current += delta;
        snprintf(buffer, sizeof buffer, "%lld", current);
        status = set_locked(table, key, buffer, expires_at);
        if (status == STATUS_OK) {
            *out_result = current;
        }
    }

    pthread_mutex_unlock(&table->lock);
    return status;
}

Status ht_expire(HashTable *table, const char *key, long long seconds)
{
    if (table == NULL || key == NULL) {
        return STATUS_INVALID_ARG;
    }
    if (seconds <= 0) {
        /* Same as Redis: a TTL of zero or less deletes the key now. */
        return ht_delete(table, key);
    }

    pthread_mutex_lock(&table->lock);
    Status status = STATUS_NOT_FOUND;
    Entry *entry = find_locked(table, key);
    if (entry != NULL) {
        entry->expires_at = time(NULL) + (time_t)seconds;
        status = STATUS_OK;
    }
    pthread_mutex_unlock(&table->lock);
    return status;
}

/* out_ttl: seconds left, or -1 if the key never expires. */
Status ht_ttl(HashTable *table, const char *key, long long *out_ttl)
{
    if (table == NULL || key == NULL || out_ttl == NULL) {
        return STATUS_INVALID_ARG;
    }

    pthread_mutex_lock(&table->lock);
    Status status = STATUS_NOT_FOUND;
    Entry *entry = find_locked(table, key);
    if (entry != NULL) {
        if (entry->expires_at == 0) {
            *out_ttl = -1;
        } else {
            *out_ttl = (long long)(entry->expires_at - time(NULL));
        }
        status = STATUS_OK;
    }
    pthread_mutex_unlock(&table->lock);
    return status;
}

size_t ht_count(HashTable *table)
{
    if (table == NULL) {
        return 0;
    }
    pthread_mutex_lock(&table->lock);
    purge_expired_locked(table);
    size_t count = table->count;
    pthread_mutex_unlock(&table->lock);
    return count;
}

/*
 * Returns a malloc'ed array of copied keys that match the pattern.
 * Free it with ht_free_keys(). Returns NULL if nothing matched or
 * if memory ran out (*out_count is 0 in both cases).
 */
char **ht_keys(HashTable *table, const char *pattern, size_t *out_count)
{
    if (out_count != NULL) {
        *out_count = 0;
    }
    if (table == NULL || pattern == NULL || out_count == NULL) {
        return NULL;
    }

    pthread_mutex_lock(&table->lock);
    purge_expired_locked(table);

    char **keys = NULL;
    if (table->count > 0) {
        keys = malloc(table->count * sizeof(char *));
    }

    size_t found = 0;
    if (keys != NULL) {
        for (size_t i = 0; i < table->capacity; i++) {
            for (Entry *e = table->buckets[i]; e != NULL; e = e->next) {
                if (pattern_match(pattern, e->key)) {
                    char *copy = copy_string(e->key);
                    if (copy != NULL) {
                        keys[found++] = copy;
                    }
                }
            }
        }
    }
    pthread_mutex_unlock(&table->lock);

    if (found == 0) {
        free(keys);
        return NULL;
    }
    *out_count = found;
    return keys;
}

void ht_free_keys(char **keys, size_t count)
{
    if (keys == NULL) {
        return;
    }
    for (size_t i = 0; i < count; i++) {
        free(keys[i]);
    }
    free(keys);
}

/* Calls visit() once for every live entry (used by persistence.c). */
void ht_foreach(HashTable *table, EntryVisitor visit, void *user_data)
{
    if (table == NULL || visit == NULL) {
        return;
    }
    pthread_mutex_lock(&table->lock);
    purge_expired_locked(table);
    for (size_t i = 0; i < table->capacity; i++) {
        for (Entry *e = table->buckets[i]; e != NULL; e = e->next) {
            visit(e->key, e->value, e->expires_at, user_data);
        }
    }
    pthread_mutex_unlock(&table->lock);
}
