/*
 * hashtable.c
 * Every public function locks the mutex first and unlocks it before returning.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hashtable.h"

/* djb2 hash: (hash << 5) + hash is hash * 33 with a bit shift (Module IV) */
unsigned long hash_key(const char *key)
{
    unsigned long hash = 5381;
    int i;

    for (i = 0; key[i] != '\0'; i++) {
        hash = (hash << 5) + hash + (unsigned char)key[i];
    }
    return hash;
}

/* NUM_BUCKETS is a power of two, so & (NUM_BUCKETS - 1) gives the same as % NUM_BUCKETS */
static int bucket_of(const char *key)
{
    return (int)(hash_key(key) & (NUM_BUCKETS - 1));
}

static int is_expired(Entry *e)
{
    return e->expires_at != 0 && time(NULL) >= e->expires_at;
}

/* Removes a key from its bucket's linked list. The caller holds the lock. */
static int remove_entry(HashTable *table, const char *key)
{
    int index = bucket_of(key);
    Entry *previous = NULL;
    Entry *current = table->buckets[index];

    while (current != NULL && strcmp(current->key, key) != 0) {
        previous = current;
        current = current->next;
    }
    if (current == NULL) {
        return 0;
    }
    if (previous == NULL) {
        table->buckets[index] = current->next;   /* it was the first one */
    } else {
        previous->next = current->next;
    }
    free(current);
    return 1;
}

/* Looks for a key. If it has expired we delete it and return NULL.
   The caller holds the lock. */
static Entry *find_entry(HashTable *table, const char *key)
{
    Entry *e;

    for (e = table->buckets[bucket_of(key)]; e != NULL; e = e->next) {
        if (strcmp(e->key, key) == 0) {
            if (is_expired(e)) {
                remove_entry(table, key);
                return NULL;
            }
            return e;
        }
    }
    return NULL;
}

void ht_init(HashTable *table)
{
    int i;
    for (i = 0; i < NUM_BUCKETS; i++) {
        table->buckets[i] = NULL;
    }
    pthread_mutex_init(&table->lock, NULL);
}

void ht_free(HashTable *table)
{
    int i;
    Entry *current, *next;

    for (i = 0; i < NUM_BUCKETS; i++) {
        for (current = table->buckets[i]; current != NULL; current = next) {
            next = current->next;
            free(current);
        }
        table->buckets[i] = NULL;
    }
    pthread_mutex_destroy(&table->lock);
}

/* Adds a new empty entry at the start of its bucket's list.
   The caller must already hold the lock. */
static Entry *add_entry(HashTable *table, const char *key)
{
    int index = bucket_of(key);
    Entry *entry = malloc(sizeof(Entry));

    if (entry == NULL) {
        return NULL;
    }
    strcpy(entry->key, key);
    entry->value[0] = '\0';
    entry->expires_at = 0;
    entry->next = table->buckets[index];
    table->buckets[index] = entry;
    return entry;
}

Status ht_set(HashTable *table, const char *key, const char *value, time_t expires_at)
{
    Entry *entry;

    if (strlen(key) > MAX_KEY_LEN || strlen(value) > MAX_VALUE_LEN) {
        return STATUS_TOO_LONG;
    }

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);
    if (entry == NULL) {
        entry = add_entry(table, key);
    }
    if (entry == NULL) {
        pthread_mutex_unlock(&table->lock);
        return STATUS_NO_MEMORY;
    }
    strcpy(entry->value, value);
    entry->expires_at = expires_at;
    pthread_mutex_unlock(&table->lock);
    return STATUS_OK;
}

/* value_out needs room for MAX_VALUE_LEN + 1 chars */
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

/* Returns 1 if the key was deleted, 0 if it did not exist */
int ht_delete(HashTable *table, const char *key)
{
    int deleted = 0;

    pthread_mutex_lock(&table->lock);
    if (find_entry(table, key) != NULL) {        /* expired keys count as missing */
        deleted = remove_entry(table, key);
    }
    pthread_mutex_unlock(&table->lock);
    return deleted;
}

/* Adds 1 to a number. Read, add and write all happen while we hold the lock,
   so two clients doing INCR at the same time can't lose an update. */
Status ht_incr(HashTable *table, const char *key, long long *result)
{
    Entry *entry;
    Status status = STATUS_OK;

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);
    if (entry == NULL) {
        entry = add_entry(table, key);      /* a new counter starts at 0 */
        if (entry != NULL) {
            strcpy(entry->value, "0");
        }
    }

    if (entry == NULL) {
        status = STATUS_NO_MEMORY;
    } else if (!is_number(entry->value)) {
        status = STATUS_NOT_INTEGER;
    } else {
        *result = atoll(entry->value) + 1;
        snprintf(entry->value, sizeof(entry->value), "%lld", *result);
    }
    pthread_mutex_unlock(&table->lock);
    return status;
}

/* Seconds left: -1 if the key never expires, -2 if it does not exist (like Redis) */
long long ht_ttl(HashTable *table, const char *key)
{
    Entry *entry;
    long long ttl = -2;

    pthread_mutex_lock(&table->lock);
    entry = find_entry(table, key);
    if (entry != NULL) {
        ttl = (entry->expires_at == 0) ? -1 : (long long)(entry->expires_at - time(NULL));
    }
    pthread_mutex_unlock(&table->lock);
    return ttl;
}

/* Writes the keys that match pattern into out, separated by spaces.
   Returns how many keys were found. */
int ht_keys(HashTable *table, const char *pattern, char *out, int out_size)
{
    int i;
    int count = 0;
    Entry *e;

    out[0] = '\0';
    pthread_mutex_lock(&table->lock);
    for (i = 0; i < NUM_BUCKETS; i++) {
        for (e = table->buckets[i]; e != NULL; e = e->next) {
            if (!is_expired(e) && match_pattern(pattern, e->key) &&
                (int)(strlen(out) + strlen(e->key) + 2) < out_size) {
                if (count > 0) {
                    strcat(out, " ");
                }
                strcat(out, e->key);
                count++;
            }
        }
    }
    pthread_mutex_unlock(&table->lock);
    return count;
}

/* Recursive pattern matching for KEYS (Recursion session):
   '*' matches any group of characters, '?' matches one character */
int match_pattern(const char *pattern, const char *text)
{
    if (*pattern == '\0') {
        return *text == '\0';               /* base case */
    }
    if (*pattern == '*') {
        return match_pattern(pattern + 1, text) ||
               (*text != '\0' && match_pattern(pattern, text + 1));
    }
    if (*text != '\0' && (*pattern == '?' || *pattern == *text)) {
        return match_pattern(pattern + 1, text + 1);
    }
    return 0;
}

int is_number(const char *text)
{
    int i = (text[0] == '-') ? 1 : 0;

    if (text[i] == '\0') {
        return 0;
    }
    for (; text[i] != '\0'; i++) {
        if (text[i] < '0' || text[i] > '9' || i > 15) {
            return 0;                   /* not a digit, or too many digits */
        }
    }
    return 1;
}
