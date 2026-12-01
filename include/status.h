/*
 * status.h
 * Return codes shared by the whole project (enum + typedef, Module IV).
 */
#ifndef STATUS_H
#define STATUS_H

typedef enum {
    STATUS_OK,
    STATUS_NOT_FOUND,
    STATUS_NO_MEMORY,
    STATUS_NOT_INTEGER,
    STATUS_OUT_OF_RANGE,
    STATUS_TOO_LONG,
    STATUS_FILE_ERROR
} Status;

const char *status_message(Status status);

/* Returns 1 if text is a whole number like "42" or "-7" (max 18 digits). */
int is_number(const char *text);

#endif
