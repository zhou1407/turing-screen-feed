#include "ts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "font_data.h"

/* ------------------------------------------------------------------ */
/* palette (RGB565)                                                    */
/* ------------------------------------------------------------------ */
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define C_BG_TOP RGB565(10, 20, 32)
#define C_BG_BOT RGB565(4, 8, 14)
#define C_PANEL RGB565(17, 27, 40)
#define C_BORDER RGB565(34, 50, 71)
#define C_LINE RGB565(26, 41, 57)
#define C_TRACK RGB565(28, 43, 60)
#define C_TEXT RGB565(232, 241, 250)
#define C_MUTED RGB565(138, 160, 184)
#define C_CYAN RGB565(34, 211, 238)
#define C_GREEN RGB565(52, 211, 153)
#define C_AMBER RGB565(251, 191, 36)
#define C_RED RGB565(248, 113, 113)
#define C_VIOLET RGB565(167, 139, 250)

#define TS_FIRST_CHAR 32
#define TS_LAST_CHAR 176 /* includes the degree sign U+00B0 */
#define TS_NUM_CHARS (TS_LAST_CHAR - TS_FIRST_CHAR + 1)

typedef struct {
    float px;
    float ascent;
    float descent;
    unsigned char *atlas;
    int aw, ah;
    stbtt_bakedchar ch[TS_NUM_CHARS];
} ts_font_t;

static ts_font_t g_ui[25];
static ts_font_t g_mono[49];
static const int g_ui_sizes[] = {12, 13, 14, 15, 16, 17, 18, 19, 20, 22, 24};
static const int g_mono_sizes[] = {12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 24, 26, 28, 30, 32, 34, 36, 38, 40, 42, 44, 46, 48};

static const ts_font_t *ui(int px) { return &g_ui[px]; }
static const ts_font_t *mono(int px) { return &g_mono[px]; }

static int bake_font(ts_font_t *f, const unsigned char *ttf, float px)
{
    stbtt_fontinfo info;
    int off = stbtt_GetFontOffsetForIndex(ttf, 0);
    if (off < 0 || !stbtt_InitFont(&info, ttf, off))
        return -1;
    f->px = px;
    f->ascent = 0;
    f->descent = 0;
    float scale = stbtt_ScaleForPixelHeight(&info, px);
    int a = 0, d = 0, g = 0;
    stbtt_GetFontVMetrics(&info, &a, &d, &g);
    f->ascent = (float)a * scale;
    f->descent = (float)d * scale;

    int aw = 256, ah = 256;
    for (;;) {
        unsigned char *b = (unsigned char *)malloc((size_t)aw * (size_t)ah);
        if (!b)
            return -1;
        int ret = stbtt_BakeFontBitmap(ttf, 0, px, b, aw, ah, TS_FIRST_CHAR, TS_NUM_CHARS, f->ch);
        if (ret > 0) {
            f->atlas = b;
            f->aw = aw;
            f->ah = ah;
            return 0;
        }
        free(b);
        if (aw >= 2048 && ah >= 2048)
            return -1;
        if (aw <= ah)
            aw *= 2;
        else
            ah *= 2;
    }
}

int ts_render_init(void)
{
    size_t i;
    for (i = 0; i < sizeof(g_ui_sizes) / sizeof(g_ui_sizes[0]); i++) {
        int s = g_ui_sizes[i];
        if (bake_font(&g_ui[s], ts_font_ui_data, (float)s) != 0) {
            fprintf(stderr, "turing-screen: cannot bake UI font at %d px\n", s);
            return -1;
        }
    }
    for (i = 0; i < sizeof(g_mono_sizes) / sizeof(g_mono_sizes[0]); i++) {
        int s = g_mono_sizes[i];
        if (bake_font(&g_mono[s], ts_font_mono_data, (float)s) != 0) {
            fprintf(stderr, "turing-screen: cannot bake mono font at %d px\n", s);
            return -1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* drawing primitives                                                  */
/* ------------------------------------------------------------------ */

static void fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t color)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w > TS_SCREEN_W ? TS_SCREEN_W : x + w;
    int y1 = y + h > TS_SCREEN_H ? TS_SCREEN_H : y + h;
    if (x1 <= x0 || y1 <= y0)
        return;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *p = fb + (size_t)yy * TS_SCREEN_W + x0;
        for (int xx = x0; xx < x1; xx++)
            *p++ = color;
    }
}

