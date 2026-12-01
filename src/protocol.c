/* protocol.c - reading and writing lines on a socket, used by server and client */
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include "config.h"
#include "protocol.h"

/* If the other side closes while we send, Linux would kill our program with
   SIGPIPE. MSG_NOSIGNAL turns that off. macOS doesn't have it (Module III #ifdef). */
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif

int read_line(int sock, char *line, int size)
{
    int length = 0;
    int too_long = 0;
    char c;

    /* one byte at a time: simple, and we never read past the '\n' */
    while (recv(sock, &c, 1, 0) == 1) {
        if (c == '\n') {
            line[length] = '\0';
            return too_long ? LINE_SIZE : length;
        }
        if (length < size - 1) {
            line[length] = c;
            length++;
        } else {
            too_long = 1;               /* keep reading until '\n', but drop it */
        }
    }
    return -1;
}

int send_line(int sock, const char *text)
{
    char buffer[REPLY_SIZE + 1];
    int length = snprintf(buffer, sizeof(buffer), "%s\n", text);

    return send(sock, buffer, length, SEND_FLAGS) == length ? 0 : -1;
}

/* We don't use strtok() here: it keeps a hidden static pointer between calls,
   so two worker threads using it at the same time would mix up their lines. */
int split_words(char *line, char *words[], int max_words)
{
    int count = 0;
    char *p = line;

    while (*p != '\0') {
        while (*p == ' ') {
            p++;                                /* skip spaces */
        }
        if (*p == '\0') {
            break;
        }
        if (count == max_words) {
            return max_words + 1;               /* too many words */
        }
        words[count++] = p;                     /* a word starts here */
        while (*p != '\0' && *p != ' ') {
            p++;
        }
        if (*p == ' ') {
            *p = '\0';                          /* end the word */
            p++;
        }
    }
    return count;
}
