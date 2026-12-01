/*
 * protocol.c
 * RESP parser and reply builders.
 *
 * The parser never trusts the client: every length is checked
 * against the limits in config.h before we allocate memory.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "protocol.h"

/* ------------------------------------------------------------------ */
/* Buffer                                                              */
/* ------------------------------------------------------------------ */

void buffer_init(Buffer *buffer)
{
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

Status buffer_append(Buffer *buffer, const char *bytes, size_t count)
{
    if (buffer == NULL || (bytes == NULL && count > 0)) {
        return STATUS_INVALID_ARG;
    }

    if (buffer->length + count > buffer->capacity) {
        size_t new_capacity = (buffer->capacity == 0) ? 256 : buffer->capacity;
        while (new_capacity < buffer->length + count) {
            new_capacity *= 2;
        }
        /* Safe realloc pattern: use a temporary pointer so the old
           memory is not lost if realloc fails. */
        char *new_data = realloc(buffer->data, new_capacity);
        if (new_data == NULL) {
            return STATUS_NO_MEMORY;
        }
        buffer->data = new_data;
        buffer->capacity = new_capacity;
    }

    if (count > 0) {
        memcpy(buffer->data + buffer->length, bytes, count);
        buffer->length += count;
    }
    return STATUS_OK;
}

Status buffer_append_string(Buffer *buffer, const char *text)
{
    return buffer_append(buffer, text, strlen(text));
}

/* Removes the first count bytes (they have been processed). */
void buffer_consume(Buffer *buffer, size_t count)
{
    if (count >= buffer->length) {
        buffer->length = 0;
        return;
    }
    memmove(buffer->data, buffer->data + count, buffer->length - count);
    buffer->length -= count;
}

void buffer_free(Buffer *buffer)
{
    free(buffer->data);
    buffer_init(buffer);
}

/* ------------------------------------------------------------------ */
/* Request                                                             */
/* ------------------------------------------------------------------ */

void request_free(Request *request)
{
    for (int i = 0; i < request->argc; i++) {
        free(request->argv[i]);
        request->argv[i] = NULL;
    }
    request->argc = 0;
}

/* Copies count bytes into a new '\0'-terminated string. */
static char *copy_bytes(const char *bytes, size_t count)
{
    char *copy = malloc(count + 1);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, bytes, count);
    copy[count] = '\0';
    return copy;
}

/*
 * Looks for "\r\n" starting at position start.
 * Returns the index of '\r', or -1 if the line is not complete yet.
 */
static long find_crlf(const char *data, size_t length, size_t start)
{
    for (size_t i = start; i + 1 < length; i++) {
        if (data[i] == '\r' && data[i + 1] == '\n') {
            return (long)i;
        }
    }
    return -1;
}

/*
 * Parses a whole number written between data[start] and data[end].
 * Returns 0 on success, -1 if it is not a valid number.
 * (We do it by hand because the text is not '\0'-terminated.)
 */
static int parse_number(const char *data, size_t start, size_t end, long *out)
{
    long value = 0;
    int negative = 0;
    size_t i = start;

    if (i < end && data[i] == '-') {
        negative = 1;
        i++;
    }
    if (i == end || end - i > 9) {   /* empty, or too many digits */
        return -1;
    }
    for (; i < end; i++) {
        if (data[i] < '0' || data[i] > '9') {
            return -1;
        }
        value = value * 10 + (data[i] - '0');
    }
    *out = negative ? -value : value;
    return 0;
}

