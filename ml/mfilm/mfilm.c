/* M-Film for the PowerShot SX70 HS, as a Magic Lantern module.
 *
 * The develop itself is M-Film's own core (core/, the src/ folder of this repository). This file gives it
 * files and memory, finds the camera's CR3 files, and adds the menu.
 *
 * It never changes a RAW file, a camera setting or a property: the only files written are the prints in
 * B:/MFILM/ML and the log B:/MFILM/ML.LOG. */

#include <module.h>
#include <dryos.h>
#include <bmp.h>
#include <menu.h>
#include <config.h>

#include "mfilm_dev_s.h"
#include "mfilm_menu.h"

#define LUT_DIR   "B:/MFILM/LUT"
#define PRINT_DIR "B:/MFILM/ML"
#define LOG_PATH  "B:/MFILM/ML.LOG"
#define DCIM_DIR  "B:/DCIM"
#define IO_STEP   (32u * 1024u)
#define MAX_SHOTS 512

/* ---- what the core calls (shim/stdio.h, shim/stdlib.h, mfilm_io.h) ---- */

struct mfml_file { FILE *f; uint8_t *io; };     /* io: uncached, as Canon's file functions want it */

struct mfml_file *mfml_fopen(const char *path, const char *mode) {
    if (mode[0] != 'r') return NULL;
    struct mfml_file *h = malloc(sizeof(*h));
    if (!h) return NULL;
    h->io = fio_malloc(IO_STEP);
    h->f = h->io ? FIO_OpenFile(path, O_RDONLY | O_SYNC) : NULL;
    if (!h->f) {
        if (h->io) free(h->io);
        free(h);
        return NULL;
    }
    return h;
}

int mfml_fclose(struct mfml_file *h) {
    FIO_CloseFile(h->f);
    free(h->io);
    free(h);
    return 0;
}

size_t mfml_fread(void *p, size_t size, size_t n, struct mfml_file *h) {
    if (size == 0) return 0;
    size_t want = size * n, got = 0;
    while (got < want) {
        size_t step = want - got > IO_STEP ? IO_STEP : want - got;
        int r = FIO_ReadFile(h->f, h->io, step);
        if (r <= 0 || (size_t)r > step) break;
        memcpy((uint8_t *)p + got, h->io, r);
        got += r;
        if ((size_t)r < step) break;
    }
    return got / size;
}

size_t mfml_fwrite(const void *p, size_t size, size_t n, struct mfml_file *h) { return 0; }

int mfml_fseek(struct mfml_file *h, long off, int whence) {
    return FIO_SeekSkipFile(h->f, off, whence) == off ? 0 : -1;
}

void *mfml_malloc(size_t n) { return malloc(n); }
void mfml_free(void *p) { free(p); }
int mfml_rename(const char *from, const char *to) { return -1; }
int mfml_remove(const char *path) { return -1; }

int mf_write_file(const char *path, const void *data, size_t len) {
    uint8_t *io = fio_malloc(IO_STEP);
    if (!io) return 0;
    FILE *f = FIO_CreateFile(path);             /* makes the folder when it is missing */
    size_t off = 0;
    while (f && off < len) {
        size_t step = len - off > IO_STEP ? IO_STEP : len - off;
        memcpy(io, (const uint8_t *)data + off, step);
        if (FIO_WriteFile(f, io, step) != (int)step) break;
        off += step;
    }
    if (f) FIO_CloseFile(f);
    free(io);
    return f && off == len;
}

/* ---- photos on the card ---- */

typedef struct { uint16_t folder, number; char name[13]; } shot_t;

static int digits(const char *s, int n) {
    int v = 0;
    for (int i = 0; i < n; ++i) {
        if (s[i] < '0' || s[i] > '9') return -1;
        v = v * 10 + s[i] - '0';
    }
    return v;
}

/* Calls fn for every entry of a folder until it returns 0 */
static void each_entry(const char *dir, int (*fn)(const struct file_info *e, void *ctx), void *ctx) {
    struct fio_file *file = alloc_fio_file();
    if (!file) return;
    struct fio_dirent *d = FIO_FindFirstEx(dir, file);
    if (!IS_ERROR(d)) {
        do {
            struct file_info e = convert_fio_file_info(file);
            if (e.name[0] && e.name[0] != '.' && !fn(&e, ctx)) break;
        } while (FIO_FindNextEx(d, file) == 0);
        FIO_FindClose(d);
    }
    free(file);
}

typedef struct { shot_t *shots; int count, folder; char folders[32][9]; int folder_count; } scan_t;

