#include "ts.h"

#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef _WIN32
#include <sys/statvfs.h>
#endif

#define TS_PATHBUF 1536

/* ------------------------------------------------------------------ */
/* small helpers                                                       */
/* ------------------------------------------------------------------ */

static int is_number(const char *s)
{
    if (!*s)
        return 0;
    while (*s) {
        if (!isdigit((unsigned char)*s))
            return 0;
        s++;
    }
    return 1;
}

static int ci_eq(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static int ci_starts(const char *s, const char *prefix)
{
    while (*prefix) {
        if (!*s || tolower((unsigned char)*s) != tolower((unsigned char)*prefix))
            return 0;
        s++;
        prefix++;
    }
    return 1;
}

static int ci_contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < n && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == n)
            return 1;
    }
    return n == 0;
}

static void sort_ints(int *v, int n)
{
    for (int i = 1; i < n; i++) {
        int x = v[i], j = i - 1;
        while (j >= 0 && v[j] > x) {
            v[j + 1] = v[j];
            j--;
        }
        v[j + 1] = x;
    }
}

static double get_clk_tck(void)
{
#ifdef _WIN32
    return 100.0;
#else
    long v = sysconf(_SC_CLK_TCK);
    return v > 0 ? (double)v : 100.0;
#endif
}

/* ------------------------------------------------------------------ */
/* CPU usage (/proc/stat) and frequency                                */
/* ------------------------------------------------------------------ */

typedef struct {
    unsigned long long total;
    unsigned long long idle_all;
    int valid;
} cpu_prev_t;

static void read_cpuinfo_mhz(const char *root, double *mhz, int n)
{
    for (int i = 0; i < n; i++)
        mhz[i] = -1.0;
    char path[TS_PATHBUF];
    if (ts_join_path(root, "proc/cpuinfo", path, sizeof(path)) != 0)
        return;
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char line[512];
    int cur = -1;
    while (fgets(line, sizeof(line), f)) {
        char *t = line;
        while (*t == ' ' || *t == '\t')
            t++;
        char *colon = strchr(t, ':');
        if (!colon)
            continue;
        if (ci_starts(t, "processor")) {
            cur = atoi(colon + 1);
        } else if (cur >= 0 && cur < n && ci_starts(t, "cpu mhz")) {
            double d = strtod(colon + 1, NULL);
            if (d > 0)
                mhz[cur] = d;
        }
    }
    fclose(f);
}

static void sample_cpu(ts_monitor *m, ts_snapshot *out);

/* ------------------------------------------------------------------ */
/* network interfaces                                                  */
/* ------------------------------------------------------------------ */

typedef struct {
    char name[32];
    char oper[24];
    int speed; /* Mbps, -1 unknown */
} iface_entry_t;

static int scan_ifaces(const char *root, iface_entry_t *arr, int max)
{
    char path[TS_PATHBUF];
    if (ts_join_path(root, "sys/class/net", path, sizeof(path)) != 0)
        return 0;
    DIR *d = opendir(path);
    if (!d)
        return 0;
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < max) {
        if (de->d_name[0] == '.' || !strcmp(de->d_name, "lo"))
            continue;
        iface_entry_t *e = &arr[n];
        memset(e, 0, sizeof(*e));
        snprintf(e->name, sizeof(e->name), "%s", de->d_name);
        char rel[256], buf[64];
        snprintf(rel, sizeof(rel), "sys/class/net/%s/operstate", e->name);
        if (ts_read_file(root, rel, buf, sizeof(buf)) == 0) {
            char *s = ts_trim(buf);
            snprintf(e->oper, sizeof(e->oper), "%s", s);
        } else {
            strcpy(e->oper, "unknown");
        }
        snprintf(rel, sizeof(rel), "sys/class/net/%s/speed", e->name);
        long long sp = ts_read_ll(root, rel, -1);
        e->speed = (sp > 0 && sp < 1000000) ? (int)sp : -1;
        n++;
    }
    closedir(d);
    return n;
}

/* A Linux bridge master may count only CPU-handled traffic on accelerated
 * routers. For a selected bridge, sum its member port counters instead. */
typedef struct {
    char iface[32];
    int bridge;
    char members[TS_MAX_NET_MEMBERS][32];
    int nprev;
    int have_prev;
    long long prev_rx[TS_MAX_NET_MEMBERS];
    long long prev_tx[TS_MAX_NET_MEMBERS];
} net_tracker_t;

static int has_bridge_dir(const char *root, const char *iface)
{
    char rel[256], path[TS_PATHBUF];
    snprintf(rel, sizeof(rel), "sys/class/net/%s/brif", iface);
    if (ts_join_path(root, rel, path, sizeof(path)) != 0)
        return 0;
    DIR *d = opendir(path);
    if (!d)
        return 0;
    closedir(d);
    return 1;
}

static int scan_bridge_members(const char *root, const char *bridge,
                               char names[][32], int max)
{
    char rel[256], path[TS_PATHBUF];
    snprintf(rel, sizeof(rel), "sys/class/net/%s/brif", bridge);
    if (ts_join_path(root, rel, path, sizeof(path)) != 0)
        return 0;
    DIR *d = opendir(path);
    if (!d)
        return 0;
    int n = 0;
    struct dirent *de;
    while ((de = readdir(d)) != NULL && n < max) {
        if (de->d_name[0] == '.' || strlen(de->d_name) >= 32)
            continue;
        snprintf(names[n], 32, "%s", de->d_name);
        n++;
    }
    closedir(d);
    /* readdir order is not stable: sort so saved baselines match slots. */
    for (int i = 1; i < n; i++) {
        char x[32]; snprintf(x, sizeof(x), "%s", names[i]);
        int j = i - 1;
        while (j >= 0 && strcmp(names[j], x) > 0) {
            memcpy(names[j + 1], names[j], 32);
            j--;
        }
        memcpy(names[j + 1], x, 32);
    }
    return n;
}

