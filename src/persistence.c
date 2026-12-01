/*
 * persistence.c
 * Implementation of SAVE (write to disk) and loading on startup.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include "persistence.h"
#include "config.h"

/* Only one thread may write the save file at a time. */
static pthread_mutex_t save_lock = PTHREAD_MUTEX_INITIALIZER;

/* Data passed to the visitor function through the void* parameter. */
typedef struct {
    FILE *file;
    int failed;      /* set to 1 if any write fails */
} SaveContext;

/* Called by ht_foreach() once for every key (function pointer). */
static void write_entry(const char *key, const char *value,
                        time_t expires_at, void *user_data)
{
    SaveContext *ctx = (SaveContext *)user_data;
    if (ctx->failed) {
        return;
    }

    size_t key_length = strlen(key);
    size_t value_length = strlen(value);

    if (fprintf(ctx->file, "%zu %zu %ld\n", key_length, value_length, (long)expires_at) < 0 ||
        fwrite(key, 1, key_length, ctx->file) != key_length ||
        fputc('\n', ctx->file) == EOF ||
        fwrite(value, 1, value_length, ctx->file) != value_length ||
        fputc('\n', ctx->file) == EOF) {
        ctx->failed = 1;
    }
}

Status persistence_save(HashTable *table, const char *path)
{
    if (table == NULL || path == NULL) {
        return STATUS_INVALID_ARG;
    }

    /*
     * We write to "<path>.tmp" first and rename it at the end.
     * rename() replaces the old file in one step, so if the server
     * crashes in the middle of a save, the old file is still intact.
     */
    char temp_path[512];
    int written = snprintf(temp_path, sizeof temp_path, "%s.tmp", path);
    if (written < 0 || (size_t)written >= sizeof temp_path) {
        return STATUS_INVALID_ARG;   /* path too long */
    }

    pthread_mutex_lock(&save_lock);

    Status status = STATUS_OK;
    FILE *file = fopen(temp_path, "wb");
    if (file == NULL) {
        LOG_ERROR("cannot open '%s' for writing: %s", temp_path, strerror(errno));
        pthread_mutex_unlock(&save_lock);
        return STATUS_IO_ERROR;
    }

    SaveContext ctx = { file, 0 };
    if (fputs(PERSISTENCE_HEADER, file) == EOF) {
        ctx.failed = 1;
    }
    ht_foreach(table, write_entry, &ctx);

    if (fclose(file) != 0) {
        ctx.failed = 1;
    }

    if (ctx.failed) {
        LOG_ERROR("writing '%s' failed: %s", temp_path, strerror(errno));
        remove(temp_path);
        status = STATUS_IO_ERROR;
    } else if (rename(temp_path, path) != 0) {
        LOG_ERROR("cannot rename '%s' to '%s': %s", temp_path, path, strerror(errno));
        remove(temp_path);
        status = STATUS_IO_ERROR;
    } else {
        LOG_INFO("database saved to '%s'", path);
    }

    pthread_mutex_unlock(&save_lock);
    return status;
}

/* Reads exactly length bytes plus the '\n' after them into a new string. */
static char *read_field(FILE *file, size_t length)
{
    char *text = malloc(length + 1);
    if (text == NULL) {
        return NULL;
    }
    if (fread(text, 1, length, file) != length || fgetc(file) != '\n') {
        free(text);
        return NULL;
    }
    text[length] = '\0';
    return text;
}

Status persistence_load(HashTable *table, const char *path, size_t *out_loaded)
{
    if (table == NULL || path == NULL || out_loaded == NULL) {
        return STATUS_INVALID_ARG;
    }
    *out_loaded = 0;

    errno = 0;
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        if (errno == ENOENT) {
            return STATUS_OK;        /* no save file yet: start empty */
        }
        LOG_ERROR("cannot open '%s': %s", path, strerror(errno));
        return STATUS_IO_ERROR;
    }

    /* Sanity check: is this really one of our files? */
    char header[32];
    if (fgets(header, sizeof header, file) == NULL ||
        strcmp(header, PERSISTENCE_HEADER) != 0) {
        LOG_ERROR("'%s' is not a Mini-Redis save file", path);
        fclose(file);
        return STATUS_IO_ERROR;
    }

    Status status = STATUS_OK;
    time_t now = time(NULL);
    size_t key_length, value_length;
    long expires_at;

    while (fscanf(file, "%zu %zu %ld", &key_length, &value_length, &expires_at) == 3) {
        /* Never trust lengths read from a file. */
        if (fgetc(file) != '\n' ||
            key_length == 0 || key_length > MAX_ARG_LENGTH ||
            value_length > MAX_ARG_LENGTH) {
            status = STATUS_IO_ERROR;
            break;
        }

        char *key = read_field(file, key_length);
        char *value = (key != NULL) ? read_field(file, value_length) : NULL;
        if (key == NULL || value == NULL) {
            free(key);
            status = STATUS_IO_ERROR;
            break;
        }

        /* Skip keys that expired while the server was off. */
        if (expires_at == 0 || (time_t)expires_at > now) {
            if (ht_set_with_expiry(table, key, value, (time_t)expires_at) == STATUS_OK) {
                (*out_loaded)++;
            }
        }
        free(key);
        free(value);
    }

    if (status == STATUS_OK && !feof(file)) {
        status = STATUS_IO_ERROR;    /* stopped early: file is damaged */
    }
    if (status != STATUS_OK) {
        LOG_ERROR("'%s' looks corrupted, loaded %zu keys before the error",
                  path, *out_loaded);
    }

    fclose(file);
    return status;
}
