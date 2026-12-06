/*
 * The few POSIX calls our own files use that Windows (MinGW) lacks.
 * Include after the system headers. Nothing here on other systems.
 */
#ifndef DAH_COMPAT_H
#define DAH_COMPAT_H

#ifdef _WIN32
#include <stdlib.h>

/* _putenv_s changes the C runtime's environment and the process's (so getenv
 * and the Win32 API both see it); an empty value removes the variable. */
static inline int dah_setenv(const char *name, const char *value, int overwrite)
{
    if (!overwrite && getenv(name))
        return 0;
    return _putenv_s(name, value) ? -1 : 0;
}
static inline int dah_unsetenv(const char *name)
{
    return _putenv_s(name, "") ? -1 : 0;
}
#define setenv dah_setenv
#define unsetenv dah_unsetenv
#endif

#endif
