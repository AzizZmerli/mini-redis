/*
 * hashtable.c
 * Hash table with linked lists in each bucket.
 *
 * Every public function locks the mutex at the start and unlocks it
 * before returning. The static helpers expect the lock to be held already.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hashtable.h"

/* djb2 hash function.
   (hash << 5) + hash is the same as hash * 33, done with a bit shift (Module IV). */
unsigned long hash_key(const char *key)
{
    unsigned long hash = 5381;
    int i;

    for (i = 0; key[i] != '\0'; i++) {
        hash = (hash << 5) + hash + (unsigned char)key[i];
    }
    return hash;
}

/* NUM_BUCKETS is a power of two (1024 = 10000000000 in binary), so
   hash & (NUM_BUCKETS - 1) keeps only the last 10 bits.
   It gives the same result as hash % NUM_BUCKETS. */
static int bucket_index(const char *key)
{
    return (int)(hash_key(key) & (NUM_BUCKETS - 1));
}

static int is_expired(Entry *entry)
{
    return entry->expires_at != 0 && time(NULL) >= entry->expires_at;
}

/* Takes an entry out of its linked list and frees it. */
static void remove_entry(HashTable *table, int index, Entry *previous, Entry *entry)
{
    if (previous == NULL) {
        table->buckets[index] = entry->next;   /* it was the first one */
    } else {
        previous->next = entry->next;
    }
    free(entry);
    table->count--;
}

/* Looks for a key in its bucket. An expired key is deleted here
   and we answer as if it was never there. */
static Entry *find_entry(HashTable *table, const char *key)
{
    int index = bucket_index(key);
    Entry *previous = NULL;
    Entry *current = table->buckets[index];

    while (current != NULL) {
        if (strcmp(current->key, key) == 0) {
            if (is_expired(current)) {
                remove_entry(table, index, previous, current);
                return NULL;
            }
            return current;
        }
        previous = current;
        current = current->next;
    }
    return NULL;
}

/* Adds a new entry at the start of its bucket list. */
static Status insert_entry(HashTable *table, const char *key, const char *value, time_t expires_at)
{
    int index = bucket_index(key);
    Entry *entry = malloc(sizeof(Entry));

    if (entry == NULL) {
        return STATUS_NO_MEMORY;
    }
    strcpy(entry->key, key);
    strcpy(entry->value, value);
    entry->expires_at = expires_at;
    entry->next = table->buckets[index];
    table->buckets[index] = entry;
    table->count++;
    return STATUS_OK;
}

void ht_init(HashTable *table)
{
    int i;

    for (i = 0; i < NUM_BUCKETS; i++) {
        table->buckets[i] = NULL;
    }
    table->count = 0;
    pthread_mutex_init(&table->lock, NULL);
}

void ht_clear(HashTable *table)
{
    int i;

    pthread_mutex_lock(&table->lock);
    for (i = 0; i < NUM_BUCKETS; i++) {
        Entry *current = table->buckets[i];
        while (current != NULL) {
            Entry *next = current->next;
            free(current);
            current = next;
        }
        table->buckets[i] = NULL;
    }
    table->count = 0;
    pthread_mutex_unlock(&table->lock);
}

void ht_free(HashTable *table)
{
    ht_clear(table);
    pthread_mutex_destroy(&table->lock);
}

Status ht_set(HashTable *table, const char *key, const char *value, time_t expires_at)
{
    Entry *entry;
    Status status = STATUS_OK;

    if (strlen(key) > MAX_KEY_LEN || strlen(value) > MAX_VALUE_LEN) {
        return STATUS_TOO_LONG;
    }

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);
    if (entry != NULL) {
        strcpy(entry->value, value);        /* key exists: replace the value */
        entry->expires_at = expires_at;
    } else {
        status = insert_entry(table, key, value, expires_at);
    }
    pthread_mutex_unlock(&table->lock);
    return status;
}

/* value_out must have room for MAX_VALUE_LEN + 1 characters.
   We copy the value because another thread could change it after we unlock. */
Status ht_get(HashTable *table, const char *key, char *value_out)
{
    Entry *entry;
    Status status = STATUS_NOT_FOUND;

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);
    if (entry != NULL) {
        strcpy(value_out, entry->value);
        status = STATUS_OK;
    }
    pthread_mutex_unlock(&table->lock);
    return status;
}

