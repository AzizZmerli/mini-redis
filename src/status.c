/*
 * status.c
 * Small helpers used by several files.
 */
#include <string.h>
#include "status.h"

const char *status_message(Status status)
{
    switch (status) {
        case STATUS_OK:           return "ok";
        case STATUS_NOT_FOUND:    return "key not found";
        case STATUS_NO_MEMORY:    return "out of memory";
        case STATUS_NOT_INTEGER:  return "value is not an integer";
        case STATUS_OUT_OF_RANGE: return "number is too big";
        case STATUS_TOO_LONG:     return "key or value is too long";
        case STATUS_FILE_ERROR:   return "could not read or write the save file";
    }
    return "unknown error";
}

int is_number(const char *text)
{
    int i = 0;
    int digits = 0;

    if (text[0] == '-') {
        i = 1;
    }
    while (text[i] != '\0') {
        if (text[i] < '0' || text[i] > '9') {
            return 0;
        }
        digits++;
        i++;
    }
    /* at least 1 digit, and not more than 18 so it fits in a long long */
    return digits > 0 && digits <= 18;
}
