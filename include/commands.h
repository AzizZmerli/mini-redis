/*
 * commands.h
 * Runs one command (like {"SET", "name", "Aziz"}) and builds the reply.
 */
#ifndef COMMANDS_H
#define COMMANDS_H

#include "hashtable.h"
#include "protocol.h"

typedef enum {
    CMD_PING,
    CMD_SET,
    CMD_GET,
    CMD_DEL,
    CMD_EXISTS,
    CMD_INCR,
    CMD_DECR,
    CMD_EXPIRE,
    CMD_TTL,
    CMD_KEYS,
    CMD_DBSIZE,
    CMD_FLUSHALL,
    CMD_SAVE,
    CMD_HELP,
    CMD_QUIT,
    CMD_SHUTDOWN
} CommandType;

/* One row of our command table */
typedef struct {
    const char *name;
    CommandType type;
    int min_words;      /* counting the command name */
    int max_words;      /* -1 = no limit */
    const char *usage;
} CommandInfo;

typedef struct {
    HashTable *table;
    const char *save_file;
} Database;

/* What the server should do after the command */
typedef enum {
    KEEP_GOING,
    CLOSE_CLIENT,       /* QUIT */
    STOP_SERVER         /* SHUTDOWN */
} CommandResult;

const CommandInfo *find_command(const char *name);
CommandResult execute_command(Database *db, Request *request, Reply *reply);

#endif