static int iface_named(iface_entry_t *arr, int n, const char *name)
{
    for (int i = 0; i < n; i++)
        if (!strcmp(arr[i].name, name))
            return 1;
    return 0;
}

/* Read /proc/net/route (IPv4). Pick the lowest-metric default route device. */
static int default_route_iface(const char *root, char *out, size_t outsz)
{
    char path[TS_PATHBUF];
    if (ts_join_path(root, "proc/net/route", path, sizeof(path)) != 0)
        return -1;
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    char line[512], best[32] = "";
    unsigned long best_metric = (unsigned long)-1;
    if (!fgets(line, sizeof(line), f)) { fclose(f); return -1; }
    while (fgets(line, sizeof(line), f)) {
        char name[32];
        unsigned long dst, gw, flags, ref, use, metric, mask;
        if (sscanf(line, "%31s %lx %lx %lx %lx %lx %lx %lx", name, &dst, &gw,
                   &flags, &ref, &use, &metric, &mask) != 8)
            continue;
        if (dst != 0 || mask != 0 || !(flags & 1) || !strcmp(name, "lo"))
            continue;
        if (!best[0] || metric < best_metric) {
            snprintf(best, sizeof(best), "%s", name);
            best_metric = metric;
        }
    }
    fclose(f);
    if (!best[0])
        return -1;
    snprintf(out, outsz, "%s", best);
    return 0;
}

static void net_tracker_init(net_tracker_t *t, const char *root, const char *iface)
{
    memset(t, 0, sizeof(*t));
    if (!iface || !iface[0])
        return;
    snprintf(t->iface, sizeof(t->iface), "%s", iface);
    t->bridge = has_bridge_dir(root, t->iface);
}

/* Read one tracker and produce its metric object. A bridge sums every current
 * member's deltas; membership changes reset the baseline to avoid a false spike. */
static void sample_net_tracker(net_tracker_t *t, const char *root,
                               ts_net_metrics *out, double dt)
{
    memset(out, 0, sizeof(*out));
    out->link_mbps = -1;
    out->up = -1;
    if (!t->iface[0])
        return;
    snprintf(out->iface, sizeof(out->iface), "%s", t->iface);

    char names[TS_MAX_NET_MEMBERS][32];
    int n = 0;
    if (t->bridge) {
        n = scan_bridge_members(root, t->iface, names, TS_MAX_NET_MEMBERS);
        if (n <= 0) { t->have_prev = 0; t->nprev = 0; return; }
    } else {
        n = 1;
        snprintf(names[0], 32, "%s", t->iface);
    }
    int same = n == t->nprev;
    for (int i = 0; same && i < n; i++)
        if (strcmp(names[i], t->members[i]) != 0)
            same = 0;
    if (!same) {
        t->nprev = n;
        t->have_prev = 0;
        for (int i = 0; i < n; i++)
            memcpy(t->members[i], names[i], 32);
    }
    long long rxv[TS_MAX_NET_MEMBERS], txv[TS_MAX_NET_MEMBERS];
    for (int i = 0; i < n; i++) {
        char rel[320];
        snprintf(rel, sizeof(rel), "sys/class/net/%s/statistics/rx_bytes", names[i]);
        rxv[i] = ts_read_ll(root, rel, LLONG_MIN);
        snprintf(rel, sizeof(rel), "sys/class/net/%s/statistics/tx_bytes", names[i]);
        txv[i] = ts_read_ll(root, rel, LLONG_MIN);
        if (rxv[i] == LLONG_MIN || txv[i] == LLONG_MIN) {
            t->have_prev = 0;
            t->nprev = 0;
            return;
        }
    }
    out->present = 1;
    out->aggregated = t->bridge;
    out->member_count = n;
    size_t used = 0;
    for (int i = 0; i < n && used < sizeof(out->members); i++) {
        int w = snprintf(out->members + used, sizeof(out->members) - used, "%s%s",
                         i ? "," : "", names[i]);
        if (w > 0) used += (size_t)w;
    }

    char rel[256], buf[64];
    snprintf(rel, sizeof(rel), "sys/class/net/%s/speed", t->iface);
    long long sp = ts_read_ll(root, rel, -1);
    out->link_mbps = (sp > 0 && sp < 1000000) ? (int)sp : -1;
    snprintf(rel, sizeof(rel), "sys/class/net/%s/operstate", t->iface);
    if (ts_read_file(root, rel, buf, sizeof(buf)) == 0) {
        char *s = ts_trim(buf);
        if (!strcmp(s, "up"))
            out->up = 1;
        else if (!strcmp(s, "unknown") || !s[0]) {
            snprintf(rel, sizeof(rel), "sys/class/net/%s/carrier", t->iface);
            long long carrier = ts_read_ll(root, rel, -1);
            out->up = carrier == 1 ? 1 : -1;
        } else
            out->up = 0;
    }

    if (t->have_prev && dt > 0.0001) {
        double rxsum = 0, txsum = 0;
        for (int i = 0; i < n; i++) {
            if (rxv[i] >= t->prev_rx[i]) rxsum += (double)(rxv[i] - t->prev_rx[i]);
            if (txv[i] >= t->prev_tx[i]) txsum += (double)(txv[i] - t->prev_tx[i]);
        }
        out->rx_bps = rxsum / dt;
        out->tx_bps = txsum / dt;
    }
    for (int i = 0; i < n; i++) {
        t->prev_rx[i] = rxv[i];
        t->prev_tx[i] = txv[i];
    }
    t->have_prev = 1;
}


static int iface_score(const iface_entry_t *e)
{
    int s = strcmp(e->oper, "up") == 0 ? 100 : 0;
    if (!strcmp(e->name, "br-lan"))
        s += 45;
    else if (!strcmp(e->name, "eth0"))
        s += 40;
    else if (!strcmp(e->name, "wan"))
        s += 35;
    else if (!strncmp(e->name, "eth", 3))
        s += 15;
    else if (!strncmp(e->name, "en", 2))
        s += 8;
    if (e->speed > 0)
        s += 5;
    return s;
}

