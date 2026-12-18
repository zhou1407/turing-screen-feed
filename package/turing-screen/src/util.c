#include "ts.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

double ts_now(void)
{
#ifdef _WIN32
    LARGE_INTEGER freq, ctr;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&ctr);
    return (double)ctr.QuadPart / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
#endif
}

void ts_sleep_ms(int ms)
{
    if (ms <= 0)
        return;
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) < 0 && errno == EINTR)
        ;
#endif
}

char *ts_trim(char *s)
{
    while (*s && isspace((unsigned char)*s))
        s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = '\0';
    return s;
}

int ts_join_path(const char *root, const char *rel, char *out, size_t outsz)
{
    while (*rel == '/')
        rel++;
    if (!root || !root[0]) {
        return snprintf(out, outsz, "/%s", rel) < (int)outsz ? 0 : -1;
    }
    size_t l = strlen(root);
    while (l > 1 && root[l - 1] == '/')
        l--;
    int n = snprintf(out, outsz, "%.*s/%s", (int)l, root, rel);
    return (n > 0 && (size_t)n < outsz) ? 0 : -1;
}

int ts_read_file(const char *root, const char *rel, char *buf, size_t bufsz)
{
    char path[1024];
    if (ts_join_path(root, rel, path, sizeof(path)) != 0 || bufsz == 0)
        return -1;
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    size_t n = fread(buf, 1, bufsz - 1, f);
    if (ferror(f)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[n] = '\0';
    return 0;
}

long long ts_read_ll(const char *root, const char *rel, long long dflt)
{
    char buf[128];
    if (ts_read_file(root, rel, buf, sizeof(buf)) != 0)
        return dflt;
    char *end = NULL;
    long long v = strtoll(buf, &end, 10);
    if (end == buf)
        return dflt;
    return v;
}

int ts_path_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}
