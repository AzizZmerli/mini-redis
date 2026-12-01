/* persistence.h - saving to a binary file and loading it back (Module III).
   File = one FileHeader, then one SavedEntry per key, like the "Book" example. */
#ifndef PERSISTENCE_H
#define PERSISTENCE_H

#include "hashtable.h"

typedef struct {
    char tag[8];                /* "MREDIS1", to recognise our files */
    int count;                  /* number of SavedEntry after the header */
} FileHeader;

typedef struct {
    char key[MAX_KEY_LEN + 1];
    char value[MAX_VALUE_LEN + 1];
    long long expires_at;
} SavedEntry;

Status save_database(HashTable *table, const char *filename);
Status load_database(HashTable *table, const char *filename, int *loaded);

#endif
