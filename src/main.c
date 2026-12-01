/* main.c - starts the Mini-Redis server */
#include <stdio.h>
#include "hashtable.h"
#include "persistence.h"
#include "thread_pool.h"
#include "server.h"

static HashTable table;     /* big structs: global instead of on the stack */
static ThreadPool pool;

int main(void)
{
    char message[64];
    int loaded = 0;

    ht_init(&table);
    if (load_database(&table, SAVE_FILE, &loaded) != STATUS_OK) {
        printf("warning: could not read %s completely\n", SAVE_FILE);
    }
    snprintf(message, sizeof(message), "loaded %d keys from %s", loaded, SAVE_FILE);
    log_line(message);

    if (pool_start(&pool) != 0 || run_server(&table, &pool) != 0) {
        return 1;
    }

    /* SHUTDOWN already saved the data. Ending main also ends the worker threads. */
    log_line("bye");
    return 0;
}
