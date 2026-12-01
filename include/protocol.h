/*
 * protocol.h
 * Reading requests and writing replies in RESP, the text protocol
 * used by Redis ("REdis Serialization Protocol").
 *
 * A request from redis-cli for "SET name Aziz" looks like this:
 *
 *     *3\r\n          <- array with 3 elements
 *     $3\r\nSET\r\n   <- string of length 3
 *     $4\r\nname\r\n
 *     $4\r\nAziz\r\n
 *
 * We also accept "inline" commands (plain text ending in a newline),
 * so you can test the server with tools like nc or telnet:
 *
 *     SET name Aziz\n
 */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stddef.h>
#include "config.h"
#include "status.h"

/* A growable byte buffer (used for incoming data and outgoing replies). */
typedef struct {
    char *data;
    size_t length;     /* bytes currently stored  */
    size_t capacity;   /* bytes allocated         */
} Buffer;

void buffer_init(Buffer *buffer);
Status buffer_append(Buffer *buffer, const char *bytes, size_t count);
Status buffer_append_string(Buffer *buffer, const char *text);
void buffer_consume(Buffer *buffer, size_t count);
void buffer_free(Buffer *buffer);

/* One parsed command, e.g. argv = {"SET", "name", "Aziz"}, argc = 3. */
typedef struct {
    int argc;
    char *argv[MAX_ARGS];
} Request;

void request_free(Request *request);

typedef enum {
    PARSE_OK,          /* a full request was parsed                     */
    PARSE_INCOMPLETE,  /* need more bytes from the socket, try later    */
    PARSE_ERROR        /* the client sent something invalid             */
} ParseResult;

/*
 * Tries to parse ONE request from the start of data.
 * On PARSE_OK:    *request is filled and *consumed says how many bytes
 *                 were used (the caller removes them from its buffer).
 * On PARSE_ERROR: *error_message explains what was wrong.
 */
ParseResult parse_request(const char *data, size_t length, Request *request,
                          size_t *consumed, const char **error_message);

/* ---- Reply builders: each one appends a RESP reply to out ---- */
Status reply_simple(Buffer *out, const char *message);     /* +OK          */
Status reply_error(Buffer *out, const char *message);      /* -ERR message */
Status reply_integer(Buffer *out, long long value);        /* :42          */
Status reply_bulk(Buffer *out, const char *value);         /* $4 Aziz      */
Status reply_null(Buffer *out);                            /* $-1 (nil)    */
Status reply_array_header(Buffer *out, size_t count);      /* *3           */

#endif /* PROTOCOL_H */
