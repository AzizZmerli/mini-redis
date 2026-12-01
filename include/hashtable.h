/*
 * hashtable.h
 * A thread-safe hash table that maps string keys to string values.
 *
 * How it works:
 *   - An array of "buckets". Each bucket is a linked list of entries
 *     (this is called "separate chaining").
 *   - hash(key) & (capacity - 1) tells us which bucket a key goes in.
 *   - When the table gets too full, we double the number of buckets.
 *   - One mutex protects the whole table, so many client threads
 *     can use it safely at the same time (Module 5).
 *
 * Memory rule: every function that hands back a string gives the
 * caller its OWN copy. The caller must free() it.
 */
#ifndef HASHTABLE_H
#define HASHTABLE_H

#include <stddef.h>
#include <time.h>
#include <pthread.h>
#include "status.h"

/* One key/value pair. expires_at == 0 means "never expires". */
typedef struct Entry {
    char *key;
    char *value;
    time_t expires_at;
    struct Entry *next;      /* next entry in the same bucket */
} Entry;

typedef struct {
    Entry **buckets;         /* array of linked lists          */
    size_t capacity;         /* number of buckets (power of 2) */
    size_t count;            /* number of stored entries       */
    pthread_mutex_t lock;    /* protects everything above      */
} HashTable;

/* Function pointer type used by ht_foreach (e.g. to save to a file). */
typedef void (*EntryVisitor)(const char *key, const char *value,
                             time_t expires_at, void *user_data);

/* ---- Create / destroy ---- */
HashTable *ht_create(size_t initial_capacity);
void ht_destroy(HashTable *table);
void ht_clear(HashTable *table);

/* ---- Basic operations ---- */
Status ht_set(HashTable *table, const char *key, const char *value);
Status ht_set_with_expiry(HashTable *table, const char *key,
                          const char *value, time_t expires_at);
Status ht_get(HashTable *table, const char *key, char **out_value);
Status ht_delete(HashTable *table, const char *key);
int ht_exists(HashTable *table, const char *key);

/* ---- Numbers ---- */
Status ht_incr_by(HashTable *table, const char *key,
                  long long delta, long long *out_result);

/* ---- Expiration ---- */
Status ht_expire(HashTable *table, const char *key, long long seconds);
Status ht_ttl(HashTable *table, const char *key, long long *out_ttl);

/* ---- Whole table ---- */
size_t ht_count(HashTable *table);
char **ht_keys(HashTable *table, const char *pattern, size_t *out_count);
void ht_free_keys(char **keys, size_t count);
void ht_foreach(HashTable *table, EntryVisitor visit, void *user_data);

/* ---- Helpers (public so we can unit test them) ---- */
unsigned long ht_hash(const char *key);
int pattern_match(const char *pattern, const char *text);

#endif /* HASHTABLE_H */