static int add_folder(const struct file_info *e, void *ctx) {
    scan_t *s = ctx;
    if ((e->mode & ATTR_DIRECTORY) && strlen(e->name) == 8 && digits(e->name, 3) >= 100)
        memcpy(s->folders[s->folder_count++], e->name, 9);
    return s->folder_count < COUNT(s->folders);
}

static int add_shot(const struct file_info *e, void *ctx) {
    scan_t *s = ctx;
    if ((e->mode & ATTR_DIRECTORY) || strlen(e->name) != 12) return 1;
    const char *x = e->name + 8;
    const int number = digits(e->name + 4, 4);
    if (number < 0 || x[0] != '.' || (x[1] | 32) != 'c' || (x[2] | 32) != 'r' || x[3] != '3') return 1;
    shot_t *t = &s->shots[s->count++];
    t->folder = s->folder;
    t->number = number;
    memcpy(t->name, e->name, 13);
    return s->count < MAX_SHOTS;
}

/* The CR3 files of DCIM folder i, into s->shots */
static void scan_folder(scan_t *s, int i) {
    char dir[32];
    snprintf(dir, sizeof(dir), DCIM_DIR "/%s", s->folders[i]);
    s->count = 0;
    s->folder = digits(s->folders[i], 3);
    each_entry(dir, add_shot, s);
}

/* ---- develop ---- */

static CONFIG_INT("mfilm.film", film_index, 0);
static volatile int busy, stop;
static char status[64] = "";

static void say(const char *text) {
    bmp_printf(FONT(FONT_MED, COLOR_WHITE, COLOR_BLACK), 20, 20, "M-Film: %s          ", text);
}

static void on_progress(void *ctx, int step, int percent) {
    static int shown = -1;
    char line[64];
    if (percent == shown) return;
    shown = percent;
    snprintf(line, sizeof(line), "%s %d%%", (const char *)ctx, percent);
    say(line);
}

static int should_cancel(void *ctx) { return stop; }

static void log_result(const char *name, const mf_dev_result_t *r, int ms) {
    char line[160];
    int n = snprintf(line, sizeof(line), "%s %s %s %d ms, %d KB, black %d/16, ev %d/65536, look %d\n", name,
                     MF_FILMS[film_index].name, mf_err_code(r->err), ms, (int)(r->peak_ram_bytes / 1024),
                     r->black_q4, (int)r->ev_q16, r->lut_loaded);
    uint8_t *io = fio_malloc(sizeof(line));
    if (!io) return;
    memcpy(io, line, sizeof(line));
    FILE *f = FIO_CreateFileOrAppend(LOG_PATH);
    if (f) {
        FIO_WriteFile(f, io, MIN(n, (int)sizeof(line) - 1));
        FIO_CloseFile(f);
    }
    free(io);
}

static mf_err_t develop(const char *dir, const shot_t *t, uint8_t *jpg) {
    char raw[48], out[48], lut[48];
    const mf_film_t *film = &MF_FILMS[film_index];
    uint32_t size;
    snprintf(raw, sizeof(raw), DCIM_DIR "/%s/%s", dir, t->name);
    snprintf(out, sizeof(out), PRINT_DIR "/%03d_%04d.JPG", t->folder, t->number);
    snprintf(lut, sizeof(lut), LUT_DIR "/LOOK%02d.LUT", film->lut_index);

    mf_mem_tracker_t mem;
    mf_dev_request_t q;
    mf_mem_init(&mem, MF_RAM_MODE_B_WORK);
    memset(&q, 0, sizeof(q));
    q.cr2_path = raw;
    q.out_jpg_path = out;
    q.requested_size = MF_SIZE_S;
    /* Memory is not measured here: the buffers come from Magic Lantern's allocator, and a develop that
     * cannot get one ends with E-MEM. The figures below only select the full-size mode. */
    q.free_ram_bytes = q.sys_free_bytes = 4u * 1024u * 1024u;
    q.max_block_bytes = 1024u * 1024u;
    q.free_card_kb = 1u << 20;
    q.battery_pct = -1;
    q.lut_path = FIO_GetFileSize(lut, &size) == 0 ? lut : NULL;
    q.film_ev_q16 = film->ev_q16;
    q.film_slide = film->slide;
    q.jpg_ram = jpg;
    q.jpg_ram_cap = MF_JPG_RAM_BYTES;
    q.cb_ctx = (void *)t->name;
    q.on_progress = on_progress;
    q.should_cancel = should_cancel;

    int t0 = get_ms_clock();
    mf_dev_result_t r = mf_dev_s_run(&q, &mem);
    if (!r.canceled) log_result(t->name, &r, get_ms_clock() - t0);
    return r.err;
}

