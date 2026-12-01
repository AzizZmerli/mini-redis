/* server.c
   main thread:   socket, bind, listen, then loop { select, accept, add to pool }
   worker thread: loop { read a line, run the command, send the reply } */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "server.h"
#include "commands.h"
#include "protocol.h"

static HashTable *db;                       /* the table every worker uses */
static int running = 1;                     /* set to 0 by SHUTDOWN */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t print_lock = PTHREAD_MUTEX_INITIALIZER;

void log_line(const char *text)
{
    pthread_mutex_lock(&print_lock);        /* so two threads don't mix their lines */
    printf("[server] %s\n", text);
    fflush(stdout);
    pthread_mutex_unlock(&print_lock);
}

/* Runs inside a worker thread: one call = one client */
static void handle_client(void *arg)
{
    int sock = *(int *)arg;
    char line[LINE_SIZE];
    char reply[REPLY_SIZE];
    char message[64];
    CommandResult result = KEEP_GOING;
    int length;

    free(arg);
    snprintf(message, sizeof(message), "client on socket %d connected", sock);
    log_line(message);

    while (result == KEEP_GOING) {
        length = read_line(sock, line, sizeof(line));
        if (length < 0) {
            break;                          /* the client left */
        }
        if (length == LINE_SIZE) {
            snprintf(reply, sizeof(reply), "(error) line too long");
        } else {
            DEBUG_PRINT(line);
            result = execute_command(db, line, reply, sizeof(reply));
        }
        if (send_line(sock, reply) < 0) {
            break;
        }
    }

    if (result == STOP_SERVER) {
        log_line("SHUTDOWN received, database saved");
        pthread_mutex_lock(&lock);
        running = 0;
        pthread_mutex_unlock(&lock);
    }
    snprintf(message, sizeof(message), "client on socket %d disconnected", sock);
    log_line(message);
    close(sock);
}

int run_server(HashTable *table, ThreadPool *pool)
{
    struct sockaddr_in address;
    struct timeval timeout;
    fd_set ready;
    int server_socket, yes = 1, keep_running;
    int *client_socket;
    char message[64];

    db = table;
    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        perror("socket() failed");
        return -1;
    }
    /* lets us restart the server right away on the same port */
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = inet_addr("127.0.0.1");   /* only this computer */
    address.sin_port = htons(PORT);

    if (bind(server_socket, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind() failed");
        return -1;
    }
    if (listen(server_socket, MAXPENDING) < 0) {
        perror("listen() failed");
        return -1;
    }
    snprintf(message, sizeof(message), "listening on 127.0.0.1:%d with %d worker threads", PORT, POOL_SIZE);
    log_line(message);

    while (1) {
        pthread_mutex_lock(&lock);          /* "running" is shared with the workers */
        keep_running = running;
        pthread_mutex_unlock(&lock);
        if (!keep_running) {
            break;
        }

        /* select() waits at most 1 second, then we check "running" again.
           accept() alone would wait forever and never see SHUTDOWN. */
        FD_ZERO(&ready);
        FD_SET(server_socket, &ready);
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;
        if (select(server_socket + 1, &ready, NULL, NULL, &timeout) <= 0) {
            continue;
        }

        client_socket = malloc(sizeof(int));    /* the worker frees it */
        if (client_socket == NULL) {
            continue;
        }
        *client_socket = accept(server_socket, NULL, NULL);
        if (*client_socket < 0) {
            perror("accept() failed");
            free(client_socket);
            continue;
        }
#ifdef SO_NOSIGPIPE
        yes = 1;
        setsockopt(*client_socket, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));   /* macOS */
#endif
        pool_add_task(pool, handle_client, client_socket);
    }

    close(server_socket);
    return 0;
}
