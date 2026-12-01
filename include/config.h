/*
 * config.h
 * All the constants of the project in one place.
 * If we want to change a limit, we only change it here.
 */
#ifndef CONFIG_H
#define CONFIG_H

/* Server */
#define SERVER_PORT     6379         /* same port as the real Redis */
#define SAVE_FILE       "dump.mrdb"  /* file used by SAVE and SHUTDOWN */
#define MAXPENDING      16           /* connections waiting in listen() */

/* Thread pool (Module V) */
#define POOL_SIZE       16           /* worker threads = clients served at the same time */
#define QUEUE_SIZE      32           /* clients waiting for a free worker */

/* Limits, so a client can't send us anything too big */
#define MAX_ARGS        8            /* words in one command */
#define MAX_KEY_LEN     64           /* characters in a key */
#define MAX_VALUE_LEN   512          /* characters in a value */
#define MAX_KEYS_REPLY  100          /* keys returned by KEYS */
#define MAX_NUMBER      999999999999999999LL  /* biggest value for INCR */

/* Buffers */
#define INPUT_SIZE      8192         /* bytes we keep from one client */
#define REPLY_SIZE      8192         /* bytes of one reply */

/* Hash table: must be a power of two, because we use & instead of % */
#define NUM_BUCKETS     1024

/* Debug messages only exist when we compile with -DDEBUG (Module III) */
#ifdef DEBUG
#define DEBUG_PRINT(msg) printf("[debug] %s:%d: %s\n", __FILE__, __LINE__, msg)
#else
#define DEBUG_PRINT(msg)
#endif

#endif