static void blend_px(uint16_t *p, uint16_t fg, unsigned alpha)
{
    if (alpha == 0)
        return;
    if (alpha >= 255) {
        *p = fg;
        return;
    }
    uint16_t bg = *p;
    unsigned br = (bg >> 11) & 31, bgc = (bg >> 5) & 63, bb = bg & 31;
    unsigned fr = (fg >> 11) & 31, fgc = (fg >> 5) & 63, fb = fg & 31;
    unsigned ia = 255 - alpha;
    unsigned r = (br * ia + fr * alpha + 127) / 255;
    unsigned g = (bgc * ia + fgc * alpha + 127) / 255;
    unsigned b = (bb * ia + fb * alpha + 127) / 255;
    *p = (uint16_t)((r << 11) | (g << 5) | b);
}

static int corner_inset(int j, int r)
{
    int c = 0;
    while (c < r) {
        long dx2 = (long)2 * (r - c) - 1;
        long dy2 = (long)2 * (r - j) - 1;
        if (dx2 * dx2 + dy2 * dy2 <= (long)4 * r * r)
            break;
        c++;
    }
    return c;
}

static void fill_round_rect(uint16_t *fb, int x, int y, int w, int h, int r, uint16_t color)
{
    if (w <= 0 || h <= 0)
        return;
    if (r > w / 2)
        r = w / 2;
    if (r > h / 2)
        r = h / 2;
    if (r < 0)
        r = 0;
    for (int j = 0; j < h; j++) {
        int in = 0;
        if (r > 0) {
            if (j < r)
                in = corner_inset(j, r);
            else if (j >= h - r)
                in = corner_inset(h - 1 - j, r);
        }
        fill_rect(fb, x + in, y + j, w - 2 * in, 1, color);
    }
}

static void draw_panel(uint16_t *fb, int x, int y, int w, int h)
{
    fill_round_rect(fb, x, y, w, h, 8, C_BORDER);
    fill_round_rect(fb, x + 1, y + 1, w - 2, h - 2, 7, C_PANEL);
}

/* up = 0: downward arrow (RX), up = 1: upward arrow (TX) */
static void draw_arrow(uint16_t *fb, int cx, int top, int up, uint16_t col, int size)
{
    if (!up) {
        fill_rect(fb, cx - 1, top, 2, size + 2, col);
        for (int i = 0; i <= size; i++) {
            int hw = size - i;
            fill_rect(fb, cx - hw, top + size + i, hw * 2 + 1, 1, col);
        }
    } else {
        for (int i = 0; i <= size; i++)
            fill_rect(fb, cx - i, top + i, i * 2 + 1, 1, col);
        fill_rect(fb, cx - 1, top + size, 2, size + 2, col);
    }
}

static int iround(float v)
{
    return (int)(v >= 0 ? v + 0.5f : v - 0.5f);
}

static float mid_base(const ts_font_t *f, float center_y)
{
    return center_y + (f->ascent + f->descent) * 0.5f;
}

/* ------------------------------------------------------------------ */
/* text                                                                */
/* ------------------------------------------------------------------ */

static float text_width(const ts_font_t *f, const char *s)
{
    float w = 0;
    const unsigned char *p = (const unsigned char *)s;
    for (; *p; p++) {
        if (*p < TS_FIRST_CHAR || *p > TS_LAST_CHAR)
            continue;
        w += f->ch[*p - TS_FIRST_CHAR].xadvance;
    }
    return w;
}

static void text_draw(uint16_t *fb, const ts_font_t *f, float x, float baseline, const char *s, uint16_t color)
{
    float fx = x;
    int py = iround(baseline);
    const unsigned char *p = (const unsigned char *)s;
    for (; *p; p++) {
        if (*p < TS_FIRST_CHAR || *p > TS_LAST_CHAR)
            continue;
        const stbtt_bakedchar *b = &f->ch[*p - TS_FIRST_CHAR];
        int gw = b->x1 - b->x0;
        int gh = b->y1 - b->y0;
        int gx = iround(fx + b->xoff);
        int gy = iround((float)py + b->yoff);
        if (gw > 0 && gh > 0 && gx < TS_SCREEN_W && gx + gw > 0 && gy < TS_SCREEN_H && gy + gh > 0) {
            int sx0 = gx < 0 ? -gx : 0;
            int sy0 = gy < 0 ? -gy : 0;
            int sx1 = gw;
            if (gx + sx1 > TS_SCREEN_W)
                sx1 = TS_SCREEN_W - gx;
            int sy1 = gh;
            if (gy + sy1 > TS_SCREEN_H)
                sy1 = TS_SCREEN_H - gy;
            for (int yy = sy0; yy < sy1; yy++) {
                const unsigned char *src = f->atlas + (size_t)(b->y0 + yy) * f->aw + b->x0;
                uint16_t *dst = fb + (size_t)(gy + yy) * TS_SCREEN_W + gx;
                for (int xx = sx0; xx < sx1; xx++) {
                    unsigned a = src[xx];
                    if (a)
                        blend_px(&dst[xx], color, a);
                }
            }
        }
        fx += b->xadvance;
    }
}

