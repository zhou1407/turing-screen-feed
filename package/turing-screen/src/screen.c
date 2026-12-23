/* screen.c - Turing 3.5" 480x320 USB CDC-ACM display protocol.
 *
 * Wire format (derived from UsbMonitor.exe, see docs/protocol.md):
 *   - serial: 115200 8N1, DTR and RTS asserted
 *   - every command starts with a 6-byte header: 40-bit big-endian bitfield
 *     (a1<<30 | a2<<20 | a3<<10 | a4), followed by the opcode byte.
 *   - some commands append a 10-byte body directly after the opcode.
 *   - a frame is: header(opcode 197, x0,y0,x1,y1 inclusive), 10 ms, then
 *     W*H RGB565 pixels, row major, top-down, little-endian, no padding.
 */
#include "ts.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif

struct ts_screen {
    char port[160];
    uint8_t *tx; /* W*H*2 bytes, explicit little-endian RGB565 */
#ifdef _WIN32
    HANDLE h;
#else
    int fd;
#endif
};

static void set_err(char *err, size_t errsz, const char *msg)
{
    if (err && errsz)
        snprintf(err, errsz, "%s", msg);
}

static void pack_header(uint8_t *p, unsigned op, unsigned a1, unsigned a2,
                        unsigned a3, unsigned a4)
{
    p[0] = (uint8_t)(a1 >> 2);
    p[1] = (uint8_t)(((a1 & 3) << 6) + (a2 >> 4));
    p[2] = (uint8_t)(((a2 & 0xF) << 4) + (a3 >> 6));
    p[3] = (uint8_t)(((a3 & 0x3F) << 2) + (a4 >> 8));
    p[4] = (uint8_t)(a4 & 0xFF);
    p[5] = (uint8_t)op;
}

#ifndef _WIN32
/* Find the USB device directory carrying idVendor/idProduct for a tty. */
static int tty_vidpid(const char *tty, unsigned *vid, unsigned *pid)
{
    static const char *parents[] = { "../", "../../" };
    for (int i = 0; i < 2; i++) {
        char path[512], buf[64];
        snprintf(path, sizeof(path), "/sys/class/tty/%s/device/%sidVendor", tty, parents[i]);
        FILE *f = fopen(path, "r");
        if (!f)
            continue;
        if (!fgets(buf, sizeof(buf), f)) {
            fclose(f);
            continue;
        }
        fclose(f);
        unsigned v = (unsigned)strtoul(buf, NULL, 16);
        snprintf(path, sizeof(path), "/sys/class/tty/%s/device/%sidProduct", tty, parents[i]);
        f = fopen(path, "r");
        if (!f)
            continue;
        if (!fgets(buf, sizeof(buf), f)) {
            fclose(f);
            continue;
        }
        fclose(f);
        *vid = v;
        *pid = (unsigned)strtoul(buf, NULL, 16);
        return 0;
    }
    return -1;
}

/* auto: prefer the known 1a86:5722 display, else a lone ttyACM node. */
static int find_auto_port(char *out, size_t outsz, char *err, size_t errsz)
{
    DIR *d = opendir("/dev");
    if (!d) {
        set_err(err, errsz, "cannot open /dev");
        return -1;
    }
    int ninst = 0, lone_ok = 0;
    char lone[64] = "";
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (strncmp(de->d_name, "ttyACM", 6) != 0 && strncmp(de->d_name, "ttyUSB", 6) != 0)
            continue;
        /* skip nodes for other subsystems that are not USB serial */
        unsigned vid = 0, pid = 0;
        if (tty_vidpid(de->d_name, &vid, &pid) == 0) {
            if (vid == 0x1a86 && pid == 0x5722) {
                snprintf(out, outsz, "/dev/%s", de->d_name);
                closedir(d);
                return 1;
            }
        } else if (strncmp(de->d_name, "ttyACM", 6) == 0) {
            lone_ok++;
            snprintf(lone, sizeof(lone), "/dev/%s", de->d_name);
        }
        ninst++;
    }
    closedir(d);
    if (lone_ok == 1) {
        snprintf(out, outsz, "%s", lone);
        fprintf(stderr, "turing-screen: no 1a86:5722 sysfs match, trying sole ACM node %s\n", lone);
        return 1;
    }
    (void)ninst;
    return 0;
}
#else
static int win_auto_port(char *out, size_t outsz)
{
    HKEY k;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DEVICEMAP\\SERIALCOMM", 0,
                      KEY_READ, &k) != ERROR_SUCCESS)
        return 0;
    char name[256];
    char val[64];
    DWORD type = 0;
    int found = 0;
    for (DWORD i = 0; i < 64; i++) {
        /* The registry value *data* is "COMx"; the value name is a device path. */
        DWORD nlen = sizeof(name), vlen = sizeof(val);
        if (RegEnumValueA(k, i, name, &nlen, NULL, &type, (LPBYTE)val, &vlen) != ERROR_SUCCESS)
            break;
        if ((type == REG_SZ || type == REG_EXPAND_SZ) && vlen > 0) {
            val[sizeof(val) - 1] = 0;
            if (!strncmp(val, "COM", 3)) {
                snprintf(out, outsz, "%s", val);
                found = 1;
                break;
            }
        }
    }
    RegCloseKey(k);
    return found;
}
#endif

