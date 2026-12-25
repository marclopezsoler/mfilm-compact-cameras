/* The film OS on the PowerShot SX70 HS: keys, screen, opening and closing. Files, settings and rolls are
 * the G7 X Mark II's (chdk/core/mf_port.c, mf_rolls.c), on shim/sx_io.h.
 *
 * Wireless opens M-Film while shooting; a half press of the shutter leaves it at once. Closed, every key is
 * Canon's. There is no viewfinder overlay: frames are counted when M-Film is opened. */
#include "platform.h"
#include "string.h"

#include "fos.h"
#include "fos_dev.h"
#include "fos_touch.h"
#include "mf_core.h"
#include "sx_ml.h"

#ifndef IDLE_CLOSE_MS
#define IDLE_CLOSE_MS (3 * 60 * 1000)
#endif
#define LOG_PATH "A/MFILM/MFILM.LOG"

#ifndef MF_SX200
/* the film OS asks for it, and Magic Lantern has powf only (built with -fno-builtin-powf, or this calls itself) */
extern float powf(float x, float y);
float exp2f(float x) { return powf(2.0f, x); }
#endif

/* ---- the log ---- */

int mf_log_on = 1;

void mf_time_text(char *buf, int size, unsigned long t) {
    struct tm *m = t ? localtime(&t) : get_localtime();
    mf_snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d", m->tm_year + 1900, m->tm_mon + 1, m->tm_mday, m->tm_hour, m->tm_min, m->tm_sec);
}

void mf_log(const char *fmt, ...) {
    char line[320];
    va_list ap;
    if (!mf_log_on) return;
    mf_time_text(line, sizeof(line), 0);
    line[19] = ' ';
    va_start(ap, fmt);
    int n = 20 + mf_vsnprintf(line + 20, sizeof(line) - 21, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof(line) - 2) n = sizeof(line) - 2;
    line[n++] = '\n';
    int fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0777);
    if (fd < 0) return;
    write(fd, line, n);
    close(fd);
}

/* ---- keys: Canon's GUI task writes the queue, ours reads it ---- */

#define KEY_QUEUE 64
static volatile int k_ready, k_open, k_screen;
static volatile uint16_t k_queue[KEY_QUEUE];
static volatile unsigned k_in, k_out;
static int last_key, want_menu;
volatile int mf_busy;

int sx_key(int code) {
    static const uint8_t to[] = { FK_LEFT, FK_RIGHT, FK_UP, FK_DOWN, FK_WHEEL_L, FK_WHEEL_R, FK_SET, FK_MENU, FK_INFO, FK_PLAY, FK_HOME };
    if (!k_ready) return 0;
    if (!k_open) {
        if (code != SX_WIRELESS) return 0;
        k_screen = FOS_OPEN_HOME;
        k_open = 1;
        return 1;
    }
    if (k_in - k_out < KEY_QUEUE) {
        k_queue[k_in % KEY_QUEUE] = to[code & 0xFF] | (code & SX_ARROW_UP ? FK_RELEASE : 0);
        k_in = k_in + 1;
    }
    return 1;
}

void sx_open_from_menu(void) {
    if (!k_ready) return;
    k_screen = FOS_OPEN_HOME;
    k_open = 1;
}

int mf_next_key(void) {
    if (k_in == k_out) return FK_NONE;
    int key = k_queue[k_out % KEY_QUEUE];
    k_out = k_out + 1;
    last_key = (int)get_tick_count();
    return key;
}

int mf_next_touch(struct fos_touch *t) { return 0; }

int mf_must_leave(void) {
    static int next;
    int now = (int)get_tick_count();
    if (mf_busy) last_key = now;
    if (now - next > 0) {
        next = now + 1000;
        sx_awake();
    }
    if (sx_half_shutter()) k_open = 0;
    return !k_open || now - last_key > IDLE_CLOSE_MS;
}

/* ---- the camera ---- */

#ifndef MF_SX200                        /* CHDK has these */
unsigned long get_batt_perc(void) { return sx_battery(); }
long get_exposure_counter(void) { return 0; }       /* not read: mf_rolls_sync looks at the card */
#endif
int mf_av96(void) { return 0; }                     /* not read from this camera yet */
void mf_after_canon_menu(void) { want_menu = 1; }
void mf_after_apply(void) {}