static int auto_iface_index(const iface_entry_t *arr, int n)
{
    int best = -1, best_score = -1;
    for (int i = 0; i < n; i++) {
        int s = iface_score(&arr[i]);
        if (s > best_score) {
            best_score = s;
            best = i;
        }
    }
    return best;
}

static int cmp_iface_name(const void *a, const void *b)
{
    return strcmp(((const iface_entry_t *)a)->name, ((const iface_entry_t *)b)->name);
}

void ts_list_ifaces(const char *root)
{
    iface_entry_t arr[64];
    int n = scan_ifaces(root, arr, 64);
    if (n <= 0) {
        printf("No network interfaces found under %s/sys/class/net\n", root && root[0] ? root : "");
        return;
    }
    int auto_idx = auto_iface_index(arr, n);
    qsort(arr, n, sizeof(arr[0]), cmp_iface_name);
    printf("Interfaces (copy a name to the iface option; loopback is skipped):\n");
    printf("  %-16s %-12s %s\n", "NAME", "STATE", "LINK");
    for (int i = 0; i < n; i++) {
        char sp[32];
        if (arr[i].speed > 0)
            snprintf(sp, sizeof(sp), "%d Mbps", arr[i].speed);
        else
            strcpy(sp, "unknown");
        printf("%c %-16s %-12s %s\n", i == auto_idx ? '*' : ' ', arr[i].name, arr[i].oper, sp);
    }
    if (auto_idx >= 0)
        printf("auto -> %s\n", arr[auto_idx].name);
}

/* ------------------------------------------------------------------ */
/* temperature sensors (hwmon + thermal zones)                         */
/* ------------------------------------------------------------------ */

typedef struct {
    char id[72];
    char label[128];
    char short_label[48];
    char rel[160];
    double c;
    int score;
} temp_entry_t;

/* Friendly names keep the multi-sensor strip readable at large font sizes.
 * The stable id and full kernel label remain available in --list-temps/JSON. */
static void make_short_label(char *out, size_t n, const char *raw, const char *lab, const char *id)
{
    char low[64] = "";
    size_t k = 0;
    for (; raw && raw[k] && k + 1 < sizeof(low); k++)
        low[k] = (char)tolower((unsigned char)raw[k]);
    low[k] = 0;
    if (strstr(low, "coretemp")) {
        if (ci_contains(lab, "package"))
            snprintf(out, n, "CPU PKG");
        else if (lab[0])
            snprintf(out, n, "CPU %.24s", lab);
        else
            snprintf(out, n, "CPU");
    } else if (strstr(low, "k10temp") || strstr(low, "zenpower")) {
        if (ci_contains(lab, "tctl"))
            snprintf(out, n, "CPU Tctl");
        else if (ci_contains(lab, "tdie"))
            snprintf(out, n, "CPU Tdie");
        else
            snprintf(out, n, "CPU");
    } else if (strstr(low, "cpu") || strstr(low, "soc") || strstr(low, "pkg")) {
        if (strstr(low, "gpu")) snprintf(out, n, "GPU");
        else if (strstr(low, "soc")) snprintf(out, n, "SoC");
        else if (strstr(low, "pkg") && !strstr(low, "cpu")) snprintf(out, n, "CPU PKG");
        else snprintf(out, n, "CPU");
    } else if (strstr(low, "gpu")) {
        snprintf(out, n, "GPU");
    } else if (strstr(low, "wifi") || strstr(low, "wlan") || strstr(low, "phy") ||
               strstr(low, "ath") || strstr(low, "mt76") || strstr(low, "brcm")) {
        const char *p = strstr(low, "phy");
        if (p && isdigit((unsigned char)p[3]))
            snprintf(out, n, "WiFi %c", p[3]);
        else
            snprintf(out, n, "WiFi");
    } else if (strstr(low, "nvme") || strstr(low, "ssd")) {
        snprintf(out, n, "NVMe");
    } else if (strstr(low, "acpi")) {
        snprintf(out, n, "ACPI");
    } else {
        const char *src = raw && raw[0] ? raw : id;
        size_t j = 0;
        for (; src && src[j] && j + 1 < sizeof(low) && j + 1 < n; j++)
            out[j] = src[j] == '_' ? ' ' : src[j];
        out[j] = 0;
        if (j > 8 && !strcmp(out + j - 8, " thermal"))
            out[j - 8] = 0;
    }
}

static int hwmon_score(const char *name, const char *label)
{
    if (ci_eq(name, "coretemp")) {
        int s = 1000;
        if (ci_contains(label, "package"))
            s += 100;
        else if (ci_contains(label, "tctl"))
            s += 80;
        else if (ci_contains(label, "core"))
            s += 20;
        return s;
    }
    if (ci_eq(name, "k10temp")) {
        int s = 1000;
        if (ci_contains(label, "tctl"))
            s += 100;
        else if (ci_contains(label, "tdie"))
            s += 90;
        return s;
    }
    if (ci_eq(name, "zenpower")) {
        int s = 980;
        if (ci_contains(label, "tctl"))
            s += 60;
        return s;
    }
    if (ci_eq(name, "cpu_thermal") || ci_eq(name, "cpu-thermal") || ci_eq(name, "cpu"))
        return 960;
    if (ci_eq(name, "x86_pkg_temp"))
        return 930;
    if (ci_eq(name, "soc_thermal") || ci_eq(name, "soc-thermal") || ci_eq(name, "soc"))
        return 920;
    if (ci_contains(name, "cpu") || ci_contains(name, "soc") || ci_contains(name, "package"))
        return 700;
    return 100;
}

