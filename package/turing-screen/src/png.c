/* png.c - tiny dependency-free PNG writer for previews (RGB888, stored deflate). */
#include "ts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t g_crc_table[256];
static int g_crc_ready;

static void crc_init(void)
{
    if (g_crc_ready)
        return;
    for (uint32_t n = 0; n < 256; n++) {
        uint32_t c = n;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : (c >> 1);
        g_crc_table[n] = c;
    }
    g_crc_ready = 1;
}

static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n)
{
    for (size_t i = 0; i < n; i++)
        crc = g_crc_table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return crc;
}

static uint32_t adler32(const uint8_t *p, size_t n)
{
    uint32_t a = 1, b = 0;
    while (n > 0) {
        size_t chunk = n > 5552 ? 5552 : n;
        n -= chunk;
        while (chunk--) {
            a += *p++;
            b += a;
        }
        a %= 65521;
        b %= 65521;
    }
    return (b << 16) | a;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static int write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len)
{
    uint8_t b4[4];
    put32(b4, len);
    if (fwrite(b4, 1, 4, f) != 4 || fwrite(type, 1, 4, f) != 4)
        return -1;
    uint32_t crc = crc_update(0xFFFFFFFFu, (const uint8_t *)type, 4);
    if (len && fwrite(data, 1, len, f) != len)
        return -1;
    if (len)
        crc = crc_update(crc, data, len);
    put32(b4, crc ^ 0xFFFFFFFFu);
    if (fwrite(b4, 1, 4, f) != 4)
        return -1;
    return 0;
}

int ts_write_png(const char *path, const uint16_t *fb, int w, int h)
{
    if (w <= 0 || h <= 0)
        return -1;
    crc_init();
    size_t stride = (size_t)w * 3 + 1;
    size_t rawlen = stride * (size_t)h;
    uint8_t *raw = malloc(rawlen);
    if (!raw)
        return -1;
    for (int y = 0; y < h; y++) {
        uint8_t *row = raw + (size_t)y * stride;
        row[0] = 0; /* filter: none */
        for (int x = 0; x < w; x++) {
            uint16_t v = fb[(size_t)y * (size_t)w + x];
            unsigned r = (v >> 11) & 0x1F, g = (v >> 5) & 0x3F, b = v & 0x1F;
            row[1 + x * 3 + 0] = (uint8_t)((r << 3) | (r >> 2));
            row[1 + x * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
            row[1 + x * 3 + 2] = (uint8_t)((b << 3) | (b >> 2));
        }
    }
    size_t maxblocks = rawlen / 65535 + 2;
    size_t zcap = 2 + rawlen + maxblocks * 5 + 4;
    uint8_t *z = malloc(zcap);
    if (!z) {
        free(raw);
        return -1;
    }
    size_t zn = 0;
    z[zn++] = 0x78;
    z[zn++] = 0x01;
    size_t off = 0;
    do {
        size_t chunk = rawlen - off;
        if (chunk > 65535)
            chunk = 65535;
        int final = (off + chunk >= rawlen);
        z[zn++] = final ? 0x01 : 0x00;
        uint16_t l = (uint16_t)chunk;
        z[zn++] = (uint8_t)(l & 0xFF);
        z[zn++] = (uint8_t)(l >> 8);
        uint16_t nl = (uint16_t)~l;
        z[zn++] = (uint8_t)(nl & 0xFF);
        z[zn++] = (uint8_t)(nl >> 8);
        memcpy(z + zn, raw + off, chunk);
        zn += chunk;
        off += chunk;
    } while (off < rawlen);
    put32(z + zn, adler32(raw, rawlen));
    zn += 4;
    free(raw);

    FILE *f = fopen(path, "wb");
    if (!f) {
        free(z);
        return -1;
    }
    static const uint8_t sig[8] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
    int rc = 0;
    uint8_t ihdr[13];
    put32(ihdr, (uint32_t)w);
    put32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 2;  /* colour type: truecolour RGB */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0;
    ihdr[12] = 0;
    if (fwrite(sig, 1, 8, f) != 8 || write_chunk(f, "IHDR", ihdr, 13) != 0 ||
        write_chunk(f, "IDAT", z, (uint32_t)zn) != 0 || write_chunk(f, "IEND", NULL, 0) != 0)
        rc = -1;
    if (fclose(f) != 0)
        rc = -1;
    free(z);
    return rc;
}