static void text_right(uint16_t *fb, const ts_font_t *f, int x_right, float baseline, const char *s, uint16_t color)
{
    text_draw(fb, f, (float)x_right - text_width(f, s), baseline, s, color);
}

static void text_fit_left(uint16_t *fb, const ts_font_t *f, float x, float baseline, float maxw,
                          const char *s, uint16_t color)
{
    if (maxw <= 0)
        return;
    if (text_width(f, s) <= maxw) {
        text_draw(fb, f, x, baseline, s, color);
        return;
    }
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", s);
    size_t n = strlen(buf);
    while (n > 0 && text_width(f, buf) > maxw)
        buf[--n] = '\0';
    if (n > 0 && n + 2 < sizeof(buf)) {
        float dotw = text_width(f, "..");
        while (n > 0 && text_width(f, buf) + dotw > maxw)
            buf[--n] = '\0';
        if (n > 0) {
            buf[n] = '.';
            buf[n + 1] = '.';
            buf[n + 2] = '\0';
        }
    }
    text_draw(fb, f, x, baseline, buf, color);
}

/* ------------------------------------------------------------------ */
/* value formatting                                                    */
/* ------------------------------------------------------------------ */

static void fmt_freq(char *b, size_t n, double mhz, int compact)
{
    if (mhz <= 0) {
        snprintf(b, n, "--");
        return;
    }
    if (compact) {
        if (mhz >= 1000)
            snprintf(b, n, "%.2fG", mhz / 1000.0);
        else
            snprintf(b, n, "%.0fM", mhz);
    } else {
        if (mhz >= 1000)
            snprintf(b, n, "%.2f GHz", mhz / 1000.0);
        else
            snprintf(b, n, "%.0f MHz", mhz);
    }
}

static void fmt_rate(char *b, size_t n, double bps)
{
    if (bps < 0)
        bps = 0;
    if (bps < 0.5) {
        snprintf(b, n, "0 B/s");
        return;
    }
    const char *unit = "B/s";
    double v = bps;
    if (v >= 1024.0) {
        v /= 1024.0;
        unit = "KB/s";
    }
    if (v >= 1024.0) {
        v /= 1024.0;
        unit = "MB/s";
    }
    if (v >= 1024.0) {
        v /= 1024.0;
        unit = "GB/s";
    }
    if (v >= 100.0)
        snprintf(b, n, "%.0f %s", v, unit);
    else if (v >= 10.0)
        snprintf(b, n, "%.1f %s", v, unit);
    else
        snprintf(b, n, "%.2f %s", v, unit);
}

static void fmt_mem_pair(char *b, size_t n, double used_kb, double total_kb)
{
    if (total_kb >= 1024.0 * 1024.0)
        snprintf(b, n, "%.2f / %.2f GB", used_kb / 1048576.0, total_kb / 1048576.0);
    else if (total_kb >= 1024.0)
        snprintf(b, n, "%.0f / %.0f MB", used_kb / 1024.0, total_kb / 1024.0);
    else
        snprintf(b, n, "%.0f / %.0f KB", used_kb, total_kb);
}

/* compact memory line used in the multi-temperature layout */
static void fmt_mem_compact(char *b, size_t n, double used_kb, double total_kb)
{
    if (total_kb >= 1024.0 * 1024.0)
        snprintf(b, n, "%.2f/%.2fGB", used_kb / 1048576.0, total_kb / 1048576.0);
    else if (total_kb >= 1024.0)
        snprintf(b, n, "%.0f/%.0fMB", used_kb / 1024.0, total_kb / 1024.0);
    else
        snprintf(b, n, "%.0f/%.0fKB", used_kb, total_kb);
}

static uint16_t load_color(double usage)
{
    if (usage >= 85.0) return C_RED;
    if (usage >= 60.0) return C_AMBER;
    return C_CYAN;
}

/* ------------------------------------------------------------------ */
/* header + background                                                 */
/* ------------------------------------------------------------------ */

