/* commands.h - runs one command line and writes the reply */
#ifndef COMMANDS_H
#define COMMANDS_H

#include "hashtable.h"

typedef enum {
    CMD_SET, CMD_GET, CMD_DEL, CMD_INCR, CMD_TTL,
    CMD_KEYS, CMD_SAVE, CMD_QUIT, CMD_SHUTDOWN, CMD_UNKNOWN
} CommandType;

/* What the server should do after the command */
typedef enum {
    KEEP_GOING,
    CLOSE_CLIENT,       /* QUIT */
    STOP_SERVER         /* SHUTDOWN */
} CommandResult;

CommandType find_command(const char *name);
CommandResult execute_command(HashTable *table, char *line, char *reply, int reply_size);

#endif
