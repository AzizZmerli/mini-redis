/*
 * client_main.c
 * mini-redis-cli: a small command line client for our server
 * (the client side of the client-server architecture, Module 6).
 *
 * Interactive mode:   ./mini-redis-cli
 * One command:        ./mini-redis-cli SET name Aziz
 * Other server:       ./mini-redis-cli --host 127.0.0.1 --port 6380
 *
 * Words can be quoted to include spaces:  SET msg "hello world"
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "config.h"
#include "protocol.h"

#define LINE_SIZE 4096

/* Buffered reader on top of a socket, so we can read line by line. */
typedef struct {
    int socket_fd;
    char data[READ_BUFFER_SIZE];
    size_t start;
    size_t end;
} Reader;

/* Returns the next byte from the socket, or -1 if the connection closed. */
static int reader_next_byte(Reader *reader)
{
    if (reader->start == reader->end) {
        ssize_t n;
        do {
            n = recv(reader->socket_fd, reader->data, sizeof reader->data, 0);
        } while (n < 0 && errno == EINTR);
        if (n <= 0) {
            return -1;
        }
        reader->start = 0;
        reader->end = (size_t)n;
    }
    return (unsigned char)reader->data[reader->start++];
}

/* Reads one line ending in \r\n (the \r\n is removed). Returns 0 on success. */
static int reader_line(Reader *reader, char *line, size_t size)
{
    size_t length = 0;
    int c;
    while ((c = reader_next_byte(reader)) != -1) {
        if (c == '\n') {
            if (length > 0 && line[length - 1] == '\r') {
                length--;
            }
            line[length] = '\0';
            return 0;
        }
        if (length + 1 < size) {
            line[length++] = (char)c;
        }
    }
    return -1;
}

/*
 * Reads one RESP reply and prints it the same way redis-cli does.
 * indent is used for nested arrays (recursive function).
 */
static int print_reply(Reader *reader, int indent)
{
    char line[LINE_SIZE];
    if (reader_line(reader, line, sizeof line) != 0) {
        return -1;
    }

    switch (line[0]) {
        case '+':
            printf("%s\n", line + 1);
            break;
        case '-':
            printf("(error) %s\n", line + 1);
            break;
        case ':':
            printf("(integer) %s\n", line + 1);
            break;
        case '$': {
            long length = strtol(line + 1, NULL, 10);
            if (length < 0) {
                printf("(nil)\n");
                break;
            }
            putchar('"');
            for (long i = 0; i < length; i++) {
                int c = reader_next_byte(reader);
                if (c == -1) {
                    return -1;
                }
                putchar(c);
            }
            printf("\"\n");
            reader_next_byte(reader);   /* skip \r */
            reader_next_byte(reader);   /* skip \n */
            break;
        }
        case '*': {
            long count = strtol(line + 1, NULL, 10);
            if (count <= 0) {
                printf("(empty array)\n");
                break;
            }
            for (long i = 0; i < count; i++) {
                printf("%*s%ld) ", i == 0 ? 0 : indent, "", i + 1);
                if (print_reply(reader, indent + 3) != 0) {
                    return -1;
                }
            }
            break;
        }
        default:
            printf("%s\n", line);
            break;
    }
    return 0;
}

/*
 * Splits a line into words. Text inside double quotes stays one word.
 * Writes '\0' into line and stores pointers to each word in words[].
 */
static int split_words(char *line, char *words[], int max_words)
{
    int count = 0;
    char *p = line;

    while (*p != '\0' && count < max_words) {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        if (*p == '"') {
            words[count++] = ++p;               /* word starts after the quote */
            while (*p != '\0' && *p != '"') {
                p++;
            }
        } else {
            words[count++] = p;
            while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') {
                p++;
            }
        }
        if (*p != '\0') {
            *p++ = '\0';                        /* end the word */
        }
    }
    return count;
}

/* Encodes the words as a RESP array, sends it, and prints the reply. */
static int send_command(int socket_fd, Reader *reader, int argc, char *argv[])
{
    Buffer out;
    buffer_init(&out);

    reply_array_header(&out, (size_t)argc);   /* same format for requests */
    for (int i = 0; i < argc; i++) {
        reply_bulk(&out, argv[i]);
    }

    size_t sent = 0;
    while (sent < out.length) {
        ssize_t n = send(socket_fd, out.data + sent, out.length - sent, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("send");
            buffer_free(&out);
            return -1;
        }
        sent += (size_t)n;
    }
    buffer_free(&out);
    return print_reply(reader, 0);
}

static int connect_to_server(const char *host, int port)
{
    struct sockaddr_in address;
    memset(&address, 0, sizeof address);
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)port);
    if (inet_pton(AF_INET, host, &address.sin_addr) != 1) {
        fprintf(stderr, "Invalid IPv4 address '%s'\n", host);
        return -1;
    }

    int socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0) {
        perror("socket");
        return -1;
    }
    if (connect(socket_fd, (struct sockaddr *)&address, sizeof address) < 0) {
        fprintf(stderr, "Could not connect to %s:%d: %s\n", host, port, strerror(errno));
        close(socket_fd);
        return -1;
    }
    return socket_fd;
}

int main(int argc, char *argv[])
{
    const char *host = "127.0.0.1";
    int port = DEFAULT_PORT;
    int first_word = 1;

    /* Options must come before the command words. */
    while (first_word + 1 < argc) {
        if (strcmp(argv[first_word], "--host") == 0) {
            host = argv[first_word + 1];
        } else if (strcmp(argv[first_word], "--port") == 0) {
            port = atoi(argv[first_word + 1]);
            if (port < 1 || port > 65535) {
                fprintf(stderr, "Invalid port '%s'\n", argv[first_word + 1]);
                return EXIT_FAILURE;
            }
        } else {
            break;
        }
        first_word += 2;
    }

    int socket_fd = connect_to_server(host, port);
    if (socket_fd < 0) {
        return EXIT_FAILURE;
    }

    Reader reader = { socket_fd, {0}, 0, 0 };
    int status = EXIT_SUCCESS;

    if (first_word < argc) {
        /* One-shot mode: the command is on the command line. */
        if (send_command(socket_fd, &reader, argc - first_word, argv + first_word) != 0) {
            status = EXIT_FAILURE;
        }
    } else {
        /* Interactive mode: read commands until "quit" or end of input. */
        char line[LINE_SIZE];
        char *words[MAX_ARGS];

        printf("%s:%d> ", host, port);
        fflush(stdout);
        while (fgets(line, sizeof line, stdin) != NULL) {
            int count = split_words(line, words, MAX_ARGS);
            if (count > 0) {
                if (send_command(socket_fd, &reader, count, words) != 0) {
                    fprintf(stderr, "Connection closed by server\n");
                    status = EXIT_FAILURE;
                    break;
                }
                if (strcmp(words[0], "quit") == 0 || strcmp(words[0], "QUIT") == 0) {
                    break;
                }
            }
            printf("%s:%d> ", host, port);
            fflush(stdout);
        }
    }

    close(socket_fd);
    return status;
}
