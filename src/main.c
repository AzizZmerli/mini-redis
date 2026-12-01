/*
 * main.c
 * Entry point of the Mini-Redis server.
 *
 * Usage: mini-redis-server [--host IP] [--port N] [--file PATH]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "config.h"
#include "hashtable.h"
#include "persistence.h"
#include "server.h"

static void print_usage(const char *program)
{
    printf("Usage: %s [options]\n", program);
    printf("  --host IP     address to listen on (default 127.0.0.1)\n");
    printf("  --port N      TCP port, 1-65535 (default %d)\n", DEFAULT_PORT);
    printf("  --file PATH   save file (default %s)\n", DEFAULT_SAVE_FILE);
    printf("  --help        show this message\n");
}

/* Converts text to a port number. Returns -1 if it is not valid. */
static int parse_port(const char *text)
{
    char *end = NULL;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0' || value < 1 || value > 65535) {
        return -1;
    }
    return (int)value;
}

int main(int argc, char *argv[])
{
    ServerConfig config = { "127.0.0.1", DEFAULT_PORT };
    const char *save_path = DEFAULT_SAVE_FILE;

    /* ---- Read command line arguments ---- */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return EXIT_SUCCESS;
        }
        if (i + 1 >= argc) {             /* every other option needs a value */
            fprintf(stderr, "Missing value for '%s'\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
        if (strcmp(argv[i], "--port") == 0) {
            config.port = parse_port(argv[++i]);
            if (config.port < 0) {
                fprintf(stderr, "Invalid port '%s'\n", argv[i]);
                return EXIT_FAILURE;
            }
        } else if (strcmp(argv[i], "--host") == 0) {
            config.host = argv[++i];
        } else if (strcmp(argv[i], "--file") == 0) {
            save_path = argv[++i];
        } else {
            fprintf(stderr, "Unknown option '%s'\n", argv[i]);
            print_usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    /* ---- Create the database and load the save file ---- */
    HashTable *table = ht_create(INITIAL_CAPACITY);
    if (table == NULL) {
        LOG_ERROR("could not allocate the hash table");
        return EXIT_FAILURE;
    }

    size_t loaded = 0;
    if (persistence_load(table, save_path, &loaded) != STATUS_OK) {
        LOG_ERROR("continuing with the %zu keys that could be loaded", loaded);
    }
    LOG_INFO("loaded %zu keys from '%s'", loaded, save_path);

    Database db = { table, save_path };

    /* ---- Serve clients until Ctrl+C ---- */
    int result = server_run(&db, &config);

    /* ---- Save on exit so no data is lost ---- */
    if (result == 0) {
        persistence_save(table, save_path);
    }

    /* Only free the table if no client thread can still be using it.
       Otherwise the operating system frees everything when we exit. */
    if (server_active_clients() == 0) {
        ht_destroy(table);
    }
    return (result == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
