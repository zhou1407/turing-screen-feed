#include "ts.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ts_config_defaults(ts_config *c)
{
    memset(c, 0, sizeof(*c));
    strcpy(c->port, "auto");
    strcpy(c->iface, "auto");
    strcpy(c->wan_iface, "auto");
    strcpy(c->temp_source, "auto");
    strcpy(c->disk, "auto");
    c->brightness = 80;
    c->interval = 2.0;
    c->show_memory = 1;
    c->show_disk = 1;
    c->show_wan = 1;
    c->invert = 0;
    c->mirror = 0;
    c->delta = 1;
    c->rotation = 0;
}

static int parse_bool(const char *v, int *out)
{
    if (!strcasecmp(v, "1") || !strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcasecmp(v, "on")) {
        *out = 1;
        return 0;
    }
    if (!strcasecmp(v, "0") || !strcasecmp(v, "false") || !strcasecmp(v, "no") || !strcasecmp(v, "off")) {
        *out = 0;
        return 0;
    }
    return -1;
}

/* Return the value part of an UCI "option key value" line.  Supports
 * 'single quoted', "double quoted" and unquoted values, including a trailing
 * comment after a quoted value. */
static char *extract_value(char *p)
{
    while (*p && isspace((unsigned char)*p))
        p++;
    if (*p == '\'' || *p == '"') {
        char q = *p++;
        char *e = strchr(p, q);
        if (e)
            *e = '\0';
        return p;
    }
    char *e = p;
    while (*e && !isspace((unsigned char)*e) && *e != '#')
        e++;
    *e = '\0';
    return p;
}

static void set_str(char *dst, size_t n, const char *v)
{
    if (!v[0])
        v = "auto";
    snprintf(dst, n, "%s", v);
}

/* UCI "list temp_source 'id'" entries are folded into the same comma-separated
 * field as the legacy "option temp_source".  Keeping one field also keeps
 * command-line overrides and the monitor interface simple. */
static void add_temp_source(ts_config *c, const char *v)
{
    if (!v[0])
        return;
    if (!strcmp(c->temp_source, "auto") || !strcmp(v, "auto"))
        c->temp_source[0] = '\0';
    if (c->temp_source[0]) {
        size_t used = strlen(c->temp_source);
        if (used + 1 >= sizeof(c->temp_source))
            return;
        c->temp_source[used++] = ',';
        c->temp_source[used] = '\0';
    }
    size_t used = strlen(c->temp_source), add = strlen(v);
    if (used + add >= sizeof(c->temp_source)) {
        fprintf(stderr, "turing-screen: temperature source list is too long; ignored '%s'\n", v);
        return;
    }
    memcpy(c->temp_source + used, v, add + 1);
}

int ts_config_load(ts_config *c, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    char line[2048];
    while (fgets(line, sizeof(line), f)) {
        char *p = ts_trim(line);
        if (!*p || *p == '#')
            continue;
        char *sp = p;
        while (*sp && !isspace((unsigned char)*sp))
            sp++;
        if (!*sp)
            continue;
        *sp++ = '\0';
        int is_list = !strcmp(p, "list");
        if (strcmp(p, "option") != 0 && !is_list)
            continue; /* config / package / anything else are ignored */
        char *val = ts_trim(sp);
        char *k = val;
        while (*k && !isspace((unsigned char)*k))
            k++;
        if (!*k)
            continue;
        *k++ = '\0';
        char *v = extract_value(k);

        if (!strcmp(val, "port")) {
            set_str(c->port, sizeof(c->port), v);
        } else if (!strcmp(val, "iface")) {
            set_str(c->iface, sizeof(c->iface), v);
        } else if (!strcmp(val, "wan_iface")) {
            set_str(c->wan_iface, sizeof(c->wan_iface), v);
        } else if (!strcmp(val, "temp_source")) {
            if (is_list)
                add_temp_source(c, v);
            else
                set_str(c->temp_source, sizeof(c->temp_source), v);
        } else if (!strcmp(val, "disk")) {
            set_str(c->disk, sizeof(c->disk), v);
        } else if (!strcmp(val, "brightness")) {
            char *end = NULL;
            long n = strtol(v, &end, 10);
            if (end != v) {
                if (n < 0)
                    n = 0;
                if (n > 100)
                    n = 100;
                c->brightness = (int)n;
            } else {
                fprintf(stderr, "turing-screen: invalid brightness value '%s' ignored\n", v);
            }
        } else if (!strcmp(val, "interval")) {
            char *end = NULL;
            double d = strtod(v, &end);
            /* The runtime-measured refresh cost is the only lower bound.
             * There is deliberately no fixed upper bound. */
            while (end && isspace((unsigned char)*end))
                end++;
            if (end != v && (!*end) && isfinite(d) && d > 0.0) {
                c->interval = d;
            } else {
                fprintf(stderr, "turing-screen: invalid interval value '%s' ignored\n", v);
            }
        } else if (!strcmp(val, "show_memory")) {
            if (parse_bool(v, &c->show_memory) != 0)
                fprintf(stderr, "turing-screen: invalid show_memory value '%s' ignored\n", v);
        } else if (!strcmp(val, "show_disk")) {
            if (parse_bool(v, &c->show_disk) != 0)
                fprintf(stderr, "turing-screen: invalid show_disk value '%s' ignored\n", v);
        } else if (!strcmp(val, "show_wan")) {
            if (parse_bool(v, &c->show_wan) != 0)
                fprintf(stderr, "turing-screen: invalid show_wan value '%s' ignored\n", v);
        } else if (!strcmp(val, "show_threads") || !strcmp(val, "top_n")) {
            /* v1.x migration: thread display was replaced by disk usage. */
            fprintf(stderr, "turing-screen: option '%s' is obsolete; ignored (thread display removed)\n", val);
        } else if (!strcmp(val, "invert")) {
            if (parse_bool(v, &c->invert) != 0)
                fprintf(stderr, "turing-screen: invalid invert value '%s' ignored\n", v);
        } else if (!strcmp(val, "mirror")) {
            if (parse_bool(v, &c->mirror) != 0)
                fprintf(stderr, "turing-screen: invalid mirror value '%s' ignored\n", v);
        } else if (!strcmp(val, "delta")) {
            if (parse_bool(v, &c->delta) != 0)
                fprintf(stderr, "turing-screen: invalid delta value '%s' ignored\n", v);
        } else if (!strcmp(val, "rotation")) {
            char *end = NULL;
            long n = strtol(v, &end, 10);
            while (end && isspace((unsigned char)*end)) end++;
            if (end != v && end && !*end && (n == 0 || n == 90 || n == 180 || n == 270)) c->rotation = (int)n;
            else fprintf(stderr, "turing-screen: invalid rotation value '%s' ignored (use 0, 90, 180 or 270)\n", v);
        } else if (!strcmp(val, "enabled")) {
            /* Consumed by /etc/init.d/turing-screen, not by the daemon. */
        } else if (is_list) {
            fprintf(stderr, "turing-screen: unknown list option '%s' ignored\n", val);
        } else {
            fprintf(stderr, "turing-screen: unknown option '%s' ignored\n", val);
        }
    }
    if (!c->temp_source[0])
        strcpy(c->temp_source, "auto");
    fclose(f);
    return 0;
}
