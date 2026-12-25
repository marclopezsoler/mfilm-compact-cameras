/* The film OS's screen on a PowerShot with a palette screen (SX200 IS): 720 x 480 palette indices go
 * straight into Canon's 720 x 240 bitmap, two rows into one. The colours are the film OS's own while it is
 * open. Nothing is kept of what is on the screen: there is no memory for it. */
#include "string.h"

#include "fos.h"
#include "fos_dev.h"
#include "fos_touch.h"
#include "mf_core.h"
#include "cf_cam.h"

#define ROWS (FOS_H / 2)
#define CHECKS 48                       /* pixels looked at to see whether Canon has drawn over ours */

static uint32_t rgb[256];               /* the colours, before any fade */
static uint32_t shown[256];             /* as the camera has them: 0x03YYUUVV */
static uint8_t mixed[256][256];         /* the colour nearest to the middle of two, once it was asked for; 0: not yet */
static uint8_t line[FOS_W], held[FOS_W];
static int held_y = -1, new_colours, last_colours, dimmed;
static struct { int at; uint8_t ix; } check[CHECKS];
static int next_check, check_at;

int mf_screen_init(void) { return cf_screen_open(); }
int mf_screen_ready(void) { return 1; }
int mf_screen_is_sharp(void) { return 1; }
int mf_screen_sharp(int on) { return 1; }
void mf_screen_log(void) {}
void mf_screen_dirty(int y0, int y1) {}

static uint8_t nearest(int r, int g, int b) {
    int best = 0x7FFFFFFF, at = 1;
    for (int i = 1; i < 255; ++i) {
        int dr = r - (int)(rgb[i] >> 16 & 255), dg = g - (int)(rgb[i] >> 8 & 255), db = b - (int)(rgb[i] & 255);
        int d = 2 * dr * dr + 4 * dg * dg + db * db;
        if (d < best) {
            best = d;
            at = i;
            if (!d) break;
        }
    }
    return (uint8_t)at;
}

static uint8_t mix(uint8_t a, uint8_t b) {
    if (a == b) return a;
    if (a == IX_CLEAR || b == IX_CLEAR) return a | b;
    if (!mixed[a][b]) {
        uint32_t p = rgb[a], q = rgb[b];
        mixed[a][b] = mixed[b][a] = nearest((int)((p >> 16 & 255) + (q >> 16 & 255)) / 2, (int)((p >> 8 & 255) + (q >> 8 & 255)) / 2,
                                            (int)((p & 255) + (q & 255)) / 2);
    }
    return mixed[a][b];
}

static void row_out(int y, const uint8_t *a, const uint8_t *b) {
    if (!cf_drawing()) return;
    if (b) {
        for (int x = 0; x < FOS_W; ++x) line[x] = mix(a[x], b[x]);
        a = line;
    }
    cf_screen_row(y / 2, a);
    /* a few pixels here and there, to be looked at again later */
    if ((y / 2) % 5 == 2) {
        int x = (y * 97 + 31) % FOS_W, k = (y / 2 / 5) % CHECKS;
        check[k].at = y / 2 * FOS_W + x;
        check[k].ix = a[x];
    }
}

void fos_port_present(const uint8_t *rows, int pitch, int y0, int y1) {
    for (int y = y0; y < y1; ++y) {
        const uint8_t *r = rows + (y - y0) * pitch;
        if (y & 1) {                    /* a row by itself: the one above came just before */
            row_out(y, r, held_y == y - 1 ? held : NULL);
        } else if (y + 1 < y1) {
            row_out(y, r, r + pitch);
            ++y;
        } else {
            memcpy(held, r, FOS_W);
            held_y = y;
            return;
        }
    }
    held_y = -1;
}

void fos_port_tiles(const struct fos_tile *t, int n) {}         /* the look that has them is not offered here */

