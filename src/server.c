/*
 * server.c
 * main thread:   socket -> bind -> listen -> loop { select -> accept -> add task }
 * worker thread: loop { recv -> parse -> execute -> send }
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/time.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "server.h"
#include "protocol.h"

/* If the client closes while we send, Linux would kill the whole server
   with a signal (SIGPIPE). MSG_NOSIGNAL turns that off. macOS does not have
   it, so there we use the SO_NOSIGPIPE socket option instead (see below). */
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif

/* Shared between threads, so protected by a mutex */
static int server_running = 1;
static int next_client_id = 1;
static pthread_mutex_t server_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t print_lock = PTHREAD_MUTEX_INITIALIZER;

/* What each worker gets for its client */
typedef struct {
    int socket;
    int id;
    Database *db;
} ClientInfo;

void log_line(const char *text)
{
    /* the lock stops two threads from mixing their lines */
    pthread_mutex_lock(&print_lock);
    printf("[server] %s\n", text);
    fflush(stdout);
    pthread_mutex_unlock(&print_lock);
}

static int is_running(void)
{
    int running;
    pthread_mutex_lock(&server_lock);
    running = server_running;
    pthread_mutex_unlock(&server_lock);
    return running;
}

static void stop_running(void)
{
    pthread_mutex_lock(&server_lock);
    server_running = 0;
    pthread_mutex_unlock(&server_lock);
}

/* send() can send less than we asked, so we loop until everything is sent */
static int send_all(int sock, const char *data, int length)
{
    int sent = 0;
    int n;

    while (sent < length) {
        n = send(sock, data + sent, length - sent, SEND_FLAGS);
        if (n <= 0) {
            return -1;
        }
        sent = sent + n;
    }
    return 0;
}

/* Removes the first count bytes from the buffer (they were processed) */
static void remove_bytes(char *buffer, int *used, int count)
{
    int i;
    for (i = count; i < *used; i++) {
        buffer[i - count] = buffer[i];
    }
    *used = *used - count;
}

/* This runs inside a worker thread of the pool, one call per client */
static void handle_client(void *arg)
{
    ClientInfo *client = (ClientInfo *)arg;
    char buffer[INPUT_SIZE];
    int used = 0;
    int keep_going = 1;
    int n;
    int consumed;
    CommandResult result;
    const char *error;
    char message[100];
    Request request;
    Reply reply;

    snprintf(message, sizeof(message), "client %d connected", client->id);
    log_line(message);

    while (keep_going) {
        n = recv(client->socket, buffer + used, INPUT_SIZE - used, 0);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            /* no data for 1 second (SO_RCVTIMEO): check if the server is stopping */
            if (!is_running()) {
                break;
            }
            continue;
        }
        if (n <= 0) {
            break;                  /* client disconnected (0) or error (-1) */
        }
        used = used + n;

        /* one recv() can contain several requests, or only half of one */
        while (keep_going) {
            error = NULL;
            consumed = parse_request(buffer, used, &request, &error);
            if (consumed == 0) {
                break;              /* incomplete: wait for more bytes */
            }

            reply_init(&reply);
            if (consumed < 0) {
                reply_error(&reply, error);
                keep_going = 0;     /* invalid data: we close this client */
            } else {
                DEBUG_PRINT(request.argv[0]);
                result = execute_command(client->db, &request, &reply);
                if (result == CLOSE_CLIENT) {
                    keep_going = 0;
                }
                if (result == STOP_SERVER) {
                    log_line("SHUTDOWN received, database saved");
                    stop_running();
                    keep_going = 0;
                }
                remove_bytes(buffer, &used, consumed);
            }

            if (send_all(client->socket, reply.data, reply.length) < 0) {
                keep_going = 0;
            }
        }

        /* buffer full but still no complete request: too big for us */
        if (keep_going && used == INPUT_SIZE) {
            reply_init(&reply);
            reply_error(&reply, "request too big");
            send_all(client->socket, reply.data, reply.length);
            keep_going = 0;
        }
    }

    snprintf(message, sizeof(message), "client %d disconnected", client->id);
    log_line(message);
    close(client->socket);
    free(client);
}

static int create_server_socket(int port)
{
    int server_socket;
    int yes = 1;
    struct sockaddr_in address;

    server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        perror("socket() failed");
        return -1;
    }

    /* lets us restart the server right away on the same port */
    if (setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes)) < 0) {
        perror("setsockopt() failed");
        close(server_socket);
        return -1;
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = inet_addr("127.0.0.1");   /* only this computer can connect */
    address.sin_port = htons(port);

    if (bind(server_socket, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("bind() failed");
        close(server_socket);
        return -1;
    }
    if (listen(server_socket, MAXPENDING) < 0) {
        perror("listen() failed");
        close(server_socket);
        return -1;
    }
    return server_socket;
}

int run_server(Database *db, int port, ThreadPool *pool)
{
    int server_socket;
    int client_socket;
    struct sockaddr_in client_address;
    socklen_t address_length;
    struct timeval timeout;
    struct timeval recv_timeout;
    fd_set ready;
    ClientInfo *client;
    char message[100];

    server_socket = create_server_socket(port);
    if (server_socket < 0) {
        return -1;
    }

    snprintf(message, sizeof(message), "listening on 127.0.0.1:%d with %d worker threads",
             port, POOL_SIZE);
    log_line(message);

    while (is_running()) {
        /* select() waits at most 1 second for a new client, so we can
           check server_running regularly (accept() alone would block forever) */
        FD_ZERO(&ready);
        FD_SET(server_socket, &ready);
        timeout.tv_sec = 1;
        timeout.tv_usec = 0;

        if (select(server_socket + 1, &ready, NULL, NULL, &timeout) <= 0) {
            continue;               /* nobody connected during this second */
        }

        address_length = sizeof(client_address);
        client_socket = accept(server_socket, (struct sockaddr *)&client_address, &address_length);
        if (client_socket < 0) {
            perror("accept() failed");
            continue;
        }

        /* recv() gives up after 1 second without data, so workers can
           also notice when the server is stopping */
        recv_timeout.tv_sec = 1;
        recv_timeout.tv_usec = 0;
        setsockopt(client_socket, SOL_SOCKET, SO_RCVTIMEO, &recv_timeout, sizeof(recv_timeout));
#ifdef SO_NOSIGPIPE
        {
            int yes = 1;
            setsockopt(client_socket, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes));
        }
#endif

        client = malloc(sizeof(ClientInfo));
        if (client == NULL) {
            close(client_socket);
            continue;
        }
        client->socket = client_socket;
        client->db = db;
        pthread_mutex_lock(&server_lock);
        client->id = next_client_id;
        next_client_id++;
        pthread_mutex_unlock(&server_lock);

        pool_add_task(pool, handle_client, client);
    }

    close(server_socket);
    return 0;
}
