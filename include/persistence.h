/*
 * persistence.h
 * Saving the database to a file and loading it back (Module 3).
 *
 * File format (text header + length-prefixed records):
 *
 *     MINIREDIS 1\n
 *     <key length> <value length> <expires_at>\n
 *     <key bytes>\n
 *     <value bytes>\n
 *     ... one record per key ...
 *
 * Storing the lengths first means keys and values may contain spaces
 * or newlines without breaking the file.
 */
#ifndef PERSISTENCE_H
#define PERSISTENCE_H

#include <stddef.h>
#include "hashtable.h"
#include "status.h"

#define PERSISTENCE_HEADER "MINIREDIS 1\n"

/* Writes every live key to path. Safe to call from several threads. */
Status persistence_save(HashTable *table, const char *path);

/*
 * Loads keys from path into table. A missing file is NOT an error
 * (first start of the server): it returns STATUS_OK with 0 keys.
 */
Status persistence_load(HashTable *table, const char *path, size_t *out_loaded);

#endif /* PERSISTENCE_H */