/* Parses the RESP array format: *<count>\r\n then <count> bulk strings. */
static ParseResult parse_resp_array(const char *data, size_t length,
                                    Request *request, size_t *consumed,
                                    const char **error_message)
{
    long line_end = find_crlf(data, length, 1);
    if (line_end < 0) {
        return PARSE_INCOMPLETE;
    }

    long count;
    if (parse_number(data, 1, (size_t)line_end, &count) != 0) {
        *error_message = "Protocol error: invalid multibulk length";
        return PARSE_ERROR;
    }
    if (count < 0 || count > MAX_ARGS) {
        *error_message = "Protocol error: too many arguments";
        return PARSE_ERROR;
    }

    size_t position = (size_t)line_end + 2;   /* skip \r\n */

    for (long i = 0; i < count; i++) {
        if (position >= length) {
            request_free(request);
            return PARSE_INCOMPLETE;
        }
        if (data[position] != '$') {
            request_free(request);
            *error_message = "Protocol error: expected '$'";
            return PARSE_ERROR;
        }

        line_end = find_crlf(data, length, position + 1);
        if (line_end < 0) {
            request_free(request);
            return PARSE_INCOMPLETE;
        }

        long arg_length;
        if (parse_number(data, position + 1, (size_t)line_end, &arg_length) != 0 ||
            arg_length < 0 || arg_length > MAX_ARG_LENGTH) {
            request_free(request);
            *error_message = "Protocol error: invalid bulk length";
            return PARSE_ERROR;
        }

        size_t arg_start = (size_t)line_end + 2;
        if (arg_start + (size_t)arg_length + 2 > length) {
            request_free(request);
            return PARSE_INCOMPLETE;   /* the string has not fully arrived */
        }
        if (data[arg_start + arg_length] != '\r' ||
            data[arg_start + arg_length + 1] != '\n') {
            request_free(request);
            *error_message = "Protocol error: missing CRLF after bulk string";
            return PARSE_ERROR;
        }

        request->argv[request->argc] = copy_bytes(data + arg_start, (size_t)arg_length);
        if (request->argv[request->argc] == NULL) {
            request_free(request);
            *error_message = "Server out of memory";
            return PARSE_ERROR;
        }
        request->argc++;
        position = arg_start + (size_t)arg_length + 2;
    }

    *consumed = position;
    return PARSE_OK;
}

/* Parses an inline command: words separated by spaces, ending in \n. */
static ParseResult parse_inline(const char *data, size_t length,
                                Request *request, size_t *consumed,
                                const char **error_message)
{
    const char *newline = memchr(data, '\n', length);
    if (newline == NULL) {
        return PARSE_INCOMPLETE;
    }

    size_t line_length = (size_t)(newline - data);
    size_t i = 0;

    while (i < line_length) {
        /* skip spaces, tabs and the '\r' of a "\r\n" ending */
        while (i < line_length && (data[i] == ' ' || data[i] == '\t' || data[i] == '\r')) {
            i++;
        }
        if (i >= line_length) {
            break;
        }

        size_t word_start = i;
        while (i < line_length && data[i] != ' ' && data[i] != '\t' && data[i] != '\r') {
            i++;
        }

        if (request->argc >= MAX_ARGS) {
            request_free(request);
            *error_message = "Protocol error: too many arguments";
            return PARSE_ERROR;
        }
        request->argv[request->argc] = copy_bytes(data + word_start, i - word_start);
        if (request->argv[request->argc] == NULL) {
            request_free(request);
            *error_message = "Server out of memory";
            return PARSE_ERROR;
        }
        request->argc++;
    }

    *consumed = line_length + 1;   /* +1 for the '\n' */
    return PARSE_OK;
}

ParseResult parse_request(const char *data, size_t length, Request *request,
                          size_t *consumed, const char **error_message)
{
    request->argc = 0;
    *consumed = 0;
    *error_message = NULL;

    if (data == NULL || length == 0) {
        return PARSE_INCOMPLETE;
    }
    if (data[0] == '*') {
        return parse_resp_array(data, length, request, consumed, error_message);
    }
    return parse_inline(data, length, request, consumed, error_message);
}

/* ------------------------------------------------------------------ */
/* Replies                                                             */
/* ------------------------------------------------------------------ */

Status reply_simple(Buffer *out, const char *message)
{
    if (buffer_append_string(out, "+") != STATUS_OK ||
        buffer_append_string(out, message) != STATUS_OK) {
        return STATUS_NO_MEMORY;
    }
    return buffer_append_string(out, "\r\n");
}

Status reply_error(Buffer *out, const char *message)
{
    if (buffer_append_string(out, "-") != STATUS_OK ||
        buffer_append_string(out, message) != STATUS_OK) {
        return STATUS_NO_MEMORY;
    }
    return buffer_append_string(out, "\r\n");
}

Status reply_integer(Buffer *out, long long value)
{
    char text[32];
    snprintf(text, sizeof text, ":%lld\r\n", value);
    return buffer_append_string(out, text);
}

Status reply_bulk(Buffer *out, const char *value)
{
    char header[32];
    size_t length = strlen(value);
    snprintf(header, sizeof header, "$%zu\r\n", length);
    if (buffer_append_string(out, header) != STATUS_OK ||
        buffer_append(out, value, length) != STATUS_OK) {
        return STATUS_NO_MEMORY;
    }
    return buffer_append_string(out, "\r\n");
}

Status reply_null(Buffer *out)
{
    return buffer_append_string(out, "$-1\r\n");
}

Status reply_array_header(Buffer *out, size_t count)
{
    char header[32];
    snprintf(header, sizeof header, "*%zu\r\n", count);
    return buffer_append_string(out, header);
}
