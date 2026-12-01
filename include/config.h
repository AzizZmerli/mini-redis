/*
 * config.h
 * Global constants and logging macros for Mini-Redis.
 *
 * Everything that is a "magic number" lives here so we only
 * have to change it in one place (preprocessor, Module 3).
 */
#ifndef CONFIG_H
#define CONFIG_H

#include <stdio.h>

/* ---------- Server settings ---------- */
#define DEFAULT_PORT        6379          /* same port as the real Redis   */
#define DEFAULT_SAVE_FILE   "dump.mrdb"   /* where SAVE writes the data    */
#define LISTEN_BACKLOG      16            /* pending connections queue     */
#define MAX_CLIENTS         64            /* max clients at the same time  */

/* ---------- Protocol limits (input sanitizing) ---------- */
#define READ_BUFFER_SIZE    4096          /* bytes read per recv() call    */
#define MAX_REQUEST_SIZE    (1024 * 1024) /* 1 MB max for one request      */
#define MAX_ARGS            64            /* max words in one command      */
#define MAX_ARG_LENGTH      (512 * 1024)  /* 512 KB max for one key/value  */

/* ---------- Hash table settings ---------- */
#define INITIAL_CAPACITY    16            /* must be a power of two        */
#define MAX_LOAD_FACTOR     0.75          /* grow when entries/buckets > it */

/* ---------- Logging macros ----------
 * LOG_INFO and LOG_ERROR always print.
 * LOG_DEBUG only exists when we compile with -DDEBUG
 * (conditional compilation, Module 3). In a normal build
 * it becomes an empty statement and costs nothing.
 */
/* flockfile() keeps the 3 fprintf calls together, so lines printed by
 * different client threads at the same moment do not get mixed up. */
#define LOG_INFO(...)  do { flockfile(stdout); fprintf(stdout, "[INFO]  "); fprintf(stdout, __VA_ARGS__); fprintf(stdout, "\n"); fflush(stdout); funlockfile(stdout); } while (0)
#define LOG_ERROR(...) do { flockfile(stderr); fprintf(stderr, "[ERROR] "); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); funlockfile(stderr); } while (0)

#ifdef DEBUG
#define LOG_DEBUG(...) do { flockfile(stderr); fprintf(stderr, "[DEBUG] %s:%d: ", __FILE__, __LINE__); fprintf(stderr, __VA_ARGS__); fprintf(stderr, "\n"); funlockfile(stderr); } while (0)
#else
#define LOG_DEBUG(...) do { } while (0)
#endif

#endif /* CONFIG_H */
