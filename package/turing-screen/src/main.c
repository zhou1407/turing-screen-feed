/* main.c - turing-screen v2: Turing 3.5" USB monitor with disk cards, charts,
 * measured refresh pacing and USB hotplug-aware daemon startup. */
#include "ts.h"

#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

static volatile sig_atomic_t g_stop;
static int g_trace;
static double g_origin;

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void usage(void)
{
    fputs(
        "turing-screen " TS_VERSION " - Turing 3.5\" USB display system monitor\n"
        "\n"
        "Usage: turing-screen [options]\n"
        "  -c, --config FILE       UCI config file (default /etc/config/turing-screen)\n"
        "      --port DEVICE       serial device: auto | /dev/ttyACM0 | COM3\n"
        "      --root DIR          read metrics below DIR instead of / (tests)\n"
        "      --list-ifaces       list network interfaces selectable for iface\n"
        "      --list-temps        list temperature sources selectable for temp_source\n"
        "      --list-disks        list read-write filesystems selectable for disk\n"
        "      --find-panel        print the attached 1a86:5722 tty; exit 0 if found\n"
        "      --wait-panel MS     wait up to MS milliseconds for the panel\n"
        "      --once              render/refresh one frame, then exit\n"
        "      --preview FILE.png  save the upright logical view PNG (480x320 or 320x480)\n"
        "      --preview-raw FILE.png  save the 480x320 RGB565 frame after software rotation\n"
        "      --send              with --preview: send to the panel as well\n"
        "      --json              print the sampled metrics as JSON\n"
        "      --iface NAME        override iface (auto or a listed name; bridges sum members)\n"
        "      --wan-iface NAME    independent WAN source: auto (IPv4 default route) or an iface\n"
        "      --temp-source IDS   override temp_source: auto or up to 6 comma-separated ids\n"
        "      --disk MOUNT        filesystem to show: auto or a mount from --list-disks\n"
        "      --brightness N      backlight percent 0..100 (0 dimmest, 100 brightest; override)\n"
        "      --interval SEC      refresh and sampling period in seconds (> 0, no upper cap)\n"
        "      --show-memory 0|1   toggle the memory usage card\n"
        "      --show-disk 0|1     toggle the disk usage card\n"
        "      --show-wan 0|1      toggle the independent WAN throughput card (default 1)\n"
        "      --invert 0|1        invert panel scans (fixes upside-down output)\n"
        "      --mirror 0|1        mirror panel horizontally\n"
        "      --delta 0|1         send only changed rectangles after first frame (default 1)\n"
        "      --rotation DEG      clockwise physical mount angle: 0, 90, 180 or 270\n"
        "      --stats-file FILE   measured refresh statistics JSON (default /tmp/turing-screen-refresh.json)\n"
        "      All detected CPU cores are drawn using density-specific layouts; no CPU paging.\n"
        "  -h, --help              show this help\n"
        "  -V, --version           show version\n"
        "\n"
        "A daemon with port=auto exits quietly when no 1a86:5722 display is present;\n"
        "the init script starts it only after the strict USB VID:PID probe succeeds.\n"
        "Sampling ticks run at instance + (k + 0.5) * interval; display ticks run at\n"
        "instance + k * interval. The two schedules are offset by half a period.\n"
        "A slow first full frame can still overlap sampler ticks; later steady frames\n"
        "are paced against the measured render+send budget written to --stats-file.\n"
        "With --preview and without --send the panel is not touched (dry run).\n",
        stdout);
}

static int parse_int_arg(const char *name, const char *v, int *out)
{
    char *end = NULL;
    long n = strtol(v, &end, 10);
    if (end == v || *end) {
        fprintf(stderr, "turing-screen: invalid number for %s: '%s'\n", name, v);
        return -1;
    }
    *out = (int)n;
    return 0;
}

static void json_str(const char *s)
{
    putchar('"');
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\')
            printf("\\%c", c);
        else if (c == '\n')
            fputs("\\n", stdout);
        else if (c == '\t')
            fputs("\\t", stdout);
        else if (c < 0x20)
            printf("\\u%04x", c);
        else
            putchar(c);
    }
    putchar('"');
}

