/*
 * protocol.h
 * Reading requests and writing replies in RESP, the text format Redis uses.
 *
 * "SET name Aziz" is sent like this:
 *     *3\r\n            3 words
 *     $3\r\nSET\r\n     a word of 3 characters
 *     $4\r\nname\r\n
 *     $4\r\nAziz\r\n
 *
 * Replies start with one character that says their type:
 *     +OK          simple text      -ERR ...   error
 *     :42          number           $4 Aziz    text with its length
 *     $-1          nothing (nil)    *2 ...     a list
 */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include "config.h"

typedef struct {
    int argc;
    char argv[MAX_ARGS][MAX_VALUE_LEN + 1];
} Request;

typedef struct {
    char data[REPLY_SIZE];
    int length;
} Reply;

/*
 * Tries to read one request from buf.
 * Returns the number of bytes used, 0 if the request is not complete yet
 * (wait for more data), or -1 if it is invalid (*error explains why).
 */
int parse_request(const char *buf, int len, Request *request, const char **error);

void reply_init(Reply *reply);
void reply_simple(Reply *reply, const char *text);
void reply_error(Reply *reply, const char *text);
void reply_integer(Reply *reply, long long number);
void reply_bulk(Reply *reply, const char *text);
void reply_null(Reply *reply);
void reply_array(Reply *reply, int count);

#endif
