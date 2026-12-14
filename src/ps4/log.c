#include <stdio.h>

#include "log.h"

// stdout is the log file main.c opens, so no colour codes here.
void platformLog(const logType type, const char* format, va_list va) {
    static const char* const prefixes[] = {
        [LOG_TYPE_NORMAL] = "", [LOG_TYPE_WARNING] = "Warning: ", [LOG_TYPE_ERROR] = "Error: ", [LOG_TYPE_DEBUG] = "Debug: ",
    };
    fputs(prefixes[type], stdout);
    vfprintf(stdout, format, va);
}
