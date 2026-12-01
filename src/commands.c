/*
 * commands.c
 * The command table and one handler per command.
 *
 * Design: instead of a giant if/else on strings, we keep an array of
 * CommandInfo structs. lookup_command() finds the row, we check the
 * number of arguments ONCE in execute_command(), and then a switch on
 * the enum calls the right handler. Adding a command = add one enum
 * value, one table row and one handler.
 */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include "commands.h"
#include "persistence.h"

static const CommandInfo COMMAND_TABLE[] = {
    /* name        type          min max  usage */
    { "PING",      CMD_PING,      1,  2,  "PING [message]" },
    { "ECHO",      CMD_ECHO,      2,  2,  "ECHO message" },
    { "SET",       CMD_SET,       3,  5,  "SET key value [EX seconds]" },
    { "GET",       CMD_GET,       2,  2,  "GET key" },
    { "DEL",       CMD_DEL,       2, -1,  "DEL key [key ...]" },
    { "EXISTS",    CMD_EXISTS,    2, -1,  "EXISTS key [key ...]" },
    { "INCR",      CMD_INCR,      2,  2,  "INCR key" },
    { "DECR",      CMD_DECR,      2,  2,  "DECR key" },
    { "EXPIRE",    CMD_EXPIRE,    3,  3,  "EXPIRE key seconds" },
    { "TTL",       CMD_TTL,       2,  2,  "TTL key" },
    { "KEYS",      CMD_KEYS,      2,  2,  "KEYS pattern" },
    { "DBSIZE",    CMD_DBSIZE,    1,  1,  "DBSIZE" },
    { "FLUSHALL",  CMD_FLUSHALL,  1,  1,  "FLUSHALL" },
    { "SAVE",      CMD_SAVE,      1,  1,  "SAVE" },
    { "HELP",      CMD_HELP,      1,  1,  "HELP" },
    { "COMMAND",   CMD_COMMAND,   1, -1,  "COMMAND" },
    { "QUIT",      CMD_QUIT,      1,  1,  "QUIT" },
};

/* Number of rows, computed by the compiler (no magic number). */
#define COMMAND_COUNT (sizeof(COMMAND_TABLE) / sizeof(COMMAND_TABLE[0]))

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

/* Compares two strings ignoring upper/lower case. Returns 1 if equal. */
static int equals_ignore_case(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == *b;   /* both must end at the same time */
}

/* Converts text to a long long. Returns 0 on success, -1 on failure. */
static int parse_integer(const char *text, long long *out)
{
    char *end = NULL;
    errno = 0;
    long long value = strtoll(text, &end, 10);
    if (errno != 0 || end == text || *end != '\0') {
        return -1;
    }
    *out = value;
    return 0;
}

/* Sends the right error reply for a failed hash table operation. */
static void reply_status_error(Buffer *out, Status status)
{
    char message[128];
    snprintf(message, sizeof message, "ERR %s", status_to_string(status));
    reply_error(out, message);
}

