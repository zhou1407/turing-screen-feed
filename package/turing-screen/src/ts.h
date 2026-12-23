#ifndef TURING_SCREEN_TS_H
#define TURING_SCREEN_TS_H

#include <stddef.h>
#include <stdint.h>

#define TS_VERSION "4.1.1"
#define TS_SCREEN_W 480
#define TS_SCREEN_H 320
#define TS_MAX_CORES 64
#define TS_MAX_TEMPS 192
#define TS_MAX_SELECTED_TEMPS 6
#define TS_MAX_DISKS 64
#define TS_MAX_NET_MEMBERS 16

typedef struct {
    char port[128];        /* "auto" or /dev/ttyACM0 */
    char iface[32];        /* "auto" or network interface name */
    char wan_iface[32];    /* "auto" (default route) or a listed network interface */
    char temp_source[512]; /* "auto" or one/comma-separated ids from --list-temps (max 6) */
    char disk[128];        /* "auto" or a mount point from --list-disks */
    int brightness;        /* 0..100 percent: 0 = dimmest, 100 = brightest */
    double interval;       /* target screen refresh period; sampling runs at a half-period offset */
    int show_memory;
    int show_disk;
    int show_wan;          /* show the independent WAN throughput card */
    int invert;            /* 1 = orientation arg 3 (flipped), 0 = normal landscape arg 2 */
    int mirror;            /* 1 = opcode 122 body byte 0 = 1, 0 = normal (vendor mirrorMode) */
    int delta;             /* 1 = send only changed rectangles on later daemon frames */
    int rotation;          /* physical mount angle clockwise: 0, 90, 180 or 270 degrees */
} ts_config;

typedef struct {
    int ncpu;
    int shown;
    double usage[TS_MAX_CORES];
    double freq_mhz[TS_MAX_CORES];  /* <= 0 when unknown */
    double avg_usage;
} ts_cpu_metrics;

typedef struct {
    char iface[32];        /* configured interface (br-lan for the aggregate card) */
    int present;
    double rx_bps;
    double tx_bps;
    int link_mbps;                  /* -1 unknown */
    int up;                         /* 1 up, 0 not up, -1 unknown */
    int aggregated;                 /* 1 when counters are summed over bridge members */
    int member_count;               /* active source count: bridge members, or 1 */
    char members[192];              /* comma-separated actual counter source names */
} ts_net_metrics;

typedef struct {
    int valid;
    char id[96];
    char label[160];
    char short_label[48];
    double temp_c;
} ts_temp_metrics;

typedef struct {
    double total_kb;
    double available_kb;
    double used_kb;
    double used_pct;
} ts_mem_metrics;

typedef struct {
    int valid;
    char mount[128];                /* filesystem/mountpoint id, e.g. /overlay */
    char source[128];               /* device, loop, overlayfs:... or synthetic id */
    char fstype[32];
    double total_kb;
    double available_kb;
    double used_kb;
    double used_pct;                /* df-style: used / (used + available) */
} ts_disk_metrics;

typedef struct {
    char hostname[64];
    long long uptime_sec;
    ts_cpu_metrics cpu;
    ts_net_metrics net;            /* LAN/bridge aggregate or the selected single iface */
    ts_net_metrics wan;            /* independent WAN/default-route interface */
    ts_temp_metrics temp;                          /* first selected sensor (legacy JSON) */
    int ntemps;
    ts_temp_metrics temps[TS_MAX_SELECTED_TEMPS];
    ts_mem_metrics mem;
    ts_disk_metrics disk;
} ts_snapshot;

/* util.c */
double ts_now(void);
void ts_sleep_ms(int ms);
char *ts_trim(char *s);
int ts_join_path(const char *root, const char *rel, char *out, size_t outsz);
int ts_read_file(const char *root, const char *rel, char *buf, size_t bufsz);
long long ts_read_ll(const char *root, const char *rel, long long dflt);
int ts_path_exists(const char *path);

/* config.c */
void ts_config_defaults(ts_config *c);
int ts_config_load(ts_config *c, const char *path);

/* metrics.c */
typedef struct ts_monitor ts_monitor;
ts_monitor *ts_monitor_create(const ts_config *cfg, const char *root);
void ts_monitor_destroy(ts_monitor *m);
void ts_monitor_sample(ts_monitor *m, ts_snapshot *out);
void ts_list_ifaces(const char *root);
void ts_list_temps(const char *root);
void ts_list_disks(const char *root);

/* render.c */
int ts_render_init(void);
void ts_render(uint16_t *fb, const ts_snapshot *s, const ts_config *cfg, long long now_epoch);
int ts_view_dimensions(int rotation, int *w, int *h);
void ts_render_view(uint16_t *fb, const ts_snapshot *s, const ts_config *cfg, long long now_epoch, int *w, int *h);
int ts_rotate_to_panel(uint16_t *dst, const uint16_t *view, int vw, int vh, int rotation);

/* screen.c: Turing 3.5" USB CDC-ACM panel protocol */
typedef struct ts_screen ts_screen;
ts_screen *ts_screen_open(const char *port, char *err, size_t errsz);
void ts_screen_close(ts_screen *s);
int ts_screen_init(ts_screen *s, int invert, int mirror, int brightness_percent);
int ts_screen_send_frame(ts_screen *s, const uint16_t *fb, int w, int h);
const char *ts_screen_port(const ts_screen *s);
/* Locate a currently attached Turing panel by USB VID:PID 1a86:5722.
 * Returns 0 and writes the device node on success, -1 when absent. */
int ts_screen_find_target(char *port, size_t portsz);

/* Incremental refresh: opcode 197 with a packed rectangle payload. */
#define TS_DELTA_MAX_RECTS 2048
typedef struct { int x, y, w, h; } ts_dirty_rect;
int ts_diff_rects(const uint16_t *oldfb, const uint16_t *newfb, int w, int h,
                  ts_dirty_rect *out, int max_rects);
int ts_screen_send_diff(ts_screen *s, const uint16_t *oldfb, const uint16_t *newfb,
                        int w, int h, int *rects_out, size_t *pixels_out);

/* png.c: dependency-free preview writer */
int ts_write_png(const char *path, const uint16_t *fb, int w, int h);

#endif