/* Strict identity probe used by service gating and hotplug. Unlike auto port
 * fallback, this never guesses from the number of unrelated ACM devices. */
int ts_screen_find_target(char *out, size_t outsz)
{
    if (!out || outsz == 0)
        return -1;
    out[0] = 0;
#ifdef _WIN32
    if (win_auto_port(out, outsz))
        return 0;
    return -1;
#else
    DIR *d = opendir("/dev");
    if (!d)
        return -1;
    struct dirent *de;
    int found = -1;
    while ((de = readdir(d)) != NULL) {
        if (strncmp(de->d_name, "ttyACM", 6) != 0 && strncmp(de->d_name, "ttyUSB", 6) != 0)
            continue;
        unsigned vid = 0, pid = 0;
        if (tty_vidpid(de->d_name, &vid, &pid) == 0 && vid == 0x1a86 && pid == 0x5722) {
            snprintf(out, outsz, "/dev/%s", de->d_name);
            found = 0;
            break;
        }
    }
    closedir(d);
    return found;
#endif
}

ts_screen *ts_screen_open(const char *port, char *err, size_t errsz)
{
    ts_screen *s = calloc(1, sizeof(*s));
    if (!s) {
        set_err(err, errsz, "out of memory");
        return NULL;
    }
    char chosen[160];
    chosen[0] = 0;
    if (!port || !port[0] || !strcmp(port, "auto")) {
#ifdef _WIN32
        if (!win_auto_port(chosen, sizeof(chosen))) {
            set_err(err, errsz, "no COM port found; pass port COM3 explicitly");
            free(s);
            return NULL;
        }
#else
        int r = find_auto_port(chosen, sizeof(chosen), err, errsz);
        if (r <= 0) {
            if (r == 0)
                set_err(err, errsz, "no Turing display (USB 1a86:5722) found; check dmesg and cdc-acm, or set port");
            free(s);
            return NULL;
        }
#endif
    } else {
        snprintf(chosen, sizeof(chosen), "%s", port);
    }

#ifdef _WIN32
    char dev[192];
    if (!strncmp(chosen, "COM", 3))
        snprintf(dev, sizeof(dev), "\\\\.\\%s", chosen);
    else
        snprintf(dev, sizeof(dev), "%s", chosen);
    HANDLE h = CreateFileA(dev, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        snprintf(err, errsz, "cannot open %s (Win32 error %lu)", chosen, (unsigned long)GetLastError());
        free(s);
        return NULL;
    }
    DCB dcb;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) {
        snprintf(err, errsz, "GetCommState(%s) failed", chosen);
        CloseHandle(h);
        free(s);
        return NULL;
    }
    dcb.BaudRate = CBR_115200;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    if (!SetCommState(h, &dcb)) {
        snprintf(err, errsz, "SetCommState(%s) failed (Win32 error %lu)", chosen, (unsigned long)GetLastError());
        CloseHandle(h);
        free(s);
        return NULL;
    }
    SetupComm(h, 4096, 65536);
    COMMTIMEOUTS ct;
    memset(&ct, 0, sizeof(ct));
    ct.WriteTotalTimeoutConstant = 8000;
    ct.ReadTotalTimeoutConstant = 100;
    SetCommTimeouts(h, &ct);
    PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);
    EscapeCommFunction(h, SETDTR);
    EscapeCommFunction(h, SETRTS);
    s->h = h;
