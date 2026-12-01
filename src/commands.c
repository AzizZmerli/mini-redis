/*
 * commands.c
 * Our command table and one function per command.
 *
 * We check the number of words once, using the table, and then a
 * switch on the enum calls the right function.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "commands.h"
#include "persistence.h"

static const CommandInfo COMMANDS[] = {
    { "PING",     CMD_PING,     1,  2, "PING [message]" },
    { "SET",      CMD_SET,      3,  5, "SET key value [EX seconds]" },
    { "GET",      CMD_GET,      2,  2, "GET key" },
    { "DEL",      CMD_DEL,      2, -1, "DEL key [key ...]" },
    { "EXISTS",   CMD_EXISTS,   2, -1, "EXISTS key [key ...]" },
    { "INCR",     CMD_INCR,     2,  2, "INCR key" },
    { "DECR",     CMD_DECR,     2,  2, "DECR key" },
    { "EXPIRE",   CMD_EXPIRE,   3,  3, "EXPIRE key seconds" },
    { "TTL",      CMD_TTL,      2,  2, "TTL key" },
    { "KEYS",     CMD_KEYS,     2,  2, "KEYS pattern" },
    { "DBSIZE",   CMD_DBSIZE,   1,  1, "DBSIZE" },
    { "FLUSHALL", CMD_FLUSHALL, 1,  1, "FLUSHALL" },
    { "SAVE",     CMD_SAVE,     1,  1, "SAVE" },
    { "HELP",     CMD_HELP,     1,  1, "HELP" },
    { "QUIT",     CMD_QUIT,     1,  1, "QUIT" },
    { "SHUTDOWN", CMD_SHUTDOWN, 1,  1, "SHUTDOWN" }
};

#define NUM_COMMANDS (int)(sizeof(COMMANDS) / sizeof(COMMANDS[0]))

/* strcmp, but "get" and "GET" count as equal */
static int same_name(const char *a, const char *b)
{
    int i = 0;

    while (a[i] != '\0' && b[i] != '\0') {
        if (toupper((unsigned char)a[i]) != toupper((unsigned char)b[i])) {
            return 0;
        }
        i++;
    }
    return a[i] == b[i];
}

const CommandInfo *find_command(const char *name)
{
    int i;

    for (i = 0; i < NUM_COMMANDS; i++) {
        if (same_name(name, COMMANDS[i].name)) {
            return &COMMANDS[i];
        }
    }
    return NULL;
}

/* ---------- one function per command ---------- */

static void do_set(Database *db, Request *req, Reply *reply)
{
    time_t expires_at = 0;
    Status status;

    /* optional part: SET key value EX seconds */
    if (req->argc == 4 || (req->argc == 5 && !same_name(req->argv[3], "EX"))) {
        reply_error(reply, "syntax error (usage: SET key value [EX seconds])");
        return;
    }
    if (req->argc == 5) {
        if (!is_number(req->argv[4]) || atoll(req->argv[4]) <= 0) {
            reply_error(reply, "invalid expire time");
            return;
        }
        expires_at = time(NULL) + atoll(req->argv[4]);
    }

    status = ht_set(db->table, req->argv[1], req->argv[2], expires_at);
    if (status == STATUS_OK) {
        reply_simple(reply, "OK");
    } else {
        reply_error(reply, status_message(status));
    }
}

static void do_get(Database *db, Request *req, Reply *reply)
{
    char value[MAX_VALUE_LEN + 1];

    if (ht_get(db->table, req->argv[1], value) == STATUS_OK) {
        reply_bulk(reply, value);
    } else {
        reply_null(reply);
    }
}

static void do_del(Database *db, Request *req, Reply *reply)
{
    int deleted = 0;
    int i;

    for (i = 1; i < req->argc; i++) {
        deleted += ht_delete(db->table, req->argv[i]);
    }
    reply_integer(reply, deleted);
}

static void do_exists(Database *db, Request *req, Reply *reply)
{
    int found = 0;
    int i;

    for (i = 1; i < req->argc; i++) {
        found += ht_exists(db->table, req->argv[i]);
    }
    reply_integer(reply, found);
}

static void do_incr(Database *db, Request *req, Reply *reply, long long amount)
{
    long long result;
    Status status = ht_incr(db->table, req->argv[1], amount, &result);

    if (status == STATUS_OK) {
        reply_integer(reply, result);
    } else {
        reply_error(reply, status_message(status));
    }
}

static void do_expire(Database *db, Request *req, Reply *reply)
{
    if (!is_number(req->argv[2])) {
        reply_error(reply, "seconds must be a number");
        return;
    }
    reply_integer(reply, ht_expire(db->table, req->argv[1], atoll(req->argv[2])));
}

static void do_keys(Database *db, Request *req, Reply *reply)
{
    char keys[MAX_KEYS_REPLY][MAX_KEY_LEN + 1];
    int count = ht_keys(db->table, req->argv[1], keys, MAX_KEYS_REPLY);
    int i;

    reply_array(reply, count);
    for (i = 0; i < count; i++) {
        reply_bulk(reply, keys[i]);
    }
}

static void do_save(Database *db, Reply *reply)
{
    Status status = save_database(db->table, db->save_file);

    if (status == STATUS_OK) {
        reply_simple(reply, "OK");
    } else {
        reply_error(reply, status_message(status));
    }
}

static void do_help(Reply *reply)
{
    int i;

    reply_array(reply, NUM_COMMANDS);
    for (i = 0; i < NUM_COMMANDS; i++) {
        reply_bulk(reply, COMMANDS[i].usage);
    }
}

/* ---------- main entry point ---------- */

CommandResult execute_command(Database *db, Request *req, Reply *reply)
{
    const CommandInfo *info;
    char message[160];

    info = find_command(req->argv[0]);
    if (info == NULL) {
        snprintf(message, sizeof(message), "unknown command '%.40s'", req->argv[0]);
        reply_error(reply, message);
        return KEEP_GOING;
    }

    if (req->argc < info->min_words || (info->max_words != -1 && req->argc > info->max_words)) {
        snprintf(message, sizeof(message), "wrong number of arguments (usage: %s)", info->usage);
        reply_error(reply, message);
        return KEEP_GOING;
    }

    switch (info->type) {
        case CMD_PING:
            if (req->argc == 2) {
                reply_bulk(reply, req->argv[1]);
            } else {
                reply_simple(reply, "PONG");
            }
            break;
        case CMD_SET:      do_set(db, req, reply); break;
        case CMD_GET:      do_get(db, req, reply); break;
        case CMD_DEL:      do_del(db, req, reply); break;
        case CMD_EXISTS:   do_exists(db, req, reply); break;
        case CMD_INCR:     do_incr(db, req, reply, 1); break;
        case CMD_DECR:     do_incr(db, req, reply, -1); break;
        case CMD_EXPIRE:   do_expire(db, req, reply); break;
        case CMD_TTL:      reply_integer(reply, ht_ttl(db->table, req->argv[1])); break;
        case CMD_KEYS:     do_keys(db, req, reply); break;
        case CMD_DBSIZE:   reply_integer(reply, ht_count(db->table)); break;
        case CMD_FLUSHALL: ht_clear(db->table); reply_simple(reply, "OK"); break;
        case CMD_SAVE:     do_save(db, reply); break;
        case CMD_HELP:     do_help(reply); break;
        case CMD_QUIT:
            reply_simple(reply, "OK");
            return CLOSE_CLIENT;
        case CMD_SHUTDOWN:
            do_save(db, reply);     /* save first, then stop */
            return STOP_SERVER;
    }
    return KEEP_GOING;
}
