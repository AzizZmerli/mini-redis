/*
 * protocol.c
 * The client decides every length in a request, so we check every
 * number before we copy anything. A bad request must never crash the server.
 */
#include <stdio.h>
#include <string.h>
#include "protocol.h"

/*
 * Reads a number followed by \r\n, starting at position pos.
 * Returns the position right after \r\n, 0 if the data is not complete yet,
 * or -1 if it is not a valid number.
 */
static int read_number(const char *buf, int len, int pos, int *number)
{
    int value = 0;
    int digits = 0;
    int negative = 0;

    if (pos < len && buf[pos] == '-') {
        negative = 1;
        pos++;
    }
    while (pos < len && buf[pos] >= '0' && buf[pos] <= '9') {
        value = value * 10 + (buf[pos] - '0');
        digits++;
        pos++;
        if (digits > 6) {
            return -1;              /* much bigger than anything we accept */
        }
    }

    if (pos >= len) {
        return 0;                   /* need more data */
    }
    if (buf[pos] != '\r' || digits == 0) {
        return -1;
    }
    if (pos + 1 >= len) {
        return 0;
    }
    if (buf[pos + 1] != '\n') {
        return -1;
    }

    if (negative) {
        value = -value;
    }
    *number = value;
    return pos + 2;
}

int parse_request(const char *buf, int len, Request *request, const char **error)
{
    int pos;
    int count;
    int size;
    int i;

    request->argc = 0;
    if (len == 0) {
        return 0;
    }
    if (buf[0] != '*') {
        *error = "expected '*' at the start of the request";
        return -1;
    }

    /* how many words */
    pos = read_number(buf, len, 1, &count);
    if (pos == 0) {
        return 0;
    }
    if (pos < 0 || count < 1 || count > MAX_ARGS) {
        *error = "invalid number of words";
        return -1;
    }

    /* each word: $<size>\r\n<text>\r\n */
    for (i = 0; i < count; i++) {
        if (pos >= len) {
            return 0;
        }
        if (buf[pos] != '$') {
            *error = "expected '$' before each word";
            return -1;
        }
        pos = read_number(buf, len, pos + 1, &size);
        if (pos == 0) {
            return 0;
        }
        if (pos < 0 || size < 0) {
            *error = "invalid word length";
            return -1;
        }
        if (size > MAX_VALUE_LEN) {
            *error = "word is too long";
            return -1;
        }
        if (pos + size + 2 > len) {
            return 0;               /* the word has not fully arrived */
        }
        if (buf[pos + size] != '\r' || buf[pos + size + 1] != '\n') {
            *error = "missing \\r\\n after a word";
            return -1;
        }
        memcpy(request->argv[i], buf + pos, size);
        request->argv[i][size] = '\0';
        pos = pos + size + 2;
    }

    request->argc = count;
    return pos;
}

/* ---------- replies ---------- */

void reply_init(Reply *reply)
{
    reply->length = 0;
    reply->data[0] = '\0';
}

/* Adds text at the end of the reply. REPLY_SIZE is big enough for every
   reply we build (the limits in config.h make sure of that). */
static void reply_add(Reply *reply, const char *text)
{
    int n = strlen(text);

    if (reply->length + n >= REPLY_SIZE) {
        return;
    }
    memcpy(reply->data + reply->length, text, n);
    reply->length = reply->length + n;
    reply->data[reply->length] = '\0';
}

void reply_simple(Reply *reply, const char *text)
{
    reply_add(reply, "+");
    reply_add(reply, text);
    reply_add(reply, "\r\n");
}

void reply_error(Reply *reply, const char *text)
{
    reply_add(reply, "-ERR ");
    reply_add(reply, text);
    reply_add(reply, "\r\n");
}

void reply_integer(Reply *reply, long long number)
{
    char line[32];
    snprintf(line, sizeof(line), ":%lld\r\n", number);
    reply_add(reply, line);
}

void reply_bulk(Reply *reply, const char *text)
{
    char header[32];
    snprintf(header, sizeof(header), "$%d\r\n", (int)strlen(text));
    reply_add(reply, header);
    reply_add(reply, text);
    reply_add(reply, "\r\n");
}

void reply_null(Reply *reply)
{
    reply_add(reply, "$-1\r\n");
}

void reply_array(Reply *reply, int count)
{
    char header[32];
    snprintf(header, sizeof(header), "*%d\r\n", count);
    reply_add(reply, header);
}