static int thermal_score(const char *type)
{
    if (ci_eq(type, "x86_pkg_temp"))
        return 980;
    if (ci_contains(type, "cpu") &&
        (ci_contains(type, "thermal") || ci_contains(type, "temp") || ci_contains(type, "tsens")))
        return 950;
    if (ci_contains(type, "soc"))
        return 900;
    if (ci_contains(type, "pkg"))
        return 900;
    if (ci_contains(type, "tsens"))
        return 700;
    if (ci_contains(type, "thermal"))
        return 200;
    return 100;
}

/* returns an allocated array (caller free) and sets *out_n */
static temp_entry_t *scan_temps(const char *root, int *out_n)
{
    const int max = TS_MAX_TEMPS;
    temp_entry_t *arr = calloc((size_t)max, sizeof(*arr));
    if (!arr) {
        *out_n = 0;
        return NULL;
    }
    int n = 0;
    char path[TS_PATHBUF];

    /* --- hwmon --- */
    if (ts_join_path(root, "sys/class/hwmon", path, sizeof(path)) == 0) {
        DIR *d = opendir(path);
        if (d) {
            int nums[64], cnt = 0;
            struct dirent *de;
            while ((de = readdir(d)) != NULL && cnt < 64) {
                if (strncmp(de->d_name, "hwmon", 5) != 0)
                    continue;
                char *end = NULL;
                long v = strtol(de->d_name + 5, &end, 10);
                if (end == de->d_name + 5 || *end != '\0' || v < 0 || v > 9999)
                    continue;
                int dup = 0;
                for (int i = 0; i < cnt; i++)
                    if (nums[i] == (int)v)
                        dup = 1;
                if (!dup)
                    nums[cnt++] = (int)v;
            }
            closedir(d);
            sort_ints(nums, cnt);
            for (int k = 0; k < cnt && n < max; k++) {
                char rel[160], name[64] = "", buf[128];
                snprintf(rel, sizeof(rel), "sys/class/hwmon/hwmon%d/name", nums[k]);
                if (ts_read_file(root, rel, buf, sizeof(buf)) == 0) {
                    char *s = ts_trim(buf);
                    snprintf(name, sizeof(name), "%s", s);
                }
                for (int t = 1; t <= 16 && n < max; t++) {
                    snprintf(rel, sizeof(rel), "sys/class/hwmon/hwmon%d/temp%d_input", nums[k], t);
                    long long val = ts_read_ll(root, rel, LLONG_MIN);
                    if (val == LLONG_MIN)
                        continue;
                    temp_entry_t *e = &arr[n];
                    memset(e, 0, sizeof(*e));
                    snprintf(e->id, sizeof(e->id), "hwmon%d/temp%d_input", nums[k], t);
                    snprintf(e->rel, sizeof(e->rel), "%s", rel);
                    snprintf(rel, sizeof(rel), "sys/class/hwmon/hwmon%d/temp%d_label", nums[k], t);
                    char lab[96] = "";
                    if (ts_read_file(root, rel, buf, sizeof(buf)) == 0) {
                        char *s = ts_trim(buf);
                        snprintf(lab, sizeof(lab), "%s", s);
                    }
                    if (lab[0])
                        snprintf(e->label, sizeof(e->label), "%s: %s", name[0] ? name : "hwmon", lab);
                    else
                        snprintf(e->label, sizeof(e->label), "%s: temp%d", name[0] ? name : "hwmon", t);
                    make_short_label(e->short_label, sizeof(e->short_label), name[0] ? name : "hwmon", lab, e->id);
                    e->c = (double)val / 1000.0;
                    e->score = hwmon_score(name, lab);
                    n++;
                }
            }
        }
    }

    /* --- thermal zones --- */
    if (ts_join_path(root, "sys/class/thermal", path, sizeof(path)) == 0) {
        DIR *d = opendir(path);
        if (d) {
            int nums[64], cnt = 0;
            struct dirent *de;
            while ((de = readdir(d)) != NULL && cnt < 64) {
                if (strncmp(de->d_name, "thermal_zone", 12) != 0)
                    continue;
                char *end = NULL;
                long v = strtol(de->d_name + 12, &end, 10);
                if (end == de->d_name + 12 || *end != '\0' || v < 0 || v > 9999)
                    continue;
                int dup = 0;
                for (int i = 0; i < cnt; i++)
                    if (nums[i] == (int)v)
                        dup = 1;
                if (!dup)
                    nums[cnt++] = (int)v;
            }
            closedir(d);
            sort_ints(nums, cnt);
            for (int k = 0; k < cnt && n < max; k++) {
                char rel[160], type[96] = "", buf[128];
                snprintf(rel, sizeof(rel), "sys/class/thermal/thermal_zone%d/type", nums[k]);
                if (ts_read_file(root, rel, buf, sizeof(buf)) == 0) {
                    char *s = ts_trim(buf);
                    snprintf(type, sizeof(type), "%s", s);
                } else {
                    snprintf(type, sizeof(type), "thermal_zone%d", nums[k]);
                }
                snprintf(rel, sizeof(rel), "sys/class/thermal/thermal_zone%d/temp", nums[k]);
                long long val = ts_read_ll(root, rel, LLONG_MIN);
                if (val == LLONG_MIN)
                    continue;
                temp_entry_t *e = &arr[n];
                memset(e, 0, sizeof(*e));
                snprintf(e->id, sizeof(e->id), "thermal_zone%d", nums[k]);
                snprintf(e->rel, sizeof(e->rel), "%s", rel);
                snprintf(e->label, sizeof(e->label), "%s", type);
                make_short_label(e->short_label, sizeof(e->short_label), type, "", e->id);
                /* thermal_zoneN often mirrors a hwmon sensor (cpu-thermal vs
                 * cpu_thermal). Suffix the short display name so selecting both
                 * remains unambiguous; the stable id in JSON stays thermal_zoneN. */
                if (strlen(e->short_label) + 3 < sizeof(e->short_label))
                    strcat(e->short_label, " TZ");
                e->c = (double)val / 1000.0;
                e->score = thermal_score(type);
                n++;
            }
        }
    }

    *out_n = n;
    return arr;
}

