/*
 * server.h
 * The TCP server: accepts clients and gives each one its own thread
 * (Module 5 + Module 6).
 */
#ifndef SERVER_H
#define SERVER_H

#include "commands.h"

typedef struct {
    const char *host;    /* IP address to listen on, e.g. "127.0.0.1" */
    int port;            /* TCP port, e.g. 6379                        */
} ServerConfig;

/*
 * Starts listening and serves clients until Ctrl+C (SIGINT/SIGTERM).
 * Returns 0 after a clean shutdown, -1 if the server could not start.
 */
int server_run(Database *db, const ServerConfig *config);

/* Number of clients connected right now. */
int server_active_clients(void);

#endif /* SERVER_H */