/* all: every photo without a print. Otherwise the newest photo, again if it has one. */
static void develop_task(int all) {
    if (busy) return;
    busy = 1;
    stop = 0;
    int done = 0, failed = 0;
    mf_err_t last = MF_ERR_NONE;
    scan_t *s = malloc(sizeof(*s));
    shot_t *shots = malloc(MAX_SHOTS * sizeof(*shots));
    uint8_t *jpg = malloc(MF_JPG_RAM_BYTES);
    if (!s || !shots || !jpg) {
        snprintf(status, sizeof(status), "not enough memory");
        goto end;
    }
    msleep(500);                                /* let the menu close */
    memset(s, 0, sizeof(*s));
    s->shots = shots;
    each_entry(DCIM_DIR, add_folder, s);

    if (!all) {
        int best = -1;
        shot_t newest;
        for (int i = 0; i < s->folder_count; ++i) {
            scan_folder(s, i);
            for (int k = 0; k < s->count; ++k)
                if (best < 0 || shots[k].folder > newest.folder ||
                    (shots[k].folder == newest.folder && shots[k].number > newest.number)) {
                    newest = shots[k];
                    best = i;
                }
        }
        if (best >= 0) {
            last = develop(s->folders[best], &newest, jpg);
            if (last == MF_ERR_NONE) done++; else failed++;
        }
    }
    for (int i = 0; all && i < s->folder_count && !stop; ++i) {
        scan_folder(s, i);
        for (int k = 0; k < s->count && !stop; ++k) {
            char out[48];
            uint32_t size;
            snprintf(out, sizeof(out), PRINT_DIR "/%03d_%04d.JPG", shots[k].folder, shots[k].number);
            if (FIO_GetFileSize(out, &size) == 0) continue;
            mf_err_t e = develop(s->folders[i], &shots[k], jpg);
            if (e == MF_ERR_NONE) done++;
            else if (!stop) { failed++; last = e; }
        }
    }
    if (failed) snprintf(status, sizeof(status), "%d developed, %d failed (%s)", done, failed, mf_err_code(last));
    else if (stop) snprintf(status, sizeof(status), "stopped, %d developed", done);
    else if (!done) snprintf(status, sizeof(status), all ? "nothing new to develop" : "no CR3 photo found");
    else snprintf(status, sizeof(status), "%d developed", done);
end:
    if (jpg) free(jpg);
    if (shots) free(shots);
    if (s) free(s);
    say(status);
    busy = 0;
}

static void develop_newest() { develop_task(0); }
static void develop_new() { develop_task(1); }

/* ---- menu ---- */

static MENU_UPDATE_FUNC(film_update) { MENU_SET_VALUE("%s", MF_FILMS[film_index].name); }
static MENU_UPDATE_FUNC(status_update) { MENU_SET_VALUE("%s", busy ? "working" : status); }
static MENU_SELECT_FUNC(stop_select) { stop = 1; }

static struct menu_entry mfilm_menu[] = {
    {
        .name = "M-Film",
        .select = menu_open_submenu,
        .update = status_update,
        .help = "Develop RAW photos with a film look.",
        .children = (struct menu_entry[]) {
            {
                .name = "Film",
                .priv = &film_index,
                .max = MF_FILM_COUNT - 1,
                .update = film_update,
                .help = "The film look for the next prints.",
            },
            {
                .name = "Develop newest photo",
                .select = run_in_separate_task,
                .priv = develop_newest,
                .help = "Makes the print again if there is one.",
            },
            {
                .name = "Develop all new photos",
                .select = run_in_separate_task,
                .priv = develop_new,
                .help = "Every CR3 without a print in MFILM/ML.",
            },
            {
                .name = "Stop",
                .select = stop_select,
                .help = "Stops the develop that is running.",
            },
            MENU_EOL,
        },
    },
};

static unsigned int mfilm_init() {
    if (film_index < 0 || film_index >= MF_FILM_COUNT) film_index = 0;
    menu_add("Shoot", mfilm_menu, COUNT(mfilm_menu));
    return 0;
}

static unsigned int mfilm_deinit() { return 0; }

MODULE_INFO_START()
    MODULE_INIT(mfilm_init)
    MODULE_DEINIT(mfilm_deinit)
MODULE_INFO_END()

MODULE_CONFIGS_START()
    MODULE_CONFIG(film_index)
MODULE_CONFIGS_END()
