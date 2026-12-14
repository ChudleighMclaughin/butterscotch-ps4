#include <stdio.h>

#include "log.h"

// Opened by main.c. Flushed on every line: a crash must not lose the lines before it.
FILE* ps4LogFile;

void platformLog(const logType type, const char* format, va_list va) {
    static const char* const prefixes[] = {
        [LOG_TYPE_NORMAL] = "", [LOG_TYPE_WARNING] = "Warning: ", [LOG_TYPE_ERROR] = "Error: ", [LOG_TYPE_DEBUG] = "Debug: ",
    };
    FILE* out = ps4LogFile ? ps4LogFile : stdout;
    fputs(prefixes[type], out);
    vfprintf(out, format, va);
    fflush(out);
}