const CommandInfo *lookup_command(const char *name)
{
    if (name == NULL) {
        return NULL;
    }
    for (size_t i = 0; i < COMMAND_COUNT; i++) {
        if (equals_ignore_case(name, COMMAND_TABLE[i].name)) {
            return &COMMAND_TABLE[i];
        }
    }
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Command handlers                                                    */
/* ------------------------------------------------------------------ */

static void cmd_ping(const Request *req, Buffer *out)
{
    if (req->argc == 2) {
        reply_bulk(out, req->argv[1]);
    } else {
        reply_simple(out, "PONG");
    }
}

static void cmd_set(Database *db, const Request *req, Buffer *out)
{
    const char *key = req->argv[1];
    const char *value = req->argv[2];
    time_t expires_at = 0;

    /* Optional "EX seconds" part */
    if (req->argc == 5) {
        long long seconds;
        if (!equals_ignore_case(req->argv[3], "EX")) {
            reply_error(out, "ERR syntax error");
            return;
        }
        if (parse_integer(req->argv[4], &seconds) != 0 || seconds <= 0) {
            reply_error(out, "ERR invalid expire time in 'set' command");
            return;
        }
        expires_at = time(NULL) + (time_t)seconds;
    } else if (req->argc == 4) {
        reply_error(out, "ERR syntax error");
        return;
    }

    Status status = ht_set_with_expiry(db->table, key, value, expires_at);
    if (status == STATUS_OK) {
        reply_simple(out, "OK");
    } else {
        reply_status_error(out, status);
    }
}

static void cmd_get(Database *db, const Request *req, Buffer *out)
{
    char *value = NULL;
    Status status = ht_get(db->table, req->argv[1], &value);

    if (status == STATUS_OK) {
        reply_bulk(out, value);
        free(value);                 /* ht_get gave us our own copy */
    } else if (status == STATUS_NOT_FOUND) {
        reply_null(out);
    } else {
        reply_status_error(out, status);
    }
}

static void cmd_del(Database *db, const Request *req, Buffer *out)
{
    long long deleted = 0;
    for (int i = 1; i < req->argc; i++) {
        if (ht_delete(db->table, req->argv[i]) == STATUS_OK) {
            deleted++;
        }
    }
    reply_integer(out, deleted);
}

static void cmd_exists(Database *db, const Request *req, Buffer *out)
{
    long long found = 0;
    for (int i = 1; i < req->argc; i++) {
        found += ht_exists(db->table, req->argv[i]);
    }
    reply_integer(out, found);
}

static void cmd_incr_decr(Database *db, const Request *req, Buffer *out, long long delta)
{
    long long result;
    Status status = ht_incr_by(db->table, req->argv[1], delta, &result);
    if (status == STATUS_OK) {
        reply_integer(out, result);
    } else {
        reply_status_error(out, status);
    }
}

static void cmd_expire(Database *db, const Request *req, Buffer *out)
{
    long long seconds;
    if (parse_integer(req->argv[2], &seconds) != 0) {
        reply_error(out, "ERR value is not an integer or out of range");
        return;
    }
    Status status = ht_expire(db->table, req->argv[1], seconds);
    reply_integer(out, status == STATUS_OK ? 1 : 0);
}

static void cmd_ttl(Database *db, const Request *req, Buffer *out)
{
    long long ttl;
    Status status = ht_ttl(db->table, req->argv[1], &ttl);
    /* Redis convention: -2 = key does not exist, -1 = no expiry */
    reply_integer(out, status == STATUS_OK ? ttl : -2);
}

static void cmd_keys(Database *db, const Request *req, Buffer *out)
{
    size_t count = 0;
    char **keys = ht_keys(db->table, req->argv[1], &count);

    reply_array_header(out, count);
    for (size_t i = 0; i < count; i++) {
        reply_bulk(out, keys[i]);
    }
    ht_free_keys(keys, count);
}

static void cmd_save(Database *db, Buffer *out)
{
    Status status = persistence_save(db->table, db->save_path);
    if (status == STATUS_OK) {
        reply_simple(out, "OK");
    } else {
        reply_status_error(out, status);
    }
}

static void cmd_help(Buffer *out)
{
    reply_array_header(out, COMMAND_COUNT);
    for (size_t i = 0; i < COMMAND_COUNT; i++) {
        reply_bulk(out, COMMAND_TABLE[i].usage);
    }
}

/* ------------------------------------------------------------------ */
/* Dispatcher                                                          */
/* ------------------------------------------------------------------ */

CommandResult execute_command(Database *db, const Request *request, Buffer *out)
{
    if (request->argc == 0) {
        return RESULT_CONTINUE;      /* empty line: nothing to do */
    }

    const CommandInfo *info = lookup_command(request->argv[0]);
    if (info == NULL) {
        char message[128];
        /* %.50s limits how much of the client's text we copy back */
        snprintf(message, sizeof message, "ERR unknown command '%.50s'", request->argv[0]);
        reply_error(out, message);
        return RESULT_CONTINUE;
    }

    /* Argument count check, done once for every command. */
    if (request->argc < info->min_args ||
        (info->max_args != -1 && request->argc > info->max_args)) {
        char message[160];
        snprintf(message, sizeof message,
                 "ERR wrong number of arguments for '%s' (usage: %s)",
                 info->name, info->usage);
        reply_error(out, message);
        return RESULT_CONTINUE;
    }

    switch (info->type) {
        case CMD_PING:     cmd_ping(request, out); break;
        case CMD_ECHO:     reply_bulk(out, request->argv[1]); break;
        case CMD_SET:      cmd_set(db, request, out); break;
        case CMD_GET:      cmd_get(db, request, out); break;
        case CMD_DEL:      cmd_del(db, request, out); break;
        case CMD_EXISTS:   cmd_exists(db, request, out); break;
        case CMD_INCR:     cmd_incr_decr(db, request, out, 1); break;
        case CMD_DECR:     cmd_incr_decr(db, request, out, -1); break;
        case CMD_EXPIRE:   cmd_expire(db, request, out); break;
        case CMD_TTL:      cmd_ttl(db, request, out); break;
        case CMD_KEYS:     cmd_keys(db, request, out); break;
        case CMD_DBSIZE:   reply_integer(out, (long long)ht_count(db->table)); break;
        case CMD_FLUSHALL: ht_clear(db->table); reply_simple(out, "OK"); break;
        case CMD_SAVE:     cmd_save(db, out); break;
        case CMD_HELP:     cmd_help(out); break;
        case CMD_COMMAND:  reply_array_header(out, 0); break;
        case CMD_QUIT:     reply_simple(out, "OK"); return RESULT_CLOSE;
        case CMD_UNKNOWN:  reply_error(out, "ERR unknown command"); break;
    }
    return RESULT_CONTINUE;
}