static int auto_temp_index(const temp_entry_t *arr, int n)
{
    int best = -1, best_score = -1;
    for (int i = 0; i < n; i++) {
        if (arr[i].score > best_score) {
            best_score = arr[i].score;
            best = i;
        }
    }
    return best;
}

void ts_list_temps(const char *root)
{
    int n = 0;
    temp_entry_t *arr = scan_temps(root, &n);
    if (!arr)
        return;
    int autoidx = auto_temp_index(arr, n);
    if (n == 0) {
        printf("No temperature sensors found under %s/sys/class/{hwmon,thermal}\n", root && root[0] ? root : "");
        free(arr);
        return;
    }
    printf("Temperature sources (copy ids to temp_source list, up to %d):\n", TS_MAX_SELECTED_TEMPS);
    for (int i = 0; i < n; i++) {
        printf("%c %-24s %7.1f C  %-16s %s\n", i == autoidx ? '*' : ' ', arr[i].id, arr[i].c,
               arr[i].short_label, arr[i].label);
    }
    if (autoidx >= 0)
        printf("auto -> %s (%s)\n", arr[autoidx].id, arr[autoidx].label);
    free(arr);
}

/* ------------------------------------------------------------------ */
/* monitor object + state                                              */
/* ------------------------------------------------------------------ */

struct ts_monitor {
    ts_config cfg;
    char root[768];
    net_tracker_t net_lan, net_wan;
    temp_entry_t temps[TS_MAX_SELECTED_TEMPS];
    int temp_n;
    cpu_prev_t cpu_prev[TS_MAX_CORES];
    int cpu_known;
    char disk_mount[128];
    int have_disk;
    double clk_tck;
    double last_time;
    int have_last;
};

static void sample_cpu(ts_monitor *m, ts_snapshot *out)
{
    char path[TS_PATHBUF];
    if (ts_join_path(m->root, "proc/stat", path, sizeof(path)) != 0)
        return;
    FILE *f = fopen(path, "r");
    if (!f)
        return;

    cpu_prev_t next[TS_MAX_CORES];
    memset(next, 0, sizeof(next));
    double usage[TS_MAX_CORES];
    memset(usage, 0, sizeof(usage));

    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "cpu", 3) != 0 || !isdigit((unsigned char)line[3]))
            continue;
        char *end = NULL;
        long idx = strtol(line + 3, &end, 10);
        if (idx < 0 || idx >= TS_MAX_CORES)
            continue;
        char *p = end;
        unsigned long long v[8] = {0};
        for (int i = 0; i < 8; i++) {
            while (*p == ' ' || *p == '\t')
                p++;
            if (!*p || *p == '\n' || *p == '\r')
                break;
            char *e = NULL;
            unsigned long long x = strtoull(p, &e, 10);
            if (e == p)
                break;
            v[i] = x;
            p = e;
        }
        unsigned long long total = 0;
        for (int i = 0; i < 8; i++)
            total += v[i];
        unsigned long long idle_all = v[3] + v[4];
        next[idx].total = total;
        next[idx].idle_all = idle_all;
        next[idx].valid = 1;
        if (m->cpu_known && m->cpu_prev[idx].valid && total > m->cpu_prev[idx].total) {
            unsigned long long dt = total - m->cpu_prev[idx].total;
            double di = (double)idle_all - (double)m->cpu_prev[idx].idle_all;
            double u = 100.0 * ((double)dt - di) / (double)dt;
            if (u < 0)
                u = 0;
            if (u > 100)
                u = 100;
            usage[idx] = u;
        }
    }
    fclose(f);

    int count = 0;
    double sum = 0;
    for (int i = 0; i < TS_MAX_CORES; i++) {
        if (next[i].valid)
            count++;
        out->cpu.usage[i] = usage[i];
        sum += usage[i];
    }
    memcpy(m->cpu_prev, next, sizeof(next));
    m->cpu_known = 1;
    out->cpu.ncpu = count;
    out->cpu.shown = count;
    out->cpu.avg_usage = count ? sum / count : 0;
    if (count == 0)
        return;

    double cinfo[TS_MAX_CORES];
    read_cpuinfo_mhz(m->root, cinfo, TS_MAX_CORES);
    char rel[256];
    for (int i = 0; i < TS_MAX_CORES; i++) {
        if (!next[i].valid)
            continue;
        double mhz = -1;
        snprintf(rel, sizeof(rel), "sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", i);
        long long k = ts_read_ll(m->root, rel, -1);
        if (k > 0) {
            mhz = (double)k / 1000.0;
        } else {
            snprintf(rel, sizeof(rel), "sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_cur_freq", i);
            k = ts_read_ll(m->root, rel, -1);
            if (k > 0)
                mhz = (double)k / 1000.0;
            else if (cinfo[i] > 0)
                mhz = cinfo[i];
        }
        out->cpu.freq_mhz[i] = mhz > 0 ? mhz : 0;
    }
}

static void sample_net(ts_monitor *m, ts_snapshot *out, double dt)
{
    sample_net_tracker(&m->net_lan, m->root, &out->net, dt);
    if (m->cfg.show_wan)
        sample_net_tracker(&m->net_wan, m->root, &out->wan, dt);
}

static void sample_temp(ts_monitor *m, ts_snapshot *out)
{
    out->ntemps = m->temp_n;
    for (int k = 0; k < m->temp_n; k++) {
        ts_temp_metrics *t = &out->temps[k];
        const temp_entry_t *e = &m->temps[k];
        snprintf(t->id, sizeof(t->id), "%s", e->id);
        snprintf(t->label, sizeof(t->label), "%s", e->label);
        snprintf(t->short_label, sizeof(t->short_label), "%s", e->short_label);
        long long v = ts_read_ll(m->root, e->rel, LLONG_MIN);
        if (v != LLONG_MIN) {
            t->valid = 1;
            t->temp_c = (double)v / 1000.0;
        }
    }
    /* Keep the original single-object JSON field as an alias of the first. */
    if (m->temp_n > 0)
        out->temp = out->temps[0];
}

