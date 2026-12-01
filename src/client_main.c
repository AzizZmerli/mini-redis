/*
 * client_main.c
 * mini-redis-cli: the client side (Module VI).
 *
 *   ./mini-redis-cli                  type commands, one per line
 *   ./mini-redis-cli -p 6380          use another port
 *   ./mini-redis-cli SET name Aziz    run one command and exit
 *
 * Use quotes for values with spaces:  SET msg "hello world"
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "config.h"

#define LINE_SIZE 1024

/* Reads one line from the server, one byte at a time, until '\n'.
   The "\r\n" at the end is removed. Returns 0 if ok, -1 if the server closed. */
static int read_line(int sock, char *line, int size)
{
    int length = 0;
    char c;

    while (recv(sock, &c, 1, 0) == 1) {
        if (c == '\n') {
            if (length > 0 && line[length - 1] == '\r') {
                length--;
            }
            line[length] = '\0';
            return 0;
        }
        if (length < size - 1) {
            line[length] = c;
            length++;
        }
    }
    return -1;
}

/* Reads one reply and prints it like redis-cli does.
   For a list (*) it calls itself once per element: recursion. */
static int print_reply(int sock)
{
    char line[LINE_SIZE];
    int count;
    int i;

    if (read_line(sock, line, sizeof(line)) != 0) {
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
        case '$':
            if (atoi(line + 1) < 0) {
                printf("(nil)\n");
            } else {
                if (read_line(sock, line, sizeof(line)) != 0) {
                    return -1;
                }
                printf("\"%s\"\n", line);
            }
            break;
        case '*':
            count = atoi(line + 1);
            if (count == 0) {
                printf("(empty list)\n");
            }
            for (i = 0; i < count; i++) {
                printf("%d) ", i + 1);
                if (print_reply(sock) != 0) {
                    return -1;
                }
            }
            break;
        default:
            printf("%s\n", line);
    }
    return 0;
}

/* Splits a line into words. Text "between quotes" stays one word.
   Writes '\0' into line and puts a pointer to each word in words[]. */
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
            p++;
            words[count++] = p;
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
            *p = '\0';
            p++;
        }
    }
    return count;
}

/* Turns the words into a RESP request, sends it and prints the reply */
static int send_command(int sock, int count, char *words[])
{
    char request[INPUT_SIZE];
    int length = 0;
    int i;

    length += snprintf(request + length, sizeof(request) - length, "*%d\r\n", count);
    for (i = 0; i < count; i++) {
        if (length >= (int)sizeof(request)) {
            break;
        }
        length += snprintf(request + length, sizeof(request) - length,
                           "$%d\r\n%s\r\n", (int)strlen(words[i]), words[i]);
    }
    if (length >= (int)sizeof(request)) {
        printf("(error) command is too long\n");
        return 0;
    }

    if (send(sock, request, length, 0) != length) {
        perror("send() failed");
        return -1;
    }
    return print_reply(sock);
}

static int connect_to_server(int port)
{
    int sock;
    struct sockaddr_in address;

    sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket() failed");
        return -1;
    }

    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = inet_addr("127.0.0.1");
    address.sin_port = htons(port);

    if (connect(sock, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("connect() failed (is the server running?)");
        close(sock);
        return -1;
    }
    return sock;
}

static int is_quit(const char *word)
{
    return strcmp(word, "QUIT") == 0 || strcmp(word, "quit") == 0 ||
           strcmp(word, "SHUTDOWN") == 0 || strcmp(word, "shutdown") == 0;
}

int main(int argc, char *argv[])
{
    int port = SERVER_PORT;
    int first = 1;
    int sock;
    int count;
    char line[LINE_SIZE];
    char *words[MAX_ARGS];

    if (argc >= 3 && strcmp(argv[1], "-p") == 0) {
        port = atoi(argv[2]);
        first = 3;
    }

    sock = connect_to_server(port);
    if (sock < 0) {
        return 1;
    }

    /* one command on the command line: run it and exit */
    if (first < argc) {
        if (argc - first > MAX_ARGS) {
            printf("(error) too many words (max %d)\n", MAX_ARGS);
            close(sock);
            return 1;
        }
        count = send_command(sock, argc - first, argv + first);
        close(sock);
        return count == 0 ? 0 : 1;
    }

    /* otherwise: read commands from the keyboard */
    printf("Connected to Mini-Redis on port %d. Type HELP for the commands.\n", port);
    while (1) {
        printf("mini-redis> ");
        fflush(stdout);
        if (fgets(line, sizeof(line), stdin) == NULL) {
            break;                  /* Ctrl+D */
        }
        count = split_words(line, words, MAX_ARGS);
        if (count == 0) {
            continue;
        }
        if (send_command(sock, count, words) != 0) {
            printf("Lost connection to the server\n");
            break;
        }
        if (is_quit(words[0])) {
            break;
        }
    }

    close(sock);
    return 0;
}