static void draw_background(uint16_t *fb)
{
    for (int y = 0; y < TS_SCREEN_H; y++) {
        int r = 10 - (6 * y) / (TS_SCREEN_H - 1);
        int g = 20 - (12 * y) / (TS_SCREEN_H - 1);
        int b = 32 - (18 * y) / (TS_SCREEN_H - 1);
        fill_rect(fb, 0, y, TS_SCREEN_W, 1, RGB565(r, g, b));
    }
}

/* A compact masthead: large hostname, large clock, smaller uptime.  The old
 * decorative product word is intentionally gone so those pixels go to data. */
static void draw_header(uint16_t *fb, const ts_snapshot *s, long long now_epoch)
{
    const ts_font_t *hf = ui(22), *clk = mono(18), *uf = ui(14);
    float cy = 13.5f;
    fill_round_rect(fb, 8, 5, 4, 17, 2, C_CYAN);
    char tbuf[24] = "--:--:--";
    time_t tt = (time_t)now_epoch;
    struct tm *lt = localtime(&tt);
    if (lt)
        strftime(tbuf, sizeof(tbuf), "%H:%M:%S", lt);
    int right = TS_SCREEN_W - 8;
    int clock_x = right - iround(text_width(clk, tbuf));
    text_draw(fb, clk, (float)clock_x, mid_base(clk, cy), tbuf, C_TEXT);
    int host_right = clock_x - 8;
    if (s->uptime_sec >= 0) {
        long long up = s->uptime_sec;
        long long days = up / 86400;
        int hh = (int)((up % 86400) / 3600);
        int mm = (int)(((up % 86400) % 3600) / 60);
        char ubuf[48];
        if (days > 0)
            snprintf(ubuf, sizeof(ubuf), "UP %lldd %02d:%02d", days, hh, mm);
        else
            snprintf(ubuf, sizeof(ubuf), "UP %02d:%02d", hh, mm);
        int ux = host_right - iround(text_width(uf, ubuf));
        text_draw(fb, uf, (float)ux, mid_base(uf, cy), ubuf, C_MUTED);
        host_right = ux - 7;
    }
    if (host_right - 11 > 25) {
        fill_rect(fb, 16, 7, 1, 13, C_BORDER);
        text_fit_left(fb, hf, 21.0f, mid_base(hf, cy), (float)(host_right - 22),
                      s->hostname[0] ? s->hostname : "router", C_TEXT);
    }
    fill_rect(fb, 6, 28, TS_SCREEN_W - 12, 1, C_LINE);
}

/* ------------------------------------------------------------------ */
/* CPU: up to 4 big cells per page, usage + relative-frequency bars     */
/* ------------------------------------------------------------------ */

#define CPU_Y 30
#define CPU_HEAD_H 22
#define CPU_ROW_H 40
#define C_FREQ RGB565(86, 166, 214)

static int cpu_rows_for(int shown)
{
    if (shown <= 2)
        return 1;
    return 2; /* stable two-row area, including a partial last page of >4 CPUs */
}

static int cpu_panel_height(int shown)
{
    return CPU_HEAD_H + cpu_rows_for(shown) * CPU_ROW_H + 2;
}

static void draw_core_cell(uint16_t *fb, int idx, int cx, int cy, int cellw,
                           double usage, double mhz, double max_mhz)
{
    if (usage < 0) usage = 0;
    if (usage > 100) usage = 100;
    uint16_t color = load_color(usage);
    char lab[16], pct[24], fr[28];
    snprintf(lab, sizeof(lab), "C%d", idx);
    snprintf(pct, sizeof(pct), "%.0f%%", usage);
    fmt_freq(fr, sizeof(fr), mhz, 0);
    const ts_font_t *lf = ui(18), *pf = mono(28), *ff = mono(18);
    float centre = (float)cy + 14.0f;
    text_draw(fb, lf, (float)cx, mid_base(lf, centre), lab, C_TEXT);
    float px = (float)cx + text_width(lf, lab) + 7.0f;
    text_draw(fb, pf, px, mid_base(pf, centre), pct, C_TEXT);
    text_right(fb, ff, cx + cellw, mid_base(ff, centre), fr, C_MUTED);

    /* Primary bar: this logical core's busy percentage (0..100). */
    int uy = cy + 29;
    fill_round_rect(fb, cx, uy, cellw, 5, 2, C_TRACK);
    int ufill = iround((double)cellw * usage / 100.0);
    if (ufill > 0)
        fill_round_rect(fb, cx, uy, ufill, 5, 2, color);

    /* Secondary bar: current frequency relative to the highest frequency
     * among all sampled logical CPUs (so the scale stays put across pages). */
    int fy = cy + 36;
    fill_rect(fb, cx, fy, cellw, 2, C_LINE);
    if (mhz > 0 && max_mhz > 0) {
        double ratio = mhz / max_mhz;
        if (ratio > 1.0) ratio = 1.0;
        int ffill = iround((double)cellw * ratio);
        if (ffill < 1) ffill = 1;
        fill_rect(fb, cx, fy, ffill, 2, C_FREQ);
    }
}