static void sample_mem(ts_monitor *m, ts_snapshot *out)
{
    char path[TS_PATHBUF];
    if (ts_join_path(m->root, "proc/meminfo", path, sizeof(path)) != 0)
        return;
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    double total = 0, avail = -1, free_kb = 0, buffers = 0, cached = 0;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char key[48];
        double val = 0;
        if (sscanf(line, "%47s %lf", key, &val) != 2)
            continue;
        if (!strcmp(key, "MemTotal:"))
            total = val;
        else if (!strcmp(key, "MemAvailable:"))
            avail = val;
        else if (!strcmp(key, "MemFree:"))
            free_kb = val;
        else if (!strcmp(key, "Buffers:"))
            buffers = val;
        else if (!strcmp(key, "Cached:"))
            cached = val;
    }
    fclose(f);
    if (total <= 0)
        return;
    if (avail < 0)
        avail = free_kb + buffers + cached;
    if (avail < 0)
        avail = 0;
    if (avail > total)
        avail = total;
    out->mem.total_kb = total;
    out->mem.available_kb = avail;
    out->mem.used_kb = total - avail;
    out->mem.used_pct = 100.0 * (total - avail) / total;
}

/* ------------------------------------------------------------------ */
/* storage filesystems (v2: replaces top-thread display entirely)       */
/* ------------------------------------------------------------------ */

typedef struct {
    char mount[128];
    char source[128];
    char fstype[32];
    double total_kb, used_kb, avail_kb, used_pct;
} disk_entry_t;

static int has_opt(const char *opts, const char *needle)
{
    size_t nl = strlen(needle);
    const char *p = opts;
    while (p && *p) {
        const char *e = strchr(p, ',');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        if (n == nl && !strncmp(p, needle, nl))
            return 1;
        p = e ? e + 1 : NULL;
    }
    return 0;
}

static void unescape_mount(char *s)
{
    char *r = s, *w = s;
    while (*r) {
        if (r[0] == '\\' && r[1] >= '0' && r[1] <= '7' && r[2] >= '0' && r[2] <= '7' && r[3] >= '0' && r[3] <= '7') {
            *w++ = (char)(((r[1] - '0') << 6) | ((r[2] - '0') << 3) | (r[3] - '0'));
            r += 4;
        } else {
            *w++ = *r++;
        }
    }
    *w = '\0';
}

static int pseudo_fs(const char *t)
{
    static const char *skip[] = {
        "proc", "sysfs", "devtmpfs", "tmpfs", "ramfs", "devpts", "debugfs",
        "tracefs", "securityfs", "pstore", "cgroup", "cgroup2", "bpf", "mqueue",
        "configfs", "efivarfs", "autofs", "rpc_pipefs", "fusectl", "hugetlbfs",
        "nsfs", "binfmt_misc", "selinuxfs", "squashfs", NULL
    };
    for (int i = 0; skip[i]; i++)
        if (!strcmp(t, skip[i]))
            return 1;
    return 0;
}

static int disk_rank(const disk_entry_t *d)
{
    int score = 100;
    if (!strcmp(d->mount, "/overlay"))
        score = 1000;
    else if (!strcmp(d->mount, "/"))
        score = 700;
    else if (strstr(d->mount, "/overlay"))
        score = 650;
    else if (strncmp(d->mount, "/mnt", 4) == 0 || strncmp(d->mount, "/data", 5) == 0 ||
             strncmp(d->mount, "/srv", 4) == 0 || strncmp(d->mount, "/usb", 4) == 0 ||
             strncmp(d->mount, "/volume", 7) == 0 || strncmp(d->mount, "/media", 6) == 0 ||
             strncmp(d->mount, "/home", 5) == 0 || strncmp(d->mount, "/opt", 4) == 0)
        score = 400;
    if (!strcmp(d->fstype, "f2fs") || !strcmp(d->fstype, "ext4") || !strcmp(d->fstype, "ext3") ||
        !strcmp(d->fstype, "ubifs") || !strcmp(d->fstype, "ubifs") || !strcmp(d->fstype, "jffs2") ||
        !strcmp(d->fstype, "xfs") || !strcmp(d->fstype, "btrfs"))
        score += 40;
    else if (!strcmp(d->fstype, "overlay"))
        score += 20;
    return score;
}

static int auto_disk_index(const disk_entry_t *d, int n)
{
    int best = -1;
    for (int i = 0; i < n; i++)
        if (d[i].total_kb > 0 && (best < 0 || disk_rank(&d[i]) > disk_rank(&d[best])))
            best = i;
    return best;
}

/* Returns mount points that are currently readable+writable and have capacity.
 * A fixture may provide <root>/proc/ts_mock_disks with lines:
 *   mountpoint source fstype total_kb used_kb available_kb rw|ro
 * This also keeps regression runs deterministic on Windows, where statvfs is absent. */
