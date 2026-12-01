/*
 * hashtable.h
 * The database: a hash table that maps keys to values.
 *
 * It is an array of buckets. Each bucket is a linked list of entries,
 * so two keys that land in the same bucket are just chained together.
 * One mutex protects the table because many threads use it (Module V).
 */
#ifndef HASHTABLE_H
#define HASHTABLE_H

#include <time.h>
#include <pthread.h>
#include "config.h"
#include "status.h"

typedef struct Entry {
    char key[MAX_KEY_LEN + 1];
    char value[MAX_VALUE_LEN + 1];
    time_t expires_at;          /* 0 means the key never expires */
    struct Entry *next;         /* next entry in the same bucket */
} Entry;

typedef struct {
    Entry *buckets[NUM_BUCKETS];
    int count;                  /* number of entries stored */
    pthread_mutex_t lock;
} HashTable;

void ht_init(HashTable *table);
void ht_clear(HashTable *table);
void ht_free(HashTable *table);

Status ht_set(HashTable *table, const char *key, const char *value, time_t expires_at);
Status ht_get(HashTable *table, const char *key, char *value_out);
int ht_delete(HashTable *table, const char *key);
int ht_exists(HashTable *table, const char *key);
Status ht_incr(HashTable *table, const char *key, long long amount, long long *result);
int ht_expire(HashTable *table, const char *key, long long seconds);
long long ht_ttl(HashTable *table, const char *key);
int ht_count(HashTable *table);
int ht_keys(HashTable *table, const char *pattern, char keys[][MAX_KEY_LEN + 1], int max_keys);

unsigned long hash_key(const char *key);
int match_pattern(const char *pattern, const char *text);

#endif