#ifndef MF_SX200                        /* that one's: chdk/filmos/cf_screen.c */
/* ---- the screen: 720 x 480 palette indices into Magic Lantern's 32-bit layer ---- */

unsigned char *mf_shadow;
static uint32_t lut[256];                           /* 0: Canon's picture shows through */
static int dirty0 = FOS_H, dirty1, dimmed;
static struct fos_tile tiles[FOS_TILES];
static int ntiles;

int mf_screen_init(void) {
    mf_shadow = malloc(FOS_W * FOS_H);
    if (mf_shadow) memset(mf_shadow, IX_CLEAR, FOS_W * FOS_H);
    return mf_shadow != 0;
}
int mf_screen_ready(void) { return sx_layer() != 0; }
int mf_screen_is_sharp(void) { return 1; }
int mf_screen_sharp(int on) { return 1; }
void mf_screen_log(void) {}

void mf_screen_dirty(int y0, int y1) {
    if (y0 < dirty0) dirty0 = y0 < 0 ? 0 : y0;
    if (y1 > dirty1) dirty1 = y1 > FOS_H ? FOS_H : y1;
}

void fos_port_present(const uint8_t *rows, int pitch, int y0, int y1) {
    for (int y = y0; y < y1; ++y) memcpy(mf_shadow + y * FOS_W, rows + (y - y0) * pitch, FOS_W);
    mf_screen_dirty(y0, y1);
}

void fos_port_tiles(const struct fos_tile *t, int n) {
    ntiles = n > FOS_TILES ? FOS_TILES : n;
    memcpy(tiles, t, ntiles * sizeof(*t));
}

static uint32_t from565(uint32_t c) {
    c = (c & 0xF800u) << 8 | (c & 0x7E0u) << 5 | (c & 0x1Fu) << 3;
    return 0xFF000000u | c | (c >> 5 & 0x070007u) | (c >> 6 & 0x0300u);
}

void mf_screen_flush(void) {
    uint32_t *layer = sx_layer();
    if (!layer || !mf_shadow || dirty1 <= dirty0) return;
    for (int y = dirty0; y < dirty1; ++y) {
        const uint8_t *s = mf_shadow + y * FOS_W;
        uint32_t *d = layer + y * SX_PITCH;
        for (int x = 0; x < FOS_W; ++x) d[x] = lut[s[x]];
        for (int i = 0; i < ntiles; ++i) {
            const struct fos_tile *t = &tiles[i];
            if (y < t->y || y >= t->y + t->h) continue;
            const uint16_t *p = t->px + (y - t->y) * t->w - t->x;
            int x1 = t->x + t->w > FOS_W ? FOS_W : t->x + t->w;
            for (int x = t->x < 0 ? 0 : t->x; x < x1; ++x)
                if (s[x] == IX_TILE) d[x] = from565(p[x]);
        }
    }
    dirty0 = FOS_H;
    dirty1 = 0;
    sx_layer_show();
}

void mf_screen_clear(void) {
    memset(mf_shadow, IX_CLEAR, FOS_W * FOS_H);
    dirty0 = FOS_H;
    dirty1 = 0;
    ntiles = 0;
    sx_layer_wipe();
}

static void put(int i, uint32_t rgb) {
    int sat = fos_port_get(FS_SCR_SAT), warm = fos_port_get(FS_SCR_WARM), bright = fos_port_get(FS_SCR_BRIGHT);
    if (sat || warm || bright) rgb = fos_screen_rgb(fos_screen_yuv_rgb(rgb, 235, 0, sat, warm, bright), 235);
    if (dimmed) rgb = (rgb >> 16 & 0xFF) / 5 << 16 | (rgb >> 8 & 0xFF) / 5 << 8 | (rgb & 0xFF) / 5;
    lut[i] = 0xFF000000u | (rgb & 0xFFFFFFu);
}

