/* Host shims so firmware sources build with MinGW gcc on Windows. */
#pragma once
#include <time.h>
#if defined(_WIN32) && !defined(localtime_r)
static inline struct tm *mt_localtime_r(const time_t *t, struct tm *tm)
{
    localtime_s(tm, t);
    return tm;
}
#define localtime_r mt_localtime_r
#endif
