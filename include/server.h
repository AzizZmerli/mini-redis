/* server.h - the TCP server (Module VI) that uses the thread pool (Module V) */
#ifndef SERVER_H
#define SERVER_H

#include "hashtable.h"
#include "thread_pool.h"

/* Serves clients until one sends SHUTDOWN. Returns 0 if ok, -1 on error. */
int run_server(HashTable *table, ThreadPool *pool);

/* Prints one line of the server log (safe to call from any thread) */
void log_line(const char *text);

#endif
