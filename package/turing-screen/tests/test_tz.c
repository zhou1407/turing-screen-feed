/* Host regression: router-local clock selected from POSIX TZ text, no zone suffix. */
#include <stdio.h>
#include <string.h>
#include "render.c"
static int g_timefails;
static void clock_for(const char *tzpath, const char *expect, const char *label) {
#ifdef _WIN32
    _putenv_s("TS_TZ_FILE", tzpath);
#else
    setenv("TS_TZ_FILE", tzpath, 1);
#endif
    sync_router_tz();
    time_t t = 1797659599; struct tm *lt = localtime(&t); char b[32] = "";
    if (lt) strftime(b, sizeof b, "%H:%M:%S", lt);
    printf("%s: %s (expected %s) %s\n", label, b, expect, strcmp(b, expect)==0 ? "PASS" : "FAIL");
    if (strcmp(b, expect)!=0) g_timefails++;
    if (strlen(b)!=8) g_timefails++;
}
int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "usage: test_tz CST8file UTCfile ESTfile\n"); return 2; }
    clock_for(argv[1], "13:53:19", "CST-8  (router /etc/TZ, Asia/Shanghai)");
    clock_for(argv[2], "05:53:19", "UTC0   (NTP epoch in UTC)");
    clock_for(argv[3], "00:53:19", "EST5EDT (winter standard time, UTC-5)");
    clock_for(argv[1], "13:53:19", "CST-8  (switch back within same process)");
    printf("RESULT: %s (%d failures)\n", g_timefails ? "FAILED" : "TZ TESTS PASSED", g_timefails);
    return g_timefails ? 1 : 0;
}