static void print_net_metrics(const char *name, const ts_net_metrics *n)
{
    printf("\"%s\":{\"iface\":", name);
    json_str(n->iface);
    printf(",\"present\":%d,\"rx_bps\":%.1f,\"tx_bps\":%.1f,\"link_mbps\":%d,\"up\":%d,\"aggregated\":%d,\"member_count\":%d,\"members\":",
           n->present, n->rx_bps, n->tx_bps, n->link_mbps, n->up, n->aggregated, n->member_count);
    json_str(n->members);
    putchar('}');
}

static void print_json(const ts_snapshot *s, const ts_config *cfg, int vw, int vh)
{
    printf("{\"hostname\":");
    json_str(s->hostname);
    printf(",\"uptime_sec\":%lld,\"rotation\":%d,\"view_width\":%d,\"view_height\":%d,\"cpu\":{\"ncpu\":%d,\"shown\":%d,\"avg_usage\":%.2f,\"cores\":[",
           s->uptime_sec, cfg->rotation, vw, vh, s->cpu.ncpu, s->cpu.shown, s->cpu.avg_usage);
    for (int i = 0; i < s->cpu.shown; i++)
        printf("%s{\"usage\":%.2f,\"freq_mhz\":%.1f}", i ? "," : "", s->cpu.usage[i], s->cpu.freq_mhz[i]);
    printf("]},");
    print_net_metrics("net", &s->net);
    putchar(',');
    print_net_metrics("wan", &s->wan);
    printf(",\"temp\":{\"valid\":%d,\"id\":", s->temp.valid);
    json_str(s->temp.id);
    printf(",\"short_label\":");
    json_str(s->temp.short_label);
    printf(",\"label\":");
    json_str(s->temp.label);
    printf(",\"temp_c\":%.3f},\"temps\":[", s->temp.temp_c);
    for (int i = 0; i < s->ntemps; i++) {
        const ts_temp_metrics *t = &s->temps[i];
        printf("%s{\"valid\":%d,\"id\":", i ? "," : "", t->valid);
        json_str(t->id);
        printf(",\"short_label\":");
        json_str(t->short_label);
        printf(",\"label\":");
        json_str(t->label);
        printf(",\"temp_c\":%.3f}", t->temp_c);
    }
    const ts_disk_metrics *d = &s->disk;
    printf("],\"mem\":{\"total_kb\":%.0f,\"available_kb\":%.0f,\"used_kb\":%.0f,\"used_pct\":%.2f},\"disk\":{\"valid\":%d,\"mount\":",
           s->mem.total_kb, s->mem.available_kb, s->mem.used_kb, s->mem.used_pct, d->valid);
    json_str(d->mount);
    printf(",\"source\":");
    json_str(d->source);
    printf(",\"fstype\":");
    json_str(d->fstype);
    printf(",\"total_kb\":%.0f,\"available_kb\":%.0f,\"used_kb\":%.0f,\"used_pct\":%.2f}}\n",
           d->total_kb, d->available_kb, d->used_kb, d->used_pct);
    fflush(stdout);
}

static ts_screen *open_and_init_panel(const ts_config *cfg)
{
    char err[256] = "";
    ts_screen *s = ts_screen_open(cfg->port, err, sizeof(err));
    if (!s) {
        fprintf(stderr, "turing-screen: %s\n", err[0] ? err : "cannot open panel");
        return NULL;
    }
    if (ts_screen_init(s, cfg->invert, cfg->mirror, cfg->brightness) != 0) {
        fprintf(stderr, "turing-screen: panel init failed on %s\n", ts_screen_port(s));
        ts_screen_close(s);
        return NULL;
    }
    fprintf(stderr, "turing-screen: panel ready on %s (480x320, invert=%d, mirror=%d, brightness=%d%%)\n",
            ts_screen_port(s), cfg->invert, cfg->mirror, cfg->brightness);
    return s;
}

/* Sleep up to max seconds, waking early on SIGINT/SIGTERM. */
static void sleep_interruptible(double sec)
{
    double end = ts_now() + sec;
    while (!g_stop) {
        double rem = end - ts_now();
        if (rem <= 0)
            break;
        int ms = (int)(rem * 1000.0);
        if (ms > 100)
            ms = 100;
        if (ms < 1)
            ms = 1;
        ts_sleep_ms(ms);
    }
}

/* ------------------------------------------------------------------ */
/* measured refresh statistics shared with the LuCI control helper.     */
/* Only steady-state successful frames enter the refresh window.       */
/* ------------------------------------------------------------------ */

