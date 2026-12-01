/*
 * status.h
 * One shared list of result codes used by every module.
 * Using an enum instead of random -1 / -2 values makes the
 * code easier to read and the compiler can check it (Module 4).
 */
#ifndef STATUS_H
#define STATUS_H

typedef enum {
    STATUS_OK = 0,
    STATUS_NOT_FOUND,      /* key does not exist                  */
    STATUS_NO_MEMORY,      /* malloc / calloc / realloc failed    */
    STATUS_NOT_INTEGER,    /* INCR on a value that is not a number */
    STATUS_OVERFLOW,       /* INCR would overflow a long long     */
    STATUS_INVALID_ARG,    /* NULL pointer or bad parameter       */
    STATUS_IO_ERROR        /* file could not be read or written   */
} Status;

/* Returns a human readable message for a status code. */
const char *status_to_string(Status status);

#endif /* STATUS_H */
