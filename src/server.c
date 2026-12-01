/*
 * server.c
 * Networking and threads.
 *
 *   main thread:    socket() -> bind() -> listen() -> loop { accept() }
 *   one per client: loop { recv() -> parse -> execute -> send() }
 *
 * All client threads share the same Database. The hash table has its
 * own mutex, so the threads never corrupt it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "server.h"
#include "protocol.h"
#include "config.h"

/* Set by the signal handler when the user presses Ctrl+C. */
static volatile sig_atomic_t stop_requested = 0;

/* How many clients are connected right now (shared between threads). */
static int active_clients = 0;
static pthread_mutex_t clients_lock = PTHREAD_MUTEX_INITIALIZER;

/* Everything a client thread needs. Allocated by main, freed by the thread. */
typedef struct {
    int socket_fd;
    Database *db;
    char address[INET_ADDRSTRLEN];
    int port;
} ClientInfo;

static void handle_signal(int signal_number)
{
    (void)signal_number;     /* unused */
    stop_requested = 1;      /* only async-signal-safe work in a handler */
}

/* send() may write fewer bytes than asked, so we loop until all are sent. */
static int send_all(int socket_fd, const char *data, size_t length)
{
    size_t sent = 0;
    while (sent < length) {
        ssize_t n = send(socket_fd, data + sent, length - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;    /* interrupted by a signal: try again */
            }
            return -1;
        }
        sent += (size_t)n;
    }
    return 0;
}

/* Changes the connected-clients counter safely. Returns the new value. */
static int change_client_count(int delta)
{
    pthread_mutex_lock(&clients_lock);
    active_clients += delta;
    int value = active_clients;
    pthread_mutex_unlock(&clients_lock);
    return value;
}

/* ------------------------------------------------------------------ */
/* Client thread                                                       */
/* ------------------------------------------------------------------ */

static void *client_thread(void *arg)
{
    ClientInfo *client = (ClientInfo *)arg;
    Buffer input, output;
    char chunk[READ_BUFFER_SIZE];
    int keep_going = 1;

    buffer_init(&input);
    buffer_init(&output);
    LOG_INFO("client %s:%d connected", client->address, client->port);

    while (keep_going) {
        ssize_t received = recv(client->socket_fd, chunk, sizeof chunk, 0);
        if (received < 0 && errno == EINTR) {
            continue;
        }
        if (received <= 0) {
            break;                    /* 0 = client closed, <0 = error */
        }

        if (buffer_append(&input, chunk, (size_t)received) != STATUS_OK) {
            break;
        }

        /* Protect the server from clients that send endless data. */
        if (input.length > MAX_REQUEST_SIZE) {
            reply_error(&output, "ERR request too large");
            keep_going = 0;
        }

        /* One recv() can contain several commands (or half of one). */
        while (keep_going && input.length > 0) {
            Request request;
            size_t consumed = 0;
            const char *error_message = NULL;
            ParseResult result = parse_request(input.data, input.length,
                                               &request, &consumed, &error_message);

            if (result == PARSE_INCOMPLETE) {
                break;                /* wait for more bytes */
            }
            if (result == PARSE_ERROR) {
                char message[160];
                snprintf(message, sizeof message, "ERR %s", error_message);
                reply_error(&output, message);
                keep_going = 0;       /* like Redis: close on protocol error */
                break;
            }

            LOG_DEBUG("command '%s' with %d args", request.argv[0], request.argc);
            if (execute_command(client->db, &request, &output) == RESULT_CLOSE) {
                keep_going = 0;
            }
            request_free(&request);
            buffer_consume(&input, consumed);
        }

        if (output.length > 0) {
            if (send_all(client->socket_fd, output.data, output.length) != 0) {
                break;
            }
            output.length = 0;        /* reuse the memory for the next reply */
        }
    }

    LOG_INFO("client %s:%d disconnected", client->address, client->port);
    close(client->socket_fd);
    buffer_free(&input);
    buffer_free(&output);
    free(client);
    change_client_count(-1);
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Listening socket and accept loop                                    */
/* ------------------------------------------------------------------ */

static int create_listen_socket(const ServerConfig *config)
{
    struct sockaddr_in address;
    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)config->port);   /* host -> network byte order */

    if (inet_pton(AF_INET, config->host, &address.sin_addr) != 1) {
        LOG_ERROR("invalid IPv4 address '%s'", config->host);
        return -1;
    }

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return -1;
    }

    /* Lets us restart the server right away on the same port. */
    int yes = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes) < 0) {
        perror("setsockopt");
        close(listen_fd);
        return -1;
    }

    if (bind(listen_fd, (struct sockaddr *)&address, sizeof address) < 0) {
        perror("bind");
        close(listen_fd);
        return -1;
    }

    if (listen(listen_fd, LISTEN_BACKLOG) < 0) {
        perror("listen");
        close(listen_fd);
        return -1;
    }
    return listen_fd;
}

static void install_signal_handlers(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof action);
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;   /* no SA_RESTART: accept() returns with EINTR */
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    /* Writing to a closed socket must not kill the whole server. */
    signal(SIGPIPE, SIG_IGN);
}

int server_active_clients(void)
{
    return change_client_count(0);
}

int server_run(Database *db, const ServerConfig *config)
{
    if (db == NULL || config == NULL) {
        return -1;
    }

    install_signal_handlers();

    int listen_fd = create_listen_socket(config);
    if (listen_fd < 0) {
        return -1;
    }
    LOG_INFO("Mini-Redis listening on %s:%d (press Ctrl+C to stop)",
             config->host, config->port);

    while (!stop_requested) {
        struct sockaddr_in client_address;
        socklen_t address_length = sizeof client_address;

        int client_fd = accept(listen_fd, (struct sockaddr *)&client_address,
                               &address_length);
        if (client_fd < 0) {
            if (errno == EINTR) {
                continue;            /* Ctrl+C: loop condition will stop us */
            }
            perror("accept");
            continue;
        }

        /* Refuse new clients when we are full (sanity limit). */
        if (change_client_count(+1) > MAX_CLIENTS) {
            const char *message = "-ERR max number of clients reached\r\n";
            send_all(client_fd, message, strlen(message));
            close(client_fd);
            change_client_count(-1);
            continue;
        }

        ClientInfo *client = malloc(sizeof(ClientInfo));
        if (client == NULL) {
            LOG_ERROR("out of memory, dropping client");
            close(client_fd);
            change_client_count(-1);
            continue;
        }
        client->socket_fd = client_fd;
        client->db = db;
        client->port = ntohs(client_address.sin_port);
        inet_ntop(AF_INET, &client_address.sin_addr, client->address, sizeof client->address);

        pthread_t thread;
        if (pthread_create(&thread, NULL, client_thread, client) != 0) {
            LOG_ERROR("could not create a thread for the client");
            close(client_fd);
            free(client);
            change_client_count(-1);
            continue;
        }
        /* Detached: the thread cleans itself up when it finishes. */
        pthread_detach(thread);
    }

    LOG_INFO("shutting down (%d clients still connected)", change_client_count(0));
    close(listen_fd);
    return 0;
}