/* Returns 1 if the key was deleted, 0 if it did not exist. */
int ht_delete(HashTable *table, const char *key)
{
    int index = bucket_index(key);
    Entry *previous = NULL;
    Entry *current;
    int deleted = 0;

    pthread_mutex_lock(&table->lock);
    current = table->buckets[index];
    while (current != NULL) {
        if (strcmp(current->key, key) == 0) {
            if (!is_expired(current)) {
                deleted = 1;
            }
            remove_entry(table, index, previous, current);
            break;
        }
        previous = current;
        current = current->next;
    }
    pthread_mutex_unlock(&table->lock);
    return deleted;
}

int ht_exists(HashTable *table, const char *key)
{
    int found;

    pthread_mutex_lock(&table->lock);
    found = (find_entry(table, key) != NULL);
    pthread_mutex_unlock(&table->lock);
    return found;
}

/* Reads the number, adds amount and writes it back, all while holding
   the lock. Without the lock two INCR at the same time could lose one. */
Status ht_incr(HashTable *table, const char *key, long long amount, long long *result)
{
    Entry *entry;
    long long number = 0;
    char text[32];
    Status status = STATUS_OK;

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);

    if (entry != NULL) {
        if (!is_number(entry->value)) {
            status = STATUS_NOT_INTEGER;
        } else {
            number = atoll(entry->value);
        }
    }

    if (status == STATUS_OK) {
        number = number + amount;
        if (number > MAX_NUMBER || number < -MAX_NUMBER) {
            status = STATUS_OUT_OF_RANGE;
        }
    }

    if (status == STATUS_OK) {
        snprintf(text, sizeof(text), "%lld", number);
        if (entry != NULL) {
            strcpy(entry->value, text);     /* keeps its expiry time */
        } else {
            status = insert_entry(table, key, text, 0);
        }
        *result = number;
    }

    pthread_mutex_unlock(&table->lock);
    return status;
}

/* Returns 1 if the key exists (and now expires), 0 if not.
   Like Redis, a time of 0 or less deletes the key right away. */
int ht_expire(HashTable *table, const char *key, long long seconds)
{
    Entry *entry;
    int found = 0;

    if (seconds <= 0) {
        return ht_delete(table, key);
    }

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);
    if (entry != NULL) {
        entry->expires_at = time(NULL) + seconds;
        found = 1;
    }
    pthread_mutex_unlock(&table->lock);
    return found;
}

/* Seconds left before the key expires.
   Same answers as Redis: -2 if the key does not exist, -1 if it never expires. */
long long ht_ttl(HashTable *table, const char *key)
{
    Entry *entry;
    long long ttl = -2;

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);
    if (entry != NULL) {
        if (entry->expires_at == 0) {
            ttl = -1;
        } else {
            ttl = (long long)(entry->expires_at - time(NULL));
        }
    }
    pthread_mutex_unlock(&table->lock);
    return ttl;
}

/* Number of keys that have not expired. */
int ht_count(HashTable *table)
{
    int i;
    int total = 0;
    Entry *current;

    pthread_mutex_lock(&table->lock);
    for (i = 0; i < NUM_BUCKETS; i++) {
        for (current = table->buckets[i]; current != NULL; current = current->next) {
            if (!is_expired(current)) {
                total++;
            }
        }
    }
    pthread_mutex_unlock(&table->lock);
    return total;
}

/* Copies the keys that match pattern into keys[]. Returns how many. */
int ht_keys(HashTable *table, const char *pattern, char keys[][MAX_KEY_LEN + 1], int max_keys)
{
    int i;
    int found = 0;
    Entry *current;

    pthread_mutex_lock(&table->lock);
    for (i = 0; i < NUM_BUCKETS && found < max_keys; i++) {
        for (current = table->buckets[i]; current != NULL && found < max_keys; current = current->next) {
            if (!is_expired(current) && match_pattern(pattern, current->key)) {
                strcpy(keys[found], current->key);
                found++;
            }
        }
    }
    pthread_mutex_unlock(&table->lock);
    return found;
}

/* Pattern matching for KEYS, written with recursion (Recursion session).
     *  matches any group of characters (also none)
     ?  matches exactly one character
   Example: "user:*" matches "user:1" and "user:42". */
int match_pattern(const char *pattern, const char *text)
{
    /* base case: end of the pattern, the text must also be finished */
    if (*pattern == '\0') {
        return *text == '\0';
    }

    if (*pattern == '*') {
        /* try "* matches nothing", then "* eats one more character" */
        if (match_pattern(pattern + 1, text)) {
            return 1;
        }
        if (*text != '\0' && match_pattern(pattern, text + 1)) {
            return 1;
        }
        return 0;
    }

    if (*text != '\0' && (*pattern == '?' || *pattern == *text)) {
        return match_pattern(pattern + 1, text + 1);
    }
    return 0;
}