#else
    char dev[192];
    if (chosen[0] != '/')
        snprintf(dev, sizeof(dev), "/dev/%s", chosen);
    else
        snprintf(dev, sizeof(dev), "%s", chosen);
    int fd = open(dev, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        snprintf(err, errsz, "cannot open %s: %s", dev, strerror(errno));
        free(s);
        return NULL;
    }
    struct termios tio;
    memset(&tio, 0, sizeof(tio));
    if (tcgetattr(fd, &tio) != 0) {
        snprintf(err, errsz, "tcgetattr(%s) failed: %s", dev, strerror(errno));
        close(fd);
        free(s);
        return NULL;
    }
    cfmakeraw(&tio);
    cfsetispeed(&tio, B115200);
    cfsetospeed(&tio, B115200);
    tio.c_cflag |= (CLOCAL | CREAD);
    tio.c_cflag &= ~(PARENB | CSTOPB | CRTSCTS);
    tio.c_cflag &= ~CSIZE;
    tio.c_cflag |= CS8;
    tio.c_cc[VMIN] = 0;
    tio.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &tio) != 0) {
        snprintf(err, errsz, "tcsetattr(%s) failed: %s", dev, strerror(errno));
        close(fd);
        free(s);
        return NULL;
    }
    int bits = TIOCM_DTR | TIOCM_RTS;
    if (ioctl(fd, TIOCMBIS, &bits) != 0) {
        snprintf(err, errsz, "setting DTR/RTS on %s failed: %s", dev, strerror(errno));
        close(fd);
        free(s);
        return NULL;
    }
    tcflush(fd, TCIOFLUSH);
    s->fd = fd;
#endif
    snprintf(s->port, sizeof(s->port), "%s", chosen);
    s->tx = malloc((size_t)TS_SCREEN_W * TS_SCREEN_H * 2);
    if (!s->tx) {
        set_err(err, errsz, "out of memory");
        ts_screen_close(s);
        return NULL;
    }
    return s;
}

void ts_screen_close(ts_screen *s)
{
    if (!s)
        return;
#ifdef _WIN32
    if (s->h != INVALID_HANDLE_VALUE && s->h) {
        FlushFileBuffers(s->h);
        CloseHandle(s->h);
    }
#else
    if (s->fd >= 0)
        close(s->fd);
#endif
    free(s->tx);
    free(s);
}

const char *ts_screen_port(const ts_screen *s)
{
    return s ? s->port : "";
}

#ifndef TS_WIN_WRITE_CHUNK
#define TS_WIN_WRITE_CHUNK 65536u
#endif

