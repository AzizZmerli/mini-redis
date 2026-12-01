/* persistence.c - SAVE writes every key to a file, the server loads it at startup */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "persistence.h"

Status save_database(HashTable *table, const char *filename)
{
    FileHeader header = { "MREDIS1", 0 };
    SavedEntry record;
    Entry *e;
    FILE *fp;
    int i;

    pthread_mutex_lock(&table->lock);       /* nobody may change the table while we save */
    fp = fopen("dump.tmp", "wb");           /* write a temporary file first */
    if (fp == NULL) {
        perror("fopen");
        pthread_mutex_unlock(&table->lock);
        return STATUS_FILE_ERROR;
    }

    fwrite(&header, sizeof(FileHeader), 1, fp);   /* the count is fixed below */
    for (i = 0; i < NUM_BUCKETS; i++) {
        for (e = table->buckets[i]; e != NULL; e = e->next) {
            if (e->expires_at != 0 && time(NULL) >= e->expires_at) {
                continue;                           /* don't save expired keys */
            }
            memset(&record, 0, sizeof(record));
            strcpy(record.key, e->key);
            strcpy(record.value, e->value);
            record.expires_at = e->expires_at;
            fwrite(&record, sizeof(SavedEntry), 1, fp);
            header.count++;
        }
    }
    fseek(fp, 0, SEEK_SET);                       /* go back and write the real count */
    fwrite(&header, sizeof(FileHeader), 1, fp);
    pthread_mutex_unlock(&table->lock);

    /* only replace the old file if everything was written,
       so a crash in the middle can't destroy our saved data */
    i = ferror(fp);
    if (fclose(fp) != 0 || i != 0 || rename("dump.tmp", filename) != 0) {
        perror("save_database");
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

    *loaded = 0;
    fp = fopen(filename, "rb");
    if (fp == NULL) {
        /* no file the first time we start: that's fine */
        return (errno == ENOENT) ? STATUS_OK : STATUS_FILE_ERROR;
    }

    if (fread(&header, sizeof(FileHeader), 1, fp) != 1 || strncmp(header.tag, "MREDIS1", 8) != 0) {
        printf("%s is not a Mini-Redis file\n", filename);
        fclose(fp);
        return STATUS_FILE_ERROR;
    }

    for (i = 0; i < header.count; i++) {
        if (fread(&record, sizeof(SavedEntry), 1, fp) != 1) {
            break;                                  /* file is shorter than expected */
        }
        record.key[MAX_KEY_LEN] = '\0';             /* never trust a file */
        record.value[MAX_VALUE_LEN] = '\0';
        if (record.expires_at != 0 && time(NULL) >= record.expires_at) {
            continue;                               /* expired while we were off */
        }
        if (ht_set(table, record.key, record.value, (time_t)record.expires_at) == STATUS_OK) {
            (*loaded)++;
        }
    }
    fclose(fp);
    return (i == header.count) ? STATUS_OK : STATUS_FILE_ERROR;
}
