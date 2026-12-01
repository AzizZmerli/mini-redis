/* commands.c - finds the command, checks its words, then one case per command */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "commands.h"
#include "persistence.h"
#include "protocol.h"

/* Same order as the CommandType enum, so NAMES[CMD_GET] is "GET" */
static const char *NAMES[] = { "SET", "GET", "DEL", "INCR", "TTL", "KEYS", "SAVE", "QUIT", "SHUTDOWN" };
static const int WORDS[] = { 3, 2, 2, 2, 2, 2, 1, 1, 1 };   /* words each command needs */
static const char *USAGE[] = { "SET key value [EX seconds]", "GET key", "DEL key", "INCR key",
                               "TTL key", "KEYS pattern", "SAVE", "QUIT", "SHUTDOWN" };

/* Same order as the Status enum */
static const char *ERRORS[] = { "", "key not found", "out of memory", "value is not an integer",
                                "key or value is too long", "could not write the save file" };

CommandType find_command(const char *name)
{
    char upper[16];
    int i;

    for (i = 0; name[i] != '\0' && i < 15; i++) {
        upper[i] = toupper((unsigned char)name[i]);   /* so "get" works too */
    }
    upper[i] = '\0';
    for (i = 0; i < CMD_UNKNOWN; i++) {
        if (strcmp(upper, NAMES[i]) == 0) {
            return (CommandType)i;
        }
    }
    return CMD_UNKNOWN;
}

CommandResult execute_command(HashTable *table, char *line, char *reply, int reply_size)
{
    char *words[MAX_WORDS];
    char value[MAX_VALUE_LEN + 1];
    long long number = 0;
    time_t expires_at = 0;
    Status status = STATUS_OK;
    int count = split_words(line, words, MAX_WORDS);
    CommandType type;

    if (count == 0 || count > MAX_WORDS) {
        snprintf(reply, reply_size, "(error) empty command or too many words");
        return KEEP_GOING;
    }
    type = find_command(words[0]);
    if (type == CMD_UNKNOWN) {
        snprintf(reply, reply_size, "(error) unknown command '%.20s'", words[0]);
        return KEEP_GOING;
    }
    /* SET can also have 5 words: SET key value EX seconds */
    if (count != WORDS[type] && !(type == CMD_SET && count == 5)) {
        snprintf(reply, reply_size, "(error) usage: %s", USAGE[type]);
        return KEEP_GOING;
    }

    snprintf(reply, reply_size, "OK");          /* default reply */
    switch (type) {
        case CMD_SET:
            if (count == 5) {
                if (strcmp(words[3], "EX") != 0 || !is_number(words[4]) || atol(words[4]) <= 0) {
                    snprintf(reply, reply_size, "(error) usage: %s", USAGE[CMD_SET]);
                    break;
                }
                expires_at = time(NULL) + atol(words[4]);
            }
            status = ht_set(table, words[1], words[2], expires_at);
            break;
        case CMD_GET:
            if (ht_get(table, words[1], value) == STATUS_OK) {
                snprintf(reply, reply_size, "\"%s\"", value);
            } else {
                snprintf(reply, reply_size, "(nil)");
            }
            break;
        case CMD_DEL:
            snprintf(reply, reply_size, "(integer) %d", ht_delete(table, words[1]));
            break;
        case CMD_INCR:
            status = ht_incr(table, words[1], &number);
            snprintf(reply, reply_size, "(integer) %lld", number);
            break;
        case CMD_TTL:
            snprintf(reply, reply_size, "(integer) %lld", ht_ttl(table, words[1]));
            break;
        case CMD_KEYS:
            if (ht_keys(table, words[1], reply, reply_size) == 0) {
                snprintf(reply, reply_size, "(empty)");
            }
            break;
        case CMD_SAVE:
        case CMD_SHUTDOWN:                          /* SHUTDOWN saves first */
            status = save_database(table, SAVE_FILE);
            break;
        default:                                    /* QUIT: the reply stays "OK" */
            break;
    }

    if (status != STATUS_OK) {
        snprintf(reply, reply_size, "(error) %s", ERRORS[status]);
    }
    if (type == CMD_QUIT) {
        return CLOSE_CLIENT;
    }
    return type == CMD_SHUTDOWN ? STOP_SERVER : KEEP_GOING;
}