static int scan_disks(const char *root, disk_entry_t *arr, int max)
{
    char path[TS_PATHBUF];
    int n = 0;
    if (ts_join_path(root, "proc/ts_mock_disks", path, sizeof(path)) == 0) {
        FILE *mf = fopen(path, "r");
        if (mf) {
            char line[1024];
            while (fgets(line, sizeof(line), mf) && n < max) {
                disk_entry_t d;
                char mode[16];
                double tk, uk, ak;
                memset(&d, 0, sizeof(d));
                if (sscanf(line, "%127s %127s %31s %lf %lf %lf %15s", d.mount, d.source, d.fstype, &tk, &uk, &ak, mode) != 7)
                    continue;
                if (strcmp(mode, "rw") || pseudo_fs(d.fstype) || tk <= 0 || uk < 0 || ak < 0 || uk + ak <= 0)
                    continue;
                d.total_kb = tk; d.used_kb = uk; d.avail_kb = ak;
                d.used_pct = 100.0 * uk / (uk + ak);
                arr[n++] = d;
            }
            fclose(mf);
            return n;
        }
    }
#ifndef _WIN32
    if (ts_join_path(root, "proc/mounts", path, sizeof(path)) == 0) {
        FILE *f = fopen(path, "r");
        if (f) {
            char line[2048];
            while (fgets(line, sizeof(line), f) && n < max) {
                char src[512], mp[512], type[64], opts[256];
                if (sscanf(line, "%511s %511s %63s %255s", src, mp, type, opts) != 4)
                    continue;
                unescape_mount(mp);
                unescape_mount(src);
                if (has_opt(opts, "ro") || pseudo_fs(type))
                    continue;
                char full[TS_PATHBUF];
                if (root[0])
                    snprintf(full, sizeof(full), "%s%s", root, mp);
                else
                    snprintf(full, sizeof(full), "%s", mp);
                struct statvfs vfs;
                if (statvfs(full, &vfs) != 0 || vfs.f_blocks == 0 || (vfs.f_flag & ST_RDONLY))
                    continue;
                unsigned long long fr = vfs.f_frsize ? vfs.f_frsize : vfs.f_bsize;
                double total_kb = (double)vfs.f_blocks * (double)fr / 1024.0;
                double free_kb = (double)vfs.f_bfree * (double)fr / 1024.0;
                double avail_kb = (double)vfs.f_bavail * (double)fr / 1024.0;
                double used_kb = total_kb - free_kb;
                if (total_kb <= 0 || used_kb < 0 || avail_kb < 0 || used_kb + avail_kb <= 0)
                    continue;
                disk_entry_t *d = &arr[n++];
                memset(d, 0, sizeof(*d));
                snprintf(d->mount, sizeof(d->mount), "%s", mp);
                snprintf(d->source, sizeof(d->source), "%s", src);
                snprintf(d->fstype, sizeof(d->fstype), "%s", type);
                d->total_kb = total_kb; d->used_kb = used_kb; d->avail_kb = avail_kb;
                d->used_pct = 100.0 * used_kb / (used_kb + avail_kb);
            }
            fclose(f);
        }
    }
#endif
    return n;
}

void ts_list_disks(const char *root)
{
    disk_entry_t arr[TS_MAX_DISKS];
    int n = scan_disks(root ? root : "", arr, TS_MAX_DISKS);
    printf("Storage filesystems (copy a mount point to the disk option; read-only and pseudo filesystems are skipped):\n");
    printf("%-22s %-8s %10s %10s %10s %7s  %s\n", "MOUNT", "TYPE", "TOTAL", "USED", "AVAILABLE", "USED%", "SOURCE");
    for (int i = 0; i < n; i++) {
        disk_entry_t *d = &arr[i];
        const char *star = (i == auto_disk_index(arr, n)) ? "* " : "  ";
        printf("%s%-20s %-8s %9.1f %9.1f %9.1f %6.1f%%  %s\n", star, d->mount, d->fstype,
               d->total_kb / 1024.0, d->used_kb / 1024.0, d->avail_kb / 1024.0, d->used_pct, d->source);
    }
    if (n == 0)
        printf("  (none found; showing -- until a mounted read-write filesystem is available)\n");
    int bi = auto_disk_index(arr, n);
    if (bi >= 0)
        printf("auto -> %s (%.1f%% used)\n", arr[bi].mount, arr[bi].used_pct);
    printf("Units: MiB (1024 KiB). USED%% is df-style: used / (used + available).\n");
}

static void sample_disk(ts_monitor *m, ts_snapshot *out);

static void sample_disk(ts_monitor *m, ts_snapshot *out)
{
    if (!m->have_disk)
        return;
    disk_entry_t arr[TS_MAX_DISKS];
    int n = scan_disks(m->root, arr, TS_MAX_DISKS);
    for (int i = 0; i < n; i++) {
        if (strcmp(arr[i].mount, m->disk_mount) != 0)
            continue;
        ts_disk_metrics *d = &out->disk;
        d->valid = 1;
        snprintf(d->mount, sizeof(d->mount), "%s", arr[i].mount);
        snprintf(d->source, sizeof(d->source), "%s", arr[i].source);
        snprintf(d->fstype, sizeof(d->fstype), "%s", arr[i].fstype);
        d->total_kb = arr[i].total_kb; d->available_kb = arr[i].avail_kb;
        d->used_kb = arr[i].used_kb; d->used_pct = arr[i].used_pct;
        return;
    }
}

/* ------------------------------------------------------------------ */
/* create / sample                                                     */
/* ------------------------------------------------------------------ */