void mf_screen_flush(void) {
    int now = fos_port_ms();
    if (!cf_drawing()) return;
    /* Canon takes new colours with a refresh of its screen: not more than some a second in a fade */
    if (new_colours && (new_colours > 1 || now - last_colours >= 60)) {
        new_colours = 0;
        last_colours = now;
        cf_screen_colours(shown);
        next_check = now + 30;
    }
    if (now - next_check < 0) return;
    next_check = now + 250;
    int wrong = !cf_screen_colours_ok(shown);
    if (wrong) new_colours = 2;
    for (int i = 0; i < 12 && !wrong; ++i, check_at = (check_at + 1) % CHECKS)
        wrong = check[check_at].ix && cf_screen_at(check[check_at].at % FOS_W, check[check_at].at / FOS_W) != check[check_at].ix;
    if (wrong) fos_ui_overdrawn(0, FOS_H);
}

void mf_screen_clear(void) {
    memset(line, IX_CLEAR, FOS_W);
    memset(check, 0, sizeof(check));
    held_y = -1;
    if (cf_drawing())
        for (int y = 0; y < ROWS; ++y) cf_screen_row(y, line);
}

/* ---- colours ---- */

static uint8_t photo[FOS_PRINT_COLOURS][3];
static int photo_n, photo_k;

/* the camera's palette: 2 bits of cover, then Y, U, V (JPEG's), U and V with a sign */
static uint32_t yuv(uint32_t c) {
    int r = (int)(c >> 16 & 255), g = (int)(c >> 8 & 255), b = (int)(c & 255);
    int y = (19595 * r + 38470 * g + 7471 * b + 32768) >> 16;
    int u = (-11059 * r - 21709 * g + 32768 * b + 32768) >> 16, v = (32768 * r - 27439 * g - 5329 * b + 32768) >> 16;
    u = u > 127 ? 127 : u;
    v = v > 127 ? 127 : v;
    return 0x03000000u | (uint32_t)y << 16 | (uint32_t)(u & 255) << 8 | (uint32_t)(v & 255);
}

static void put(int i, uint32_t c, int k) {
    int sat = fos_port_get(FS_SCR_SAT), warm = fos_port_get(FS_SCR_WARM), bright = fos_port_get(FS_SCR_BRIGHT);
    c = (c >> 16 & 255) * k >> 8 << 16 | (c >> 8 & 255) * k >> 8 << 8 | (c & 255) * k >> 8;
    if (sat || warm || bright) c = fos_screen_rgb(fos_screen_yuv_rgb(c, 235, 0, sat, warm, bright), 235);
    shown[i] = yuv(c);
}

static void colours(const uint32_t *c, int k) {
    if (memcmp(rgb, c, sizeof(rgb)) != 0) {
        memcpy(rgb, c, sizeof(rgb));
        memset(mixed, 0, sizeof(mixed));
        new_colours = 2;
    } else if (!new_colours) new_colours = 1;
    for (int i = 1; i < 256; ++i) put(i, c[i], dimmed ? k / 5 : k);
}

void fos_port_palette(void) {
    static uint32_t c[256];
    photo_n = 0;
    for (int i = 1; i < 256; ++i) c[i] = fos_pal[i] & 0xFFFFFF;
    colours(c, 256);
}

void fos_port_photo(const uint8_t (*pal)[3], int n, int k) {
    static uint32_t c[256];
    if (n > FOS_PRINT_COLOURS) n = FOS_PRINT_COLOURS;
    if ((const void *)pal != (const void *)photo) memcpy(photo, pal, (long)n * 3);
    photo_n = n;
    photo_k = k;
    for (int i = 1; i < 256; ++i) {
        static const uint8_t black[3];
        const uint8_t *p = i <= n ? photo[i - 1] : i >= FOS_FIXED_BASE && i < FOS_FIXED_BASE + FOS_FIXED_N ? fos_fixed_rgb[i - FOS_FIXED_BASE] : black;
        c[i] = (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
    }
    colours(c, k);
}

void mf_screen_dim(int on) {
    if (on == dimmed) return;
    dimmed = on;
    if (photo_n) fos_port_photo((const uint8_t (*)[3])photo, photo_n, photo_k);
    else fos_port_palette();
}
