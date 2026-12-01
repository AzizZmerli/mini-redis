/*
 * main.c
 * Starts the Mini-Redis server.
 * Usage: ./mini-redis-server [port]
 */
#include <stdio.h>
#include <stdlib.h>
#include "config.h"
#include "hashtable.h"
#include "persistence.h"
#include "thread_pool.h"
#include "server.h"

/* Big structs, so we keep them outside main's stack */
static HashTable table;
static ThreadPool pool;

int main(int argc, char *argv[])
{
    int port = SERVER_PORT;
    int loaded = 0;
    Database db;
    char message[100];

    if (argc > 2) {
        printf("Usage: %s [port]\n", argv[0]);
        return 1;
    }
    if (argc == 2) {
        if (!is_number(argv[1]) || atoi(argv[1]) < 1 || atoi(argv[1]) > 65535) {
            printf("Invalid port: %s (use a number from 1 to 65535)\n", argv[1]);
            return 1;
        }
        port = atoi(argv[1]);
    }

    /* 1. the database, with the keys saved last time */
    ht_init(&table);
    if (load_database(&table, SAVE_FILE, &loaded) != STATUS_OK) {
        printf("Warning: could not load %s, starting empty\n", SAVE_FILE);
    }
    snprintf(message, sizeof(message), "loaded %d keys from %s", loaded, SAVE_FILE);
    log_line(message);

    db.table = &table;
    db.save_file = SAVE_FILE;

    /* 2. the worker threads */
    if (pool_start(&pool) != 0) {
        ht_free(&table);
        return 1;
    }

    /* 3. serve clients until someone sends SHUTDOWN */
    if (run_server(&db, port, &pool) != 0) {
        pool_stop(&pool);
        ht_free(&table);
        return 1;
    }

    log_line("waiting for the worker threads to finish...");
    pool_stop(&pool);
    ht_free(&table);
    log_line("bye");
    return 0;
}
