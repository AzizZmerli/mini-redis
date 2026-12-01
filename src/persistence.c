/*
 * persistence.c
 * SAVE writes every key to a binary file, and the server loads it at startup.
 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "persistence.h"

Status save_database(HashTable *table, const char *filename)
{
    char temp_name[256];
    FileHeader header;
    SavedEntry record;
    FILE *fp;
    Entry *current;
    int i;
    int ok = 1;
    time_t now = time(NULL);

    /* We write to "dump.mrdb.tmp" first and rename it at the end.
       If the program crashes while saving, the old file is still fine. */
    snprintf(temp_name, sizeof(temp_name), "%s.tmp", filename);

    /* lock the table so nobody changes it while we save */
    pthread_mutex_lock(&table->lock);

    fp = fopen(temp_name, "wb");
    if (fp == NULL) {
        perror("fopen");
        pthread_mutex_unlock(&table->lock);
        return STATUS_FILE_ERROR;
    }

    /* header first: we don't know the final count yet, we fix it at the end */
    memset(&header, 0, sizeof(header));
    strcpy(header.tag, FILE_TAG);
    header.count = 0;
    if (fwrite(&header, sizeof(FileHeader), 1, fp) != 1) {
        ok = 0;
    }

    for (i = 0; i < NUM_BUCKETS && ok; i++) {
        for (current = table->buckets[i]; current != NULL; current = current->next) {
            if (current->expires_at != 0 && now >= current->expires_at) {
                continue;           /* don't save expired keys */
            }
            memset(&record, 0, sizeof(record));
            strcpy(record.key, current->key);
            strcpy(record.value, current->value);
            record.expires_at = (long long)current->expires_at;
            if (fwrite(&record, sizeof(SavedEntry), 1, fp) != 1) {
                ok = 0;
                break;
            }
            header.count++;
        }
    }

    /* go back to the start and write the real count */
    if (ok) {
        fseek(fp, 0, SEEK_SET);
        if (fwrite(&header, sizeof(FileHeader), 1, fp) != 1) {
            ok = 0;
        }
    }

    if (fclose(fp) != 0) {
        ok = 0;
    }
    pthread_mutex_unlock(&table->lock);

    if (!ok || rename(temp_name, filename) != 0) {
        perror("save_database");
        remove(temp_name);
        return STATUS_FILE_ERROR;
    }
    return STATUS_OK;
}

Status load_database(HashTable *table, const char *filename, int *loaded)
{
    FileHeader header;
    SavedEntry record;
    FILE *fp;
    int i;
    time_t now = time(NULL);

    *loaded = 0;
    errno = 0;
    fp = fopen(filename, "rb");
    if (fp == NULL) {
        if (errno == ENOENT) {
            return STATUS_OK;       /* first time: no file yet, start empty */
        }
        perror("fopen");
        return STATUS_FILE_ERROR;
    }

    /* check that this is really one of our files */
    if (fread(&header, sizeof(FileHeader), 1, fp) != 1 ||
        strncmp(header.tag, FILE_TAG, sizeof(header.tag)) != 0 ||
        header.count < 0) {
        printf("%s is not a Mini-Redis save file\n", filename);
        fclose(fp);
        return STATUS_FILE_ERROR;
    }

    for (i = 0; i < header.count; i++) {
        if (fread(&record, sizeof(SavedEntry), 1, fp) != 1) {
            printf("%s is shorter than expected (damaged?)\n", filename);
            fclose(fp);
            return STATUS_FILE_ERROR;
        }
        /* never trust a file: make sure the strings end with '\0' */
        record.key[MAX_KEY_LEN] = '\0';
        record.value[MAX_VALUE_LEN] = '\0';

        /* skip keys that expired while the server was off */
        if (record.expires_at != 0 && record.expires_at <= (long long)now) {
            continue;
        }
        if (ht_set(table, record.key, record.value, (time_t)record.expires_at) == STATUS_OK) {
            (*loaded)++;
        }
    }

    fclose(fp);
    return STATUS_OK;
}
