/*
 * server.h
 * The TCP server (Module VI) that hands each client to the thread pool (Module V).
 */
#ifndef SERVER_H
#define SERVER_H

#include "commands.h"
#include "thread_pool.h"

/* Runs until a client sends SHUTDOWN. Returns 0 if ok, -1 on error. */
int run_server(Database *db, int port, ThreadPool *pool);

/* Prints one line of the server log (safe to call from any thread). */
void log_line(const char *text);

#endif
