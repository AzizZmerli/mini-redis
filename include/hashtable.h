/* hashtable.h - the database: an array of buckets, each one a linked list.
   One mutex protects the table because many threads use it. */
#ifndef HASHTABLE_H
#define HASHTABLE_H

#include <time.h>
#include <pthread.h>
#include "config.h"

typedef enum {                  /* return codes (enum + typedef, Module IV) */
    STATUS_OK, STATUS_NOT_FOUND, STATUS_NO_MEMORY,
    STATUS_NOT_INTEGER, STATUS_TOO_LONG, STATUS_FILE_ERROR
} Status;

typedef struct Entry {
    char key[MAX_KEY_LEN + 1];
    char value[MAX_VALUE_LEN + 1];
    time_t expires_at;          /* 0 = never expires */
    struct Entry *next;         /* next entry in the same bucket */
} Entry;

typedef struct {
    Entry *buckets[NUM_BUCKETS];
    pthread_mutex_t lock;
} HashTable;

void ht_init(HashTable *table);
void ht_free(HashTable *table);
Status ht_set(HashTable *table, const char *key, const char *value, time_t expires_at);
Status ht_get(HashTable *table, const char *key, char *value_out);
int ht_delete(HashTable *table, const char *key);
Status ht_incr(HashTable *table, const char *key, long long *result);
long long ht_ttl(HashTable *table, const char *key);
int ht_keys(HashTable *table, const char *pattern, char *out, int out_size);

unsigned long hash_key(const char *key);
int match_pattern(const char *pattern, const char *text);
int is_number(const char *text);    /* 1 if text is like "42" or "-7" */

#endif