static int write_raw(ts_screen *s, const uint8_t *p, size_t len)
{
#ifdef _WIN32
    size_t off = 0;
    while (off < len) {
        DWORD chunk = (DWORD)(len - off > TS_WIN_WRITE_CHUNK ? TS_WIN_WRITE_CHUNK : len - off);
        DWORD wrote = 0;
        if (!WriteFile(s->h, p + off, chunk, &wrote, NULL) || wrote == 0) {
            fprintf(stderr, "turing-screen: serial write failed on %s (Win32 error %lu)\n",
                    s->port, (unsigned long)GetLastError());
            return -1;
        }
        off += wrote;
    }
    return 0;
#else
    size_t off = 0;
    double last_progress = ts_now();
    while (off < len) {
        ssize_t n = write(s->fd, p + off, len - off);
        if (n > 0) {
            off += (size_t)n;
            last_progress = ts_now();
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd pfd;
            pfd.fd = s->fd;
            pfd.events = POLLOUT;
            pfd.revents = 0;
            int r = poll(&pfd, 1, 1000);
            if (r < 0 && errno != EINTR) {
                fprintf(stderr, "turing-screen: poll(%s) failed: %s\n", s->port, strerror(errno));
                return -1;
            }
            if (r > 0 && (pfd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
                fprintf(stderr, "turing-screen: panel disconnected (%s)\n", s->port);
                return -1;
            }
            if (ts_now() - last_progress > 15.0) {
                fprintf(stderr, "turing-screen: serial write stalled on %s\n", s->port);
                return -1;
            }
            continue;
        }
        fprintf(stderr, "turing-screen: serial write on %s failed: %s\n", s->port, strerror(errno));
        return -1;
    }
    return 0;
#endif
}

/* Application brightness: 0% = dimmest, 100% = brightest.
 *
 * The controller takes a raw 0..255 field in opcode 110 header a1. A direct
 * percent-to-raw mapping (the v4.1.0 behavior) was observed on a real H69K
 * to be reversed: setting 0% lit the panel brightly and 100% made it dark.
 * Keep the public/UCI value intuitive by complementing the rounded raw value
 * on the wire: percent 0 -> raw 255 (dimmest), percent 100 -> raw 0 (brightest).
 * Only opcode 110's a1 changes; opcodes 122/121 and the frame path are untouched. */
static unsigned brightness_wire_raw(int brightness_percent)
{
    if (brightness_percent < 0)
        brightness_percent = 0;
    if (brightness_percent > 100)
        brightness_percent = 100;
    unsigned direct = (unsigned)((brightness_percent * 255 + 50) / 100);
    return 255u - direct;
}

static void brightness_wire_command(uint8_t header[6], int brightness_percent)
{
    pack_header(header, 110, brightness_wire_raw(brightness_percent), 0, 0, 0);
}

/* Send mirror command, orientation/size command, wait 500 ms, then brightness. */
int ts_screen_init(ts_screen *s, int invert, int mirror, int brightness_percent)
{
    uint8_t buf[16];
    /* Vendor 삏(): mirrorMode -> ꪨ(int) overload -> opcode 122 (0x7A)
     * as a 16-byte command whose body byte 0 is 0 or 1. */
    pack_header(buf, 122, 0, 0, 0, 0);
    buf[6] = (uint8_t)(mirror ? 1 : 0);
    if (write_raw(s, buf, 16) != 0)
        return -1;
    ts_sleep_ms(20);

    memset(buf, 0, sizeof(buf));
    pack_header(buf, 121, 0, 0, 0, 0);
    buf[6] = (uint8_t)(100 + (invert ? 3 : 2)); /* orientation: 2 landscape, 3 inverted */
    buf[7] = (uint8_t)(TS_SCREEN_W >> 8);
    buf[8] = (uint8_t)(TS_SCREEN_W & 0xFF);
    buf[9] = (uint8_t)(TS_SCREEN_H >> 8);
    buf[10] = (uint8_t)(TS_SCREEN_H & 0xFF);
    if (write_raw(s, buf, 16) != 0)
        return -1;
    ts_sleep_ms(500);

    /* Vendor brightness path: controller.됋(value) -> ꪨ(110, value, 0, 0, 0),
     * i.e. opcode 110 with the raw 0..255 field in header a1. Its electrical
     * brightness response is inverted; see brightness_wire_raw() above. */
    brightness_wire_command(buf, brightness_percent);
    if (write_raw(s, buf, 6) != 0)
        return -1;
    ts_sleep_ms(10);
    return 0;
}

/* Send one rectangle with opcode 197.  The vendor's partial-update path
 * (decompiled ꪨ_.cs:1811-1902 + ꢒ_.cs:3211-3304) sends OP x0 y0 x1 y1,
 * waits about 10 ms, then writes tightly packed rows of RGB565: no stride of
 * the full screen, only rect width * rect height * 2 bytes. */
static int send_rect_pixels(ts_screen *s, const uint16_t *fb, int fbw,
                            int x, int y, int rw, int rh)
{
    if (rw <= 0 || rh <= 0 || x < 0 || y < 0 || x + rw > fbw || y + rh > TS_SCREEN_H)
        return -1;
    if ((size_t)rw * (size_t)rh > (size_t)TS_SCREEN_W * TS_SCREEN_H)
        return -1;
    size_t k = 0;
    for (int j = 0; j < rh; j++) {
        const uint16_t *src = fb + (size_t)(y + j) * (size_t)fbw + (size_t)x;
        for (int i = 0; i < rw; i++) {
            uint16_t v = src[i];
            s->tx[k++] = (uint8_t)(v & 0xFF);
            s->tx[k++] = (uint8_t)(v >> 8);
        }
    }
    uint8_t hdr[6];
    pack_header(hdr, 197, (unsigned)x, (unsigned)y,
                (unsigned)(x + rw - 1), (unsigned)(y + rh - 1));
    if (write_raw(s, hdr, 6) != 0)
        return -1;
    ts_sleep_ms(10);
    return write_raw(s, s->tx, (size_t)rw * (size_t)rh * 2);
}

int ts_screen_send_frame(ts_screen *s, const uint16_t *fb, int w, int h)
{
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024)
        return -1;
    if ((size_t)w * (size_t)h > (size_t)TS_SCREEN_W * TS_SCREEN_H || h > TS_SCREEN_H)
        return -1;
    return send_rect_pixels(s, fb, w, 0, 0, w, h);
}

/* ---- incremental refresh planner --------------------------------------- */
/* The screen is mostly static.  Divide it into small tiles, mark a tile when
 * at least one pixel changed, then describe runs of marked tiles as packed
 * rectangles.  Equal runs in adjacent tile rows merge vertically.  A small
 * gap may be absorbed to trade a few extra pixels for one less USB command
 * and its protocol turnaround. */

#ifndef TS_DELTA_TILE_W
#define TS_DELTA_TILE_W 16
#endif
#ifndef TS_DELTA_TILE_H
#define TS_DELTA_TILE_H 8
#endif
#ifndef TS_DELTA_GAP
#define TS_DELTA_GAP 1
#endif