static void draw_cpu_panel(uint16_t *fb, const ts_snapshot *s)
{
    int shown = s->cpu.shown;
    if (shown < 0) shown = 0;
    if (shown > TS_MAX_CORES) shown = TS_MAX_CORES;
    int start = s->cpu.first;
    if (start < 0 || start >= shown) start = 0;
    int window = shown - start;
    if (window > TS_MAX_CORES_PER_PAGE) window = TS_MAX_CORES_PER_PAGE;
    int cols = shown == 1 ? 1 : 2;
    int x = 6, y = CPU_Y, w = TS_SCREEN_W - 12;
    int h = cpu_panel_height(shown);
    draw_panel(fb, x, y, w, h);
    fill_round_rect(fb, x + 9, y + 6, 3, 12, 1, C_CYAN);
    const ts_font_t *tf = ui(19), *sf = ui(16), *af = ui(13), *vf = mono(20);
    text_draw(fb, tf, (float)x + 17.0f, mid_base(tf, (float)y + 11.0f), "CPU", C_TEXT);
    if (shown > TS_MAX_CORES_PER_PAGE) {
        char extra[24];
        snprintf(extra, sizeof(extra), "%d-%d / %d", start + 1, start + window, shown);
        text_draw(fb, sf, (float)x + 20.0f + text_width(tf, "CPU"),
                  mid_base(sf, (float)y + 11.5f), extra, C_MUTED);
    }
    char avg[32];
    snprintf(avg, sizeof(avg), "%.1f%%", s->cpu.avg_usage);
    int ax = x + w - 10 - iround(text_width(vf, avg));
    text_draw(fb, vf, (float)ax, mid_base(vf, (float)y + 11.0f), avg, C_CYAN);
    text_right(fb, af, ax - 6, mid_base(af, (float)y + 11.5f), "AVG", C_MUTED);

    /* Tiny key so the stacked usage/frequency charts are self-explanatory. */
    const ts_font_t *lf = ui(13);
    int legend_r = ax - 14 - iround(text_width(af, "AVG")) - 7;
    int fw = iround(text_width(lf, "FREQ"));
    text_right(fb, lf, legend_r, mid_base(lf, (float)y + 11.5f), "FREQ", C_MUTED);
    fill_rect(fb, legend_r - fw - 15, y + 10, 11, 3, C_FREQ);
    int uw = iround(text_width(lf, "USE"));
    int ur = legend_r - fw - 23;
    text_right(fb, lf, ur, mid_base(lf, (float)y + 11.5f), "USE", C_MUTED);
    fill_rect(fb, ur - uw - 15, y + 9, 11, 5, C_CYAN);

    int top = y + CPU_HEAD_H;
    int gap = 8;
    int cellw = cols == 1 ? w - 20 : (w - 20 - gap) / 2;
    double max_mhz = 0;
    for (int i = 0; i < shown; i++)
        if (s->cpu.freq_mhz[i] > max_mhz && s->cpu.freq_mhz[i] < 1e9)
            max_mhz = s->cpu.freq_mhz[i];
    for (int i = 0; i < window; i++) {
        int col = i % cols, row = i / cols;
        int cx = x + 10 + col * (cellw + gap);
        int cy = top + row * CPU_ROW_H;
        draw_core_cell(fb, start + i, cx, cy, cellw, s->cpu.usage[start + i],
                       s->cpu.freq_mhz[start + i], max_mhz);
    }
    if (shown == 0) {
        const ts_font_t *pf = ui(16);
        text_draw(fb, pf, (float)x + 17.0f, mid_base(pf, (float)(top + 15)),
                  "no CPU data (/proc/stat unavailable)", C_MUTED);
    }
}

/* ------------------------------------------------------------------ */
/* temperature ribbon: 1 large readout, or up to 4 simultaneous cells   */
/* ------------------------------------------------------------------ */

static uint16_t temp_accent(const ts_temp_metrics *t)
{
    if (!t || !t->valid) return C_MUTED;
    return t->temp_c >= 80.0 ? C_RED : t->temp_c >= 65.0 ? C_AMBER : C_GREEN;
}