#define TS_REFRESH_WINDOW 32
typedef struct {
    double ring[TS_REFRESH_WINDOW];
    int pos, count;
    unsigned long frames, full_frames;
    double full_sum_ms, last_ms;
} refresh_tracker;

static unsigned long ts_pid(void)
{
#ifdef _WIN32
    return (unsigned long)GetCurrentProcessId();
#else
    return (unsigned long)getpid();
#endif
}

static int stats_write(const char *path, const refresh_tracker *r, double interval)
{
    double sum = 0, mn = 0, mx = 0;
    for (int i = 0; i < r->count; i++) {
        double v = r->ring[i];
        sum += v;
        if (i == 0 || v < mn) mn = v;
        if (i == 0 || v > mx) mx = v;
    }
    double avg = r->count ? sum / r->count : 0;
    double full_avg = r->full_frames ? r->full_sum_ms / (double)r->full_frames : 0;
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return -1;
    fprintf(f, "{\"pid\":%lu,\"interval_ms\":%.3f,\"offset_ms\":%.3f,\"frames\":%lu,\"steady_samples\":%d,\"avg_refresh_ms\":%.3f,\"min_refresh_ms\":%.3f,\"max_refresh_ms\":%.3f,\"last_refresh_ms\":%.3f,\"full_frames\":%lu,\"avg_full_refresh_ms\":%.3f,\"measured\":%d}\n",
            ts_pid(), interval * 1000.0, interval * 500.0, r->frames, r->count, avg, mn, mx,
            r->last_ms, r->full_frames, full_avg, r->count > 0);
    if (fflush(f) != 0) { fclose(f); return -1; }
    if (fclose(f) != 0)
        return -1;
#ifdef _WIN32
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return -1;
#else
    if (rename(tmp, path) != 0)
        return -1;
#endif
    return 0;
}

static void stats_record(refresh_tracker *r, double total_ms, int full, int delta, int *warned)
{
    r->frames++;
    r->last_ms = total_ms;
    if (full) {
        r->full_frames++;
        r->full_sum_ms += total_ms;
    }
    if (full && delta)
        return; /* first frame and post-reconnect full frames are warm-up */
    r->ring[r->pos] = total_ms;
    r->pos = (r->pos + 1) % TS_REFRESH_WINDOW;
    if (r->count < TS_REFRESH_WINDOW)
        r->count++;
    (void)warned;
}

static double stats_avg(const refresh_tracker *r)
{
    double sum = 0;
    for (int i = 0; i < r->count; i++)
        sum += r->ring[i];
    return r->count ? sum / r->count : 0.0;
}

/* ------------------------------------------------------------------ */
/* sampler thread: samples at origin + (k + 0.5) * T                   */
/* ------------------------------------------------------------------ */

typedef struct {
    ts_monitor *mon;
    double interval;
} sampler_ctx;

static ts_snapshot g_shared;
static int g_shared_ready;
#ifdef _WIN32
static CRITICAL_SECTION g_snap_lock;
#define SNAP_LOCK() EnterCriticalSection(&g_snap_lock)
#define SNAP_UNLOCK() LeaveCriticalSection(&g_snap_lock)
#else
static pthread_mutex_t g_snap_lock = PTHREAD_MUTEX_INITIALIZER;
#define SNAP_LOCK() pthread_mutex_lock(&g_snap_lock)
#define SNAP_UNLOCK() pthread_mutex_unlock(&g_snap_lock)
#endif

static void sampler_run(sampler_ctx *ctx)
{
    double next = g_origin + ctx->interval * 0.5;
    unsigned long seq = 0;
    while (!g_stop) {
        double now = ts_now();
        if (next > now) {
            sleep_interruptible(next - now);
            continue;
        }
        double started = ts_now();
        ts_snapshot local;
        ts_monitor_sample(ctx->mon, &local);
        SNAP_LOCK();
        g_shared = local;
        g_shared_ready = 1;
        SNAP_UNLOCK();
        if (g_trace)
            fprintf(stderr, "turing-screen: sample %lu at=%.3fs\n", ++seq, started - g_origin);
        next += ctx->interval;
        now = ts_now();
        if (next <= now) {
            double behind = (now - next) / ctx->interval + 1.0;
            next += (double)(long long)behind * ctx->interval;
        }
    }
}

