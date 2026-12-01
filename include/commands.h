/*
 * commands.h
 * Turns a parsed Request (e.g. {"SET", "name", "Aziz"}) into an
 * action on the database and a RESP reply.
 */
#ifndef COMMANDS_H
#define COMMANDS_H

#include "hashtable.h"
#include "protocol.h"

/* Every command we support gets its own enum value. */
typedef enum {
    CMD_PING,
    CMD_ECHO,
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
    CMD_COMMAND,   /* redis-cli sends this when it connects */
    CMD_QUIT,
    CMD_UNKNOWN
} CommandType;

/* Static description of a command (one row of the command table). */
typedef struct {
    const char *name;
    CommandType type;
    int min_args;        /* including the command name itself */
    int max_args;        /* -1 means "no upper limit"          */
    const char *usage;
} CommandInfo;

/* Everything a command needs to run. */
typedef struct {
    HashTable *table;
    const char *save_path;
} Database;

/* Tells the server what to do after a command. */
typedef enum {
    RESULT_CONTINUE,     /* keep the connection open */
    RESULT_CLOSE         /* client sent QUIT          */
} CommandResult;

/* Finds a command by name (not case sensitive). Returns NULL if unknown. */
const CommandInfo *lookup_command(const char *name);

/* Runs one request and appends the reply to out. */
CommandResult execute_command(Database *db, const Request *request, Buffer *out);

#endif /* COMMANDS_H */
