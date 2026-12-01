/*
 * persistence.h
 * Saving the database to a binary file and loading it back (Module III).
 *
 * File layout:
 *     FileHeader              (tag "MREDIS1" + number of records)
 *     SavedEntry  x count     (one fixed-size struct per key)
 * Same idea as the fwrite/fread "Book" example in the Module III notes.
 */
#ifndef PERSISTENCE_H
#define PERSISTENCE_H

#include "hashtable.h"

#define FILE_TAG "MREDIS1"

typedef struct {
    char tag[8];
    int count;
} FileHeader;

typedef struct {
    char key[MAX_KEY_LEN + 1];
    char value[MAX_VALUE_LEN + 1];
    long long expires_at;
} SavedEntry;

Status save_database(HashTable *table, const char *filename);
Status load_database(HashTable *table, const char *filename, int *loaded);

#endif
