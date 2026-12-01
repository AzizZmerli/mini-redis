/* config.h - all the constants of the project in one place */
#ifndef CONFIG_H
#define CONFIG_H

#define PORT          6379         /* same port as the real Redis */
#define SAVE_FILE     "dump.mrdb"  /* used by SAVE and SHUTDOWN */
#define MAXPENDING    16           /* connections waiting in listen() */

#define POOL_SIZE     16           /* worker threads (Module V thread pool) */
#define QUEUE_SIZE    32           /* clients waiting for a free worker */

#define LINE_SIZE     1024         /* longest command line we accept */
#define REPLY_SIZE    4096         /* longest reply */
#define MAX_WORDS     5            /* SET key value EX 10 */
#define MAX_KEY_LEN   64
#define MAX_VALUE_LEN 512

#define NUM_BUCKETS   1024         /* power of two, so we can use & instead of % */

/* debug messages only exist when we compile with -DDEBUG (Module III) */
#ifdef DEBUG
#define DEBUG_PRINT(msg) \
    printf("[debug] %s:%d: %s\n", \
           __FILE__, __LINE__, msg)
#else
#define DEBUG_PRINT(msg)
#endif

#endif