int ts_diff_rects(const uint16_t *oldfb, const uint16_t *newfb, int w, int h,
                  ts_dirty_rect *out, int max_rects)
{
    const int tw = TS_DELTA_TILE_W, th = TS_DELTA_TILE_H;
    if (!oldfb || !newfb || !out || w <= 0 || h <= 0 || w > TS_SCREEN_W || h > TS_SCREEN_H || max_rects < 1)
        return -1;
    int cols = (w + tw - 1) / tw, rows = (h + th - 1) / th;
    unsigned char *dirty = calloc((size_t)cols * (size_t)rows, 1);
    if (!dirty)
        return -1;
    for (int by = 0; by < rows; by++) {
        int y0 = by * th, y1 = y0 + th < h ? y0 + th : h;
        for (int bx = 0; bx < cols; bx++) {
            int x0 = bx * tw, x1 = x0 + tw < w ? x0 + tw : w;
            int changed = 0;
            for (int y = y0; y < y1 && !changed; y++) {
                const uint16_t *a = oldfb + (size_t)y * (size_t)w + x0;
                const uint16_t *b = newfb + (size_t)y * (size_t)w + x0;
                for (int x = x0; x < x1; x++) {
                    if (a[x - x0] != b[x - x0]) { changed = 1; break; }
                }
            }
            dirty[(size_t)by * (size_t)cols + bx] = (unsigned char)changed;
        }
    }
    int n = 0;
    for (int by = 0; by < rows; by++) {
        int band_y = by * th;
        int band_end = band_y + th < h ? band_y + th : h;
        int bx = 0;
        while (bx < cols) {
            const unsigned char *dr = dirty + (size_t)by * (size_t)cols;
            while (bx < cols && !dr[bx]) bx++;
            if (bx >= cols) break;
            int first = bx, last = bx;
            bx++;
            int clean = 0;
            while (bx < cols) {
                if (dr[bx]) { last = bx; clean = 0; bx++; }
                else if (++clean > TS_DELTA_GAP) break;
                else bx++;
            }
            int rx = first * tw;
            int rx1 = (last + 1) * tw < w ? (last + 1) * tw : w;
            int rw = rx1 - rx;
            int found = -1;
            for (int k = n - 1; k >= 0; k--) {
                if (out[k].x + out[k].w <= rx || out[k].x >= rx + rw) {
                    if (out[k].y + out[k].h < band_y) continue;
                    continue;
                }
                if (out[k].x == rx && out[k].w == rw && out[k].y + out[k].h == band_y) {
                    found = k;
                    break;
                }
            }
            if (found >= 0) {
                out[found].h += band_end - band_y;
            } else {
                if (n >= max_rects) { free(dirty); return -1; }
                out[n].x = rx; out[n].y = band_y; out[n].w = rw; out[n].h = band_end - band_y;
                n++;
            }
        }
    }
    free(dirty);
    return n;
}

int ts_screen_send_diff(ts_screen *s, const uint16_t *oldfb, const uint16_t *newfb,
                        int w, int h, int *rects_out, size_t *pixels_out)
{
    if (rects_out) *rects_out = 0;
    if (pixels_out) *pixels_out = 0;
    if (!s || !oldfb || !newfb || w <= 0 || h <= 0 || w > TS_SCREEN_W || h > TS_SCREEN_H || h > TS_SCREEN_H)
        return -1;
    ts_dirty_rect *rects = malloc(sizeof(*rects) * TS_DELTA_MAX_RECTS);
    if (!rects)
        return -1;
    int n = ts_diff_rects(oldfb, newfb, w, h, rects, TS_DELTA_MAX_RECTS);
    if (n < 0) {
        free(rects);
        /* Planner could not describe the frame: never leave the display
         * half-updated; fall back to the proven full-screen command. */
        if (ts_screen_send_frame(s, newfb, w, h) != 0)
            return -1;
        if (rects_out) *rects_out = 1;
        if (pixels_out) *pixels_out = (size_t)w * (size_t)h;
        return 0;
    }
    int nr = 0;
    size_t np = 0;
    for (int i = 0; i < n; i++) {
        if (send_rect_pixels(s, newfb, w, rects[i].x, rects[i].y, rects[i].w, rects[i].h) != 0) {
            free(rects);
            return -1;
        }
        nr++;
        np += (size_t)rects[i].w * (size_t)rects[i].h;
    }
    free(rects);
    if (rects_out) *rects_out = nr;
    if (pixels_out) *pixels_out = np;
    return 0;
}