#ifdef _WIN32
static DWORD WINAPI sampler_thread_proc(LPVOID arg)
{
    sampler_run((sampler_ctx *)arg);
    return 0;
}
#else
static void *sampler_thread_proc(void *arg)
{
    sampler_run((sampler_ctx *)arg);
    return NULL;
}
#endif

int main(int argc, char **argv)
{
    ts_config cfg;
    ts_config_defaults(&cfg);
    const char *root = "";
    const char *config_path = "/etc/config/turing-screen";
    const char *preview_path = NULL;
    const char *preview_raw_path = NULL;
    const char *stats_file = getenv("TS_STATS_FILE");
    if (!stats_file || !stats_file[0])
        stats_file = "/tmp/turing-screen-refresh.json";
    int config_explicit = 0, once = 0, json = 0, send = 0;
    int list_ifaces = 0, list_temps = 0, list_disks = 0, find_panel = 0;
    int wait_panel_ms = -1;

    setvbuf(stdout, NULL, _IOLBF, 0);

    /* first pass: locate --config so command-line overrides apply after it */
    for (int i = 1; i < argc; i++) {
        if ((!strcmp(argv[i], "--config") || !strcmp(argv[i], "-c")) && i + 1 < argc) {
            config_path = argv[++i];
            config_explicit = 1;
        } else if (!strncmp(argv[i], "--config=", 9)) {
            config_path = argv[i] + 9;
            config_explicit = 1;
        }
    }
    if (ts_config_load(&cfg, config_path) != 0) {
        if (config_explicit) {
            fprintf(stderr, "turing-screen: cannot read config %s: %s\n", config_path, strerror(errno));
            return 2;
        }
    } else {
        fprintf(stderr, "turing-screen: loaded config %s\n", config_path);
    }

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = NULL;
        char name[64];
        const char *eq = strchr(a, '=');
        if (!strncmp(a, "--", 2) && eq && (size_t)(eq - a) < sizeof(name)) {
            memcpy(name, a, (size_t)(eq - a));
            name[eq - a] = 0;
            v = eq + 1;
        } else {
            snprintf(name, sizeof(name), "%s", a);
        }
        if (!strcmp(name, "--config") || !strcmp(name, "-c")) {
            if (!v)
                i++;
            continue;
        }
        if (!strcmp(name, "-h") || !strcmp(name, "--help")) { usage(); return 0; }
        if (!strcmp(name, "-V") || !strcmp(name, "--version")) { printf("turing-screen %s\n", TS_VERSION); return 0; }
        if (!strcmp(name, "--list-ifaces")) { list_ifaces = 1; continue; }
        if (!strcmp(name, "--list-temps")) { list_temps = 1; continue; }
        if (!strcmp(name, "--list-disks")) { list_disks = 1; continue; }
        if (!strcmp(name, "--find-panel")) { find_panel = 1; continue; }
        if (!strcmp(name, "--once")) { once = 1; continue; }
        if (!strcmp(name, "--json")) { json = 1; continue; }
        if (!strcmp(name, "--send")) { send = 1; continue; }
        if (strcmp(name, "-c") && strcmp(name, "--config") && name[0] == '-' && name[1] && !v) {
            if (i + 1 >= argc) {
                fprintf(stderr, "turing-screen: missing value for %s\n", name);
                return 2;
            }
            v = argv[++i];
        }
        int n = 0;
        if (!strcmp(name, "--port")) {
            snprintf(cfg.port, sizeof(cfg.port), "%s", v);
        } else if (!strcmp(name, "--root")) {
            root = v;
        } else if (!strcmp(name, "--preview")) {
            preview_path = v;
        } else if (!strcmp(name, "--preview-raw")) {
            preview_raw_path = v;
        } else if (!strcmp(name, "--stats-file")) {
            stats_file = v;
        } else if (!strcmp(name, "--iface")) {
            if (!strcmp(v, "auto")) strcpy(cfg.iface, "auto");
            else snprintf(cfg.iface, sizeof(cfg.iface), "%s", v);
        } else if (!strcmp(name, "--wan-iface")) {
            if (!strcmp(v, "auto")) strcpy(cfg.wan_iface, "auto");
            else snprintf(cfg.wan_iface, sizeof(cfg.wan_iface), "%s", v);
        } else if (!strcmp(name, "--temp-source")) {
            if (!strcmp(v, "auto")) strcpy(cfg.temp_source, "auto");
            else snprintf(cfg.temp_source, sizeof(cfg.temp_source), "%s", v);
        } else if (!strcmp(name, "--disk")) {
            if (!strcmp(v, "auto")) strcpy(cfg.disk, "auto");
            else snprintf(cfg.disk, sizeof(cfg.disk), "%s", v);
        } else if (!strcmp(name, "--brightness")) {
            if (parse_int_arg(name, v, &n) != 0) return 2;
            if (n < 0) n = 0;
            if (n > 100) n = 100;
            cfg.brightness = n;
        } else if (!strcmp(name, "--interval")) {
            char *end = NULL;
            double d = strtod(v, &end);
            while (end && *end && (*end == ' ' || *end == '\t')) end++;
            if (end == v || (end && *end) || !isfinite(d) || !(d > 0)) {
                fprintf(stderr, "turing-screen: invalid interval '%s' (must be finite and > 0)\n", v);
                return 2;
            }
            cfg.interval = d;
        } else if (!strcmp(name, "--show-memory") || !strcmp(name, "--show-disk") ||
                   !strcmp(name, "--show-wan") ||
                   !strcmp(name, "--invert") || !strcmp(name, "--mirror")) {
            if (parse_int_arg(name, v, &n) != 0) return 2;
            n = n ? 1 : 0;
            if (!strcmp(name, "--show-memory")) cfg.show_memory = n;
            else if (!strcmp(name, "--show-disk")) cfg.show_disk = n;
            else if (!strcmp(name, "--show-wan")) cfg.show_wan = n;
            else if (!strcmp(name, "--invert")) cfg.invert = n;
            else cfg.mirror = n;
        } else if (!strcmp(name, "--delta")) {
            if (parse_int_arg(name, v, &n) != 0) return 2;
            cfg.delta = n ? 1 : 0;
        } else if (!strcmp(name, "--rotation")) {
            if (parse_int_arg(name, v, &n) != 0) return 2;
            if (n != 0 && n != 90 && n != 180 && n != 270) {
                fprintf(stderr, "turing-screen: invalid rotation '%s' (use 0, 90, 180 or 270)\n", v);
                return 2;
            }
            cfg.rotation = n;
        } else if (!strcmp(name, "--wait-panel")) {
            if (parse_int_arg(name, v, &wait_panel_ms) != 0 || wait_panel_ms < 0) return 2;
        } else {
            fprintf(stderr, "turing-screen: unknown or incomplete argument '%s' (try --help)\n", a);
            return 2;
        }
    }

    if (list_ifaces || list_temps || list_disks) {
        if (list_ifaces) ts_list_ifaces(root);
        if (list_temps) ts_list_temps(root);
        if (list_disks) ts_list_disks(root);
        return 0;
    }
    if (find_panel || wait_panel_ms >= 0) {
        char dev[160];
        double end = ts_now() + (wait_panel_ms >= 0 ? wait_panel_ms / 1000.0 : 0.0);
        for (;;) {
            if (ts_screen_find_target(dev, sizeof(dev)) == 0) {
                printf("%s\n", dev);
                return 0;
            }
            if (wait_panel_ms < 0 || ts_now() >= end)
                return 1;
            ts_sleep_ms(50);
        }
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    g_trace = getenv("TS_TRACE_FRAMES") && strcmp(getenv("TS_TRACE_FRAMES"), "0") != 0;

    /* A production daemon (port=auto) is demand-driven: no daemon, sampling
     * thread or open tty while the Turing display is absent. */
    int dry_run = ((preview_path || preview_raw_path) && !send);
    if (!once && !dry_run && !strcmp(cfg.port, "auto")) {
        char dev[160];
        if (ts_screen_find_target(dev, sizeof(dev)) != 0) {
            fprintf(stderr, "turing-screen: no Turing display (USB 1a86:5722) attached; waiting for hotplug\n");
            return 0;
        }
    }

    ts_monitor *mon = ts_monitor_create(&cfg, root);
    if (!mon) {
        fprintf(stderr, "turing-screen: cannot create monitor\n");
        return 1;
    }
    uint16_t *fb = malloc((size_t)TS_SCREEN_W * TS_SCREEN_H * sizeof(uint16_t));
    uint16_t *raw = malloc((size_t)TS_SCREEN_W * TS_SCREEN_H * sizeof(uint16_t));
    if (!fb || !raw) {
        free(fb); free(raw);
        fprintf(stderr, "turing-screen: out of memory\n");
        ts_monitor_destroy(mon);
        return 1;
    }
    if (ts_render_init() != 0) {
        fprintf(stderr, "turing-screen: font init failed\n");
        free(fb); free(raw);
        ts_monitor_destroy(mon);
        return 1;
    }

    int vw = TS_SCREEN_W, vh = TS_SCREEN_H;
    ts_view_dimensions(cfg.rotation, &vw, &vh);
    ts_snapshot snap;
    int rc = 0;
    double settle = cfg.interval < 1.0 ? cfg.interval : 1.0;
    if (settle < 0.05) settle = 0.05;
    if (once || dry_run) {
        ts_monitor_sample(mon, &snap);
        sleep_interruptible(settle);
        ts_monitor_sample(mon, &snap);
        ts_render_view(fb, &snap, &cfg, (long long)time(NULL), &vw, &vh);
        if (ts_rotate_to_panel(raw, fb, vw, vh, cfg.rotation) != 0) {
            fprintf(stderr, "turing-screen: invalid view/rotation combination\n");
            free(raw); free(fb); ts_monitor_destroy(mon); return 1;
        }
        if (json) print_json(&snap, &cfg, vw, vh);
        if (preview_path) {
            if (ts_write_png(preview_path, fb, vw, vh) != 0) {
                fprintf(stderr, "turing-screen: failed to write preview %s\n", preview_path);
                rc = 1;
            } else {
                fprintf(stderr, "turing-screen: preview written to %s (%dx%d logical, rotation=%d deg)\n", preview_path, vw, vh, cfg.rotation);
            }
        }
        if (preview_raw_path) {
            if (ts_write_png(preview_raw_path, raw, TS_SCREEN_W, TS_SCREEN_H) != 0) {
                fprintf(stderr, "turing-screen: failed to write raw preview %s\n", preview_raw_path);
                rc = 1;
            } else {
                fprintf(stderr, "turing-screen: raw panel preview written to %s (480x320, rotation=%d deg)\n", preview_raw_path, cfg.rotation);
            }
        }
        if (once && (send || (!preview_path && !preview_raw_path))) {
            ts_screen *scr = open_and_init_panel(&cfg);
            if (!scr) {
                rc = 1;
            } else {
                if (ts_screen_send_frame(scr, raw, TS_SCREEN_W, TS_SCREEN_H) != 0) {
                    fprintf(stderr, "turing-screen: sending frame failed\n");
                    rc = 1;
                } else {
                    fprintf(stderr, "turing-screen: frame sent (%dx%d, %d bytes)\n", TS_SCREEN_W, TS_SCREEN_H,
                            TS_SCREEN_W * TS_SCREEN_H * 2);
                }
                ts_screen_close(scr);
            }
        }
        free(raw);
        free(fb);
        ts_monitor_destroy(mon);
        return rc;
    }

    /* ---- demand-driven daemon: sampler and display are offset by T/2 ---- */
    fprintf(stderr, "turing-screen: starting monitor loop (iface=%s wan=%s/%s temp=%s disk=%s rotation=%d interval=%.3fs)\n",
            cfg.iface, cfg.show_wan ? "on" : "off", cfg.wan_iface, cfg.temp_source, cfg.disk, cfg.rotation, cfg.interval);
    ts_monitor_sample(mon, &snap); /* rate baseline, not displayed */
    g_origin = ts_now();
#ifdef _WIN32
    InitializeCriticalSection(&g_snap_lock);
#endif
    sampler_ctx sctx = { mon, cfg.interval };
    double next = g_origin + cfg.interval;
    ts_screen *scr = NULL;
    double retry_at = 0;
    uint16_t *prev = NULL;
    int have_prev = 0;
    if (cfg.delta) prev = malloc((size_t)TS_SCREEN_W * TS_SCREEN_H * sizeof(uint16_t));
    refresh_tracker stats;
    memset(&stats, 0, sizeof(stats));
    int stats_warned = 0;
    stats_write(stats_file, &stats, cfg.interval);

#ifdef _WIN32
    HANDLE th = CreateThread(NULL, 0, sampler_thread_proc, &sctx, 0, NULL);
#else
    pthread_t th;
    pthread_create(&th, NULL, sampler_thread_proc, &sctx);
#endif
    unsigned long frame_no = 0;
    while (!g_stop) {
        double rem = next - ts_now();
        if (rem > 0) {
            sleep_interruptible(rem);
            if (g_stop) break;
            if (ts_now() < next) continue;
        }
        double tick_at = ts_now();
        ts_snapshot shown_snap;
        SNAP_LOCK();
        shown_snap = g_shared_ready ? g_shared : snap;
        SNAP_UNLOCK();
        if (!scr && ts_now() >= retry_at) {
            if (strcmp(cfg.port, "auto") == 0) {
                char dev[160];
                if (ts_screen_find_target(dev, sizeof(dev)) != 0) {
                    fprintf(stderr, "turing-screen: panel detached; leaving the daemon (hotplug will restart it)\n");
                    g_stop = 1;
                    break;
                }
            }
            scr = open_and_init_panel(&cfg);
            if (!scr) retry_at = ts_now() + 3.0;
        }
        double r0 = ts_now();
        ts_render_view(fb, &shown_snap, &cfg, (long long)time(NULL), &vw, &vh);
        ts_rotate_to_panel(raw, fb, vw, vh, cfg.rotation);
        double render_s = ts_now() - r0;
        if (json) print_json(&shown_snap, &cfg, vw, vh);
        if (scr) {
            int nrc, nr = 0;
            size_t np = 0;
            int full = !cfg.delta || !prev || !have_prev;
            double t0 = ts_now();
            if (full) {
                nrc = ts_screen_send_frame(scr, raw, TS_SCREEN_W, TS_SCREEN_H);
                if (nrc == 0) { nr = 1; np = (size_t)TS_SCREEN_W * TS_SCREEN_H; }
            } else {
                nrc = ts_screen_send_diff(scr, prev, raw, TS_SCREEN_W, TS_SCREEN_H, &nr, &np);
            }
            double send_s = ts_now() - t0;
            if (nrc != 0) {
                fprintf(stderr, "turing-screen: frame send failed, will reconnect\n");
                ts_screen_close(scr);
                scr = NULL;
                have_prev = 0;
                retry_at = ts_now() + 2.0;
                if (strcmp(cfg.port, "auto") == 0) {
                    /* Exit only if the strict USB probe says the display is gone.
                     * A transient write error while it is still attached must retry
                     * here: no new USB hotplug event would wake an exited daemon. */
                    char dev[160];
                    if (ts_screen_find_target(dev, sizeof(dev)) != 0) {
                        fprintf(stderr, "turing-screen: panel lost; leaving the daemon (hotplug will restart it)\n");
                        g_stop = 1;
                        break;
                    }
                    fprintf(stderr, "turing-screen: frame error but panel still present; retrying\n");
                }
            } else {
                if (cfg.delta && prev) {
                    memcpy(prev, raw, (size_t)TS_SCREEN_W * TS_SCREEN_H * sizeof(uint16_t));
                    have_prev = 1;
                }
                double total_ms = (render_s + send_s) * 1000.0;
                stats_record(&stats, total_ms, full, cfg.delta, &stats_warned);
                if (stats_write(stats_file, &stats, cfg.interval) != 0 && !stats_warned) {
                    fprintf(stderr, "turing-screen: cannot write refresh stats %s\n", stats_file);
                    stats_warned = 1;
                }
                if (g_trace)
                    fprintf(stderr, "turing-screen: frame %lu %s at=%.3fs rects=%d pixels=%zu bytes=%zu render=%.3fs send=%.3fs total=%.3fs avg=%.1fms\n",
                            ++frame_no, full ? "full" : "delta", tick_at - g_origin, nr, np, np * 2 + (size_t)nr * 6,
                            render_s, send_s, total_ms / 1000.0,
                            stats_avg(&stats));
            }
        } else if (g_trace) {
            fprintf(stderr, "turing-screen: tick at=%.3fs (no panel open; render=%.3fs)\n", tick_at - g_origin, render_s);
        }
        next += cfg.interval;
        double now = ts_now();
        if (next <= now) {
            double behind = (now - next) / cfg.interval + 1.0;
            next += (double)(long long)behind * cfg.interval;
        }
    }
#ifdef _WIN32
    if (th) { WaitForSingleObject(th, INFINITE); CloseHandle(th); }
    DeleteCriticalSection(&g_snap_lock);
#else
    pthread_join(th, NULL);
#endif
    if (scr) ts_screen_close(scr);
    remove(stats_file);
    free(prev);
    free(raw);
    free(fb);
    ts_monitor_destroy(mon);
    return 0;
}