ts_monitor *ts_monitor_create(const ts_config *cfg, const char *root)
{
    ts_monitor *m = calloc(1, sizeof(*m));
    if (!m)
        return NULL;
    m->cfg = *cfg;
    snprintf(m->root, sizeof(m->root), "%s", root ? root : "");
    size_t rl = strlen(m->root);
    while (rl > 1 && m->root[rl - 1] == '/')
        m->root[--rl] = '\0';
    if (!strcmp(m->root, "/"))
        m->root[0] = '\0';
    m->clk_tck = get_clk_tck();

    /* ---- static LAN selection: a bridge gets its members summed at sample ---- */
    iface_entry_t ifaces[64];
    int nif = scan_ifaces(m->root, ifaces, 64);
    char lan_choice[32] = "";
    if (cfg->iface[0] && strcmp(cfg->iface, "auto")) {
        if (iface_named(ifaces, nif, cfg->iface))
            snprintf(lan_choice, sizeof(lan_choice), "%s", cfg->iface);
        else
            fprintf(stderr, "turing-screen: interface '%s' not found, falling back to auto\n", cfg->iface);
    }
    if (!lan_choice[0]) {
        int bi = auto_iface_index(ifaces, nif);
        if (bi >= 0)
            snprintf(lan_choice, sizeof(lan_choice), "%s", ifaces[bi].name);
        else
            fprintf(stderr, "turing-screen: no usable network interface found\n");
    }
    net_tracker_init(&m->net_lan, m->root, lan_choice);

    /* ---- independent WAN: explicit wan_iface, else lowest-metric IPv4 default route ---- */
    if (cfg->show_wan) {
        char wan_choice[32] = "", route[32] = "";
        if (cfg->wan_iface[0] && strcmp(cfg->wan_iface, "auto")) {
            if (iface_named(ifaces, nif, cfg->wan_iface))
                snprintf(wan_choice, sizeof(wan_choice), "%s", cfg->wan_iface);
            else
                fprintf(stderr, "turing-screen: WAN interface '%s' not found, falling back to default route\n", cfg->wan_iface);
        }
        if (!wan_choice[0] && default_route_iface(m->root, route, sizeof(route)) == 0 &&
            iface_named(ifaces, nif, route))
            snprintf(wan_choice, sizeof(wan_choice), "%s", route);
        if (!wan_choice[0] && iface_named(ifaces, nif, "wan"))
            snprintf(wan_choice, sizeof(wan_choice), "wan");
        if (wan_choice[0]) {
            net_tracker_init(&m->net_wan, m->root, wan_choice);
            fprintf(stderr, "turing-screen: WAN counter source %s\n", wan_choice);
        } else {
            fprintf(stderr, "turing-screen: no default-route or named WAN interface found; WAN card hidden\n");
        }
    }

    /* ---- temperature source selection: ordered multi-select ---- */
    int nt = 0;
    temp_entry_t *temps = scan_temps(m->root, &nt);
    int chosen[TS_MAX_SELECTED_TEMPS], nc = 0;
    char spec[sizeof(cfg->temp_source)];
    snprintf(spec, sizeof(spec), "%s", cfg->temp_source);
    if (spec[0] && strcmp(spec, "auto")) {
        char *save = NULL;
        for (char *tok = strtok_r(spec, ", \t", &save); tok;
             tok = strtok_r(NULL, ", \t", &save)) {
            tok = ts_trim(tok);
            if (!tok[0])
                continue;
            int idx = -1;
            if (!strcmp(tok, "auto")) {
                idx = auto_temp_index(temps, nt);
            } else {
                for (int i = 0; i < nt; i++)
                    if (!strcmp(temps[i].id, tok)) {
                        idx = i;
                        break;
                    }
            }
            if (idx < 0) {
                fprintf(stderr, "turing-screen: temperature source '%s' not found, skipped\n", tok);
                continue;
            }
            int dup = 0;
            for (int i = 0; i < nc; i++)
                if (chosen[i] == idx)
                    dup = 1;
            if (dup)
                continue;
            if (nc >= TS_MAX_SELECTED_TEMPS) {
                fprintf(stderr, "turing-screen: more than %d temperature sources; '%s' ignored\n",
                        TS_MAX_SELECTED_TEMPS, tok);
                break;
            }
            chosen[nc++] = idx;
        }
    }
    if (nc == 0 && nt > 0) {
        if (strcmp(cfg->temp_source, "auto") && cfg->temp_source[0])
            fprintf(stderr, "turing-screen: no valid temperature source, falling back to auto\n");
        chosen[nc++] = auto_temp_index(temps, nt);
    }
    m->temp_n = nc;
    for (int k = 0; k < nc; k++)
        m->temps[k] = temps[chosen[k]];
    if (nc == 0) {
        fprintf(stderr, "turing-screen: no temperature sensor found\n");
    }
    free(temps);

    /* ---- storage filesystem selection ---- */
    m->have_disk = 0;
    if (cfg->show_disk) {
        disk_entry_t disks[TS_MAX_DISKS];
        int nd = scan_disks(m->root, disks, TS_MAX_DISKS);
        int pick = -1;
        if (strcmp(cfg->disk, "auto") != 0 && cfg->disk[0]) {
            for (int i = 0; i < nd; i++)
                if (!strcmp(disks[i].mount, cfg->disk)) {
                    pick = i;
                    break;
                }
            if (pick < 0)
                fprintf(stderr, "turing-screen: filesystem '%s' not found or not read-write, falling back to auto\n", cfg->disk);
        }
        if (pick < 0)
            pick = auto_disk_index(disks, nd);
        if (pick >= 0) {
            m->have_disk = 1;
            snprintf(m->disk_mount, sizeof(m->disk_mount), "%s", disks[pick].mount);
        } else {
            fprintf(stderr, "turing-screen: no usable read-write storage filesystem found; disk card will show --\n");
        }
    }
    return m;
}

void ts_monitor_destroy(ts_monitor *m)
{
    if (!m)
        return;
    free(m);
}

void ts_monitor_sample(ts_monitor *m, ts_snapshot *out)
{
    memset(out, 0, sizeof(*out));
    double t = ts_now();
    double dt = m->have_last ? t - m->last_time : 0.0;
    if (dt < 0)
        dt = 0;

    char buf[256];
    if (ts_read_file(m->root, "proc/sys/kernel/hostname", buf, sizeof(buf)) == 0) {
        char *s = ts_trim(buf);
        if (s[0])
            snprintf(out->hostname, sizeof(out->hostname), "%s", s);
    }
    if (!out->hostname[0])
        snprintf(out->hostname, sizeof(out->hostname), "%s", "router");
    if (ts_read_file(m->root, "proc/uptime", buf, sizeof(buf)) == 0)
        out->uptime_sec = (long long)strtod(buf, NULL);
    else
        out->uptime_sec = -1;

    sample_cpu(m, out);
    sample_net(m, out, dt);
    /* LAN first: an explicit WAN may name the same interface; both get valid baselines. */
    sample_temp(m, out);
    sample_mem(m, out);
    sample_disk(m, out);

    m->last_time = t;
    m->have_last = 1;
}