static uint16_t temp_value_color(const ts_temp_metrics *t)
{
    if (!t || !t->valid) return C_MUTED;
    return t->temp_c >= 80.0 ? C_RED : t->temp_c >= 65.0 ? C_AMBER : C_TEXT;
}

static void draw_temp_panel(uint16_t *fb, int x, int y, int w, int h, const ts_snapshot *s)
{
    draw_panel(fb, x, y, w, h);
    int n = s->ntemps;
    if (n < 0) n = 0;
    if (n > TS_MAX_SELECTED_TEMPS) n = TS_MAX_SELECTED_TEMPS;
    if (n <= 1) {
        const ts_temp_metrics *t = n == 1 ? &s->temps[0] : NULL;
        int valid = t && t->valid;
        char val[32];
        if (valid) snprintf(val, sizeof(val), "%.0f\xC2\xB0" "C", t->temp_c);
        else snprintf(val, sizeof(val), "--");
        const ts_font_t *lf = ui(20), *vf = mono(h >= 72 ? 48 : 46);
        float cy = (float)y + (float)h / 2.0f;
        fill_round_rect(fb, x + 11, iround(cy) - 10, 4, 20, 2, temp_accent(t));
        const char *lab = valid && t->short_label[0] ? t->short_label : (n == 0 ? "NO TEMP" : "TEMP");
        float valw = text_width(vf, val);
        text_fit_left(fb, lf, (float)x + 23.0f, mid_base(lf, cy),
                      (float)w - 48.0f - valw, lab, valid ? C_TEXT : C_MUTED);
        text_right(fb, vf, x + w - 12, mid_base(vf, cy), val, temp_value_color(t));
        return;
    }
    int tw = w / n;
    int large = h >= 70;
    const ts_font_t *lf = ui(large ? 17 : 16);
    const ts_font_t *vf;
    if (large) vf = mono(n == 2 ? 48 : n == 3 ? 40 : 36);
    else vf = mono(n == 2 ? 42 : n == 3 ? 36 : 32);
    for (int i = 0; i < n; i++) {
        int tx = x + i * tw;
        int cellw = i == n - 1 ? w - i * tw : tw;
        if (i > 0)
            fill_rect(fb, tx, y + 9, 1, h - 18, C_LINE);
        const ts_temp_metrics *t = &s->temps[i];
        int valid = t->valid;
        const char *lab = valid && t->short_label[0] ? t->short_label : "TEMP";
        char val[32];
        if (valid) snprintf(val, sizeof(val), "%.0f\xC2\xB0" "C", t->temp_c);
        else snprintf(val, sizeof(val), "--");
        float block = lf->px + 1.0f + vf->px;
        float top = (float)y + ((float)h - block) / 2.0f;
        if (top < (float)y + 2.0f) top = (float)y + 2.0f;
        fill_round_rect(fb, tx + 8, iround(top + 3.0f), 3, 11, 1, temp_accent(t));
        text_fit_left(fb, lf, (float)tx + 15.0f, mid_base(lf, top + lf->px / 2.0f),
                      (float)cellw - 21.0f, lab, valid ? C_TEXT : C_MUTED);
        text_draw(fb, vf, (float)tx + 8.0f, top + lf->px + 1.0f + vf->ascent,
                  val, temp_value_color(t));
    }
}

/* ------------------------------------------------------------------ */
/* memory and disk: big percentage + proportional usage bar chart       */
/* ------------------------------------------------------------------ */

static void draw_stat_tile(uint16_t *fb, int x, int y, int w, int h, const char *title,
                           double pct, const char *sub, uint16_t accent, int valid)
{
    draw_panel(fb, x, y, w, h);
    if (!(pct >= 0)) pct = 0;
    if (pct > 100) pct = 100;
    int tall = h >= 68;
    const ts_font_t *tf = ui(tall ? 18 : 16);
    const ts_font_t *vf = mono(tall ? 36 : 32);
    const ts_font_t *sf = mono(tall ? 15 : 13);
    char val[32];
    if (valid) snprintf(val, sizeof(val), "%.0f%%", pct); else snprintf(val, sizeof(val), "--");
    float title_cy = (float)y + (tall ? 17.0f : 15.0f);
    fill_round_rect(fb, x + 9, iround(title_cy) - 6, 3, 12, 1, accent);
    text_fit_left(fb, tf, (float)x + 17.0f, mid_base(tf, title_cy), (float)w - 26.0f, title, C_TEXT);
    float pct_cy = (float)y + (tall ? 21.0f : 18.0f);
    text_right(fb, vf, x + w - 10, mid_base(vf, pct_cy), val, valid ? accent : C_MUTED);

    int bx = x + 10, bw = w - 20;
    int by = y + (tall ? 42 : 33);
    int bh = tall ? 7 : 6;
    fill_round_rect(fb, bx, by, bw, bh, bh / 2, C_TRACK);
    if (valid) {
        int fillw = iround((double)bw * pct / 100.0);
        if (fillw > 0)
            fill_round_rect(fb, bx, by, fillw, bh, bh / 2, accent);
        /* Quarter ticks turn the track into a readable usage gauge. */
        for (int k = 1; k < 4; k++) {
            int tx = bx + bw * k / 4;
            fill_rect(fb, tx, by + 2, 1, bh - 4, C_PANEL);
        }
    }
    float sub_base = (float)(by + bh) + (tall ? 3.0f : 2.0f) + sf->ascent;
    text_fit_left(fb, sf, (float)x + 10.0f, sub_base, (float)w - 20.0f, sub, C_MUTED);
}