static uint8_t photo[FOS_PRINT_COLOURS][3];
static int photo_n, photo_k;                        /* photo_n 0: the film OS's own colours */

void fos_port_palette(void) {
    photo_n = 0;
    for (int i = 1; i < 256; ++i) put(i, fos_pal[i]);
    mf_screen_dirty(0, FOS_H);
}

void fos_port_photo(const uint8_t (*pal)[3], int n, int k) {
    if (n > FOS_PRINT_COLOURS) n = FOS_PRINT_COLOURS;
    if ((const void *)pal != (const void *)photo) memcpy(photo, pal, n * 3);
    photo_n = n;
    photo_k = k;
    for (int i = 1; i < 256; ++i) {
        static const uint8_t black[3];
        const uint8_t *c = i <= n ? photo[i - 1] : i >= FOS_FIXED_BASE && i < FOS_FIXED_BASE + FOS_FIXED_N ? fos_fixed_rgb[i - FOS_FIXED_BASE] : black;
        put(i, (uint32_t)(c[0] * k >> 8) << 16 | (uint32_t)(c[1] * k >> 8) << 8 | (uint32_t)(c[2] * k >> 8));
    }
    mf_screen_dirty(0, FOS_H);
}

void mf_screen_dim(int on) {
    if (on == dimmed) return;
    dimmed = on;
    if (photo_n) fos_port_photo((const uint8_t (*)[3])photo, photo_n, photo_k);
    else fos_port_palette();
}

#endif /* MF_SX200 */

/* ---- the task ---- */

static int start(void) {
    int size;
    mf_card_init();
    mf_log("START M-Film %s, core %s, %s", fos_port_version(), MF_GIT_HASH, fos_port_model());
    mf_settings_load();
    mf_lab_init();
    if (!mf_screen_init()) return 0;
    fos_ui_init();
    uint8_t *p = mf_read_whole("A/MFILM/DATA/" FOS_FONT_FILE, &size);
    if (!p || !fos_fonts_load(p, size)) {
        mf_log("no usable A/MFILM/DATA/" FOS_FONT_FILE ": M-Film stays off. Copy the whole MFILM folder.");
        return 0;
    }
    fos_port_palette();
    fos_ui_lang();
    p = mf_read_whole("A/MFILM/DATA/" FOS_FILM_FILE, &size);
    if (!p || !fos_films_load(p, size)) mf_log("no usable A/MFILM/DATA/" FOS_FILM_FILE ": the built-in films only");
    mf_rolls_init();
    return 1;
}

#ifdef MF_SX200
/* CHDK's module: started when it is opened, and gone from memory when this returns */
int sx_run(void) {
    if (!start()) return 0;
    k_ready = k_open = 1;
    mf_screen_clear();
    mf_rolls_sync();
    mf_mem_log("at the start");
    last_key = (int)get_tick_count();
    fos_ui_run(fos_port_get(FS_BOOTANIM) ? FOS_OPEN_BOOT : FOS_OPEN_HOME);
    k_ready = k_open = 0;
    mf_busy = 0;
    mf_screen_clear();
    mf_settings_save();
    mf_stat_log();
    mf_log("CLOSED");
    return 1;
}
void sx_leave(void) { k_open = 0; }
#endif

void sx_task(void) {
    static int booted;
    while (!mf_screen_ready()) msleep(200);
    if (!start()) for (;;) msleep(10000);
    mf_log("READY");
    k_ready = 1;
    for (;;) {
        msleep(50);
        if (!k_open) continue;
        int screen = k_screen, t0 = (int)get_tick_count();
        mf_screen_clear();
        mf_rolls_sync();
        if (!booted && fos_port_get(FS_BOOTANIM)) screen = FOS_OPEN_BOOT;
        booted = 1;
        want_menu = 0;
        last_key = (int)get_tick_count();
        fos_ui_run(screen);
        k_open = 0;
        k_out = k_in;
        mf_busy = 0;
        mf_screen_dim(0);
        mf_screen_clear();
        mf_settings_save();
        mf_log("film os: closed after %d ms", (int)get_tick_count() - t0);
        mf_stat_log();
        if (want_menu) sx_canon_menu();
    }
}
