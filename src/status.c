/*
 * status.c
 * Converts Status codes into readable messages.
 */
#include "status.h"

const char *status_to_string(Status status)
{
    switch (status) {
        case STATUS_OK:          return "OK";
        case STATUS_NOT_FOUND:   return "key not found";
        case STATUS_NO_MEMORY:   return "out of memory";
        case STATUS_NOT_INTEGER: return "value is not an integer or out of range";
        case STATUS_OVERFLOW:    return "increment or decrement would overflow";
        case STATUS_INVALID_ARG: return "invalid argument";
        case STATUS_IO_ERROR:    return "file input/output error";
    }
    return "unknown status";
}