static void draw_memory_tile(uint16_t *fb, int x, int y, int w, int h, const ts_snapshot *s)
{
    int valid = s->mem.total_kb > 0;
    char sub[80];
    if (valid) fmt_mem_pair(sub, sizeof(sub), s->mem.used_kb, s->mem.total_kb);
    else snprintf(sub, sizeof(sub), "no memory data");
    uint16_t accent = s->mem.used_pct >= 85.0 ? C_RED : C_VIOLET;
    draw_stat_tile(fb, x, y, w, h, "MEM", s->mem.used_pct, sub, accent, valid);
}

static void draw_disk_tile(uint16_t *fb, int x, int y, int w, int h, const ts_snapshot *s)
{
    const ts_disk_metrics *d = &s->disk;
    char title[180], sub[100];
    if (d->valid) {
        snprintf(title, sizeof(title), "DISK %s", d->mount);
        fmt_mem_pair(sub, sizeof(sub), d->used_kb, d->total_kb);
        size_t used = strlen(sub);
        if (d->fstype[0] && used + strlen(d->fstype) + 3 < sizeof(sub))
            snprintf(sub + used, sizeof(sub) - used, "  %s", d->fstype);
        uint16_t accent = d->used_pct >= 85.0 ? C_RED : d->used_pct >= 65.0 ? C_AMBER : C_GREEN;
        draw_stat_tile(fb, x, y, w, h, title, d->used_pct, sub, accent, 1);
    } else {
        draw_stat_tile(fb, x, y, w, h, "DISK", 0, "no read-write filesystem", C_MUTED, 0);
    }
}

/* ------------------------------------------------------------------ */
/* network card: full-width, numeric rates only (unbounded burst data    */
/* has no honest fixed 0..100% bar scale).                              */
/* ------------------------------------------------------------------ */

static void draw_net_card(uint16_t *fb, int x, int y, int w, int h, const ts_snapshot *s)
{
    draw_panel(fb, x, y, w, h);
    char title[64] = "NET n/a";
    if (s->net.iface[0]) snprintf(title, sizeof(title), "NET %s", s->net.iface);
    char rt[24] = "";
    uint16_t rcol = C_MUTED;
    if (s->net.present) {
        if (s->net.up == 0) { snprintf(rt, sizeof(rt), "DOWN"); rcol = C_AMBER; }
        else if (s->net.link_mbps > 0) snprintf(rt, sizeof(rt), "%dM", s->net.link_mbps);
        else if (s->net.up == 1) snprintf(rt, sizeof(rt), "UP");
    }
    char rxv[40], txv[40];
    if (s->net.present) {
        fmt_rate(rxv, sizeof(rxv), s->net.rx_bps);
        fmt_rate(txv, sizeof(txv), s->net.tx_bps);
    } else { snprintf(rxv, sizeof(rxv), "--"); snprintf(txv, sizeof(txv), "--"); }

    if (h < 60) {
        /* Compact: title/status line, then RX and TX side-by-side. */
        const ts_font_t *tf = ui(16), *vf = mono(26), *lf = ui(14), *rrf = mono(14);
        int rw = iround(text_width(rrf, rt));
        int rx = x + w - 9 - rw;
        float block = tf->px + 1.0f + vf->px;
        float top = (float)y + ((float)h - block) / 2.0f;
        if (top < (float)y + 1.0f) top = (float)y + 1.0f;
        fill_round_rect(fb, x + 9, iround(top + 3.0f), 3, 12, 1, C_CYAN);
        text_fit_left(fb, tf, (float)x + 17.0f, mid_base(tf, top + tf->px / 2.0f),
                      (float)(rx - 5 - (x + 17)), title, C_TEXT);
        if (rt[0]) text_right(fb, rrf, x + w - 9, mid_base(rrf, top + tf->px / 2.0f), rt, rcol);
        int half = (w - 24) / 2;
        float vc = top + tf->px + 1.0f + vf->px / 2.0f;
        for (int k = 0; k < 2; k++) {
            int hx = x + 8 + k * (half + 8);
            text_draw(fb, lf, (float)hx, mid_base(lf, vc), k == 0 ? "RX" : "TX", k == 0 ? C_CYAN : C_AMBER);
            text_right(fb, vf, hx + half, mid_base(vf, vc), k == 0 ? rxv : txv, C_TEXT);
        }
        return;
    }

    const ts_font_t *tf, *vf, *lf;
    const ts_font_t *rrf = mono(15);
    if (h >= 125) { tf = ui(20); vf = mono(40); lf = ui(16); }
    else if (h >= 90) { tf = ui(20); vf = mono(36); lf = ui(16); }
    else if (h >= 72) { tf = ui(18); vf = mono(26); lf = ui(15); }
    else { tf = ui(18); vf = mono(24); lf = ui(15); }
    float block = tf->px + 2.0f + 2.0f * vf->px;
    float top = (float)y + ((float)h - block) / 2.0f;
    if (top < (float)y + 2.0f) top = (float)y + 2.0f;
    fill_round_rect(fb, x + 9, iround(top + 3.0f), 3, 12, 1, C_CYAN);
    int rw = iround(text_width(rrf, rt));
    text_fit_left(fb, tf, (float)x + 17.0f, mid_base(tf, top + tf->px / 2.0f),
                  (float)(w - 38 - rw), title, C_TEXT);
    if (rt[0]) text_right(fb, rrf, x + w - 9, mid_base(rrf, top + tf->px / 2.0f), rt, rcol);
    for (int k = 0; k < 2; k++) {
        float cy = top + tf->px + 2.0f + vf->px * ((float)k + 0.5f);
        text_draw(fb, lf, (float)x + 11.0f, mid_base(lf, cy), k == 0 ? "RX" : "TX",
                  k == 0 ? C_CYAN : C_AMBER);
        text_right(fb, vf, x + w - 10, mid_base(vf, cy), k == 0 ? rxv : txv, C_TEXT);
    }
}

/* ------------------------------------------------------------------ */
/* main entry                                                          */
/* ------------------------------------------------------------------ */

void ts_render(uint16_t *fb, const ts_snapshot *s, const ts_config *cfg, long long now_epoch)
{
    draw_background(fb);
    draw_header(fb, s, now_epoch);
    int shown = s->cpu.shown;
    if (shown < 0) shown = 0;
    if (shown > TS_MAX_CORES) shown = TS_MAX_CORES;
    draw_cpu_panel(fb, s);

    const int gap = 4;
    int x = 6, W = TS_SCREEN_W - 12;
    int bottom = TS_SCREEN_H - 6;
    int top = CPU_Y + cpu_panel_height(shown) + 3;
    int H = bottom - top;
    if (H < 40) H = 40;
    int temp_h = H >= 180 ? 76 : 64;
    if (temp_h > H - 20) temp_h = H - 20;
    draw_temp_panel(fb, x, top, W, temp_h, s);
    int ly = top + temp_h + gap;
    int LH = bottom - ly;
    if (LH < 20) return;
    int stats_on = cfg->show_memory || cfg->show_disk;
    int net_h = LH;
    int stats_h = 0;
    if (stats_on) {
        net_h = LH >= 125 ? 76 : 46;
        stats_h = LH - net_h - gap;
        if (stats_h < 30) { stats_h = 0; stats_on = 0; net_h = LH; }
    }
    if (stats_on) {
        int ny = ly + stats_h + gap;
        if (cfg->show_memory && cfg->show_disk) {
            int mw = (W - gap) / 2;
            draw_memory_tile(fb, x, ly, mw, stats_h, s);
            draw_disk_tile(fb, x + mw + gap, ly, W - mw - gap, stats_h, s);
        } else if (cfg->show_memory) {
            draw_memory_tile(fb, x, ly, W, stats_h, s);
        } else {
            draw_disk_tile(fb, x, ly, W, stats_h, s);
        }
        draw_net_card(fb, x, ny, W, net_h, s);
    } else {
        draw_net_card(fb, x, ly, W, net_h, s);
    }
}
