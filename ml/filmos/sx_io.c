/* Magic Lantern's files, memory and clock behind shim/sx_io.h. Built against Magic Lantern's headers, so
 * it names the types itself: struct layouts here are those of shim/sx_io.h. */
#include <dryos.h>
#include <fio-ml.h>
#include <mem.h>
#include <timer.h>
#include <string.h>

#include "sx_ml.h"

#define IO_STEP (32 * 1024)
#define MAX_OUT 4

static const char *card_path(const char *p, char *buf, int size) {
    if (p[0] == 'A' && p[1] == '/') p += 2;
    snprintf(buf, size, "B:/%s", p);
    return buf;
}

void *sx_malloc(size_t n) { return malloc(n); }
void sx_free(void *p) { if (p) free(p); }
long get_tick_count(void) { return get_ms_clock(); }
void sx_msleep(int ms) { msleep(ms); }

/* ---- reading ---- */

struct sx_file { FILE *f; uint8_t *io; int at, have; };

struct sx_file *sx_fopen(const char *path, const char *mode) {
    char b[128];
    if (mode[0] != 'r') return NULL;
    struct sx_file *h = malloc(sizeof(*h));
    if (!h) return NULL;
    memset(h, 0, sizeof(*h));
    h->io = fio_malloc(IO_STEP);
    h->f = h->io ? FIO_OpenFile(card_path(path, b, sizeof(b)), O_RDONLY | O_SYNC) : NULL;
    if (h->f) return h;
    if (h->io) free(h->io);
    free(h);
    return NULL;
}

int sx_fclose(struct sx_file *h) {
    FIO_CloseFile(h->f);
    free(h->io);
    free(h);
    return 0;
}

size_t sx_fread(void *p, size_t size, size_t n, struct sx_file *h) {
    size_t want = size * n, got = 0;
    while (got < want) {
        if (h->at == h->have) {
            int r = FIO_ReadFile(h->f, h->io, IO_STEP);
            h->at = 0;
            h->have = r > 0 && r <= IO_STEP ? r : 0;
            if (!h->have) break;
        }
        size_t k = MIN(want - got, (size_t)(h->have - h->at));
        memcpy((uint8_t *)p + got, h->io + h->at, k);
        h->at += k;
        got += k;
    }
    return size ? got / size : 0;
}

int sx_fseek(struct sx_file *h, long off, int whence) {
    h->at = h->have = 0;
    return whence == 0 && FIO_SeekSkipFile(h->f, off, 0) == off ? 0 : -1;
}

char *sx_fgets(char *s, int n, struct sx_file *h) {
    int i = 0;
    while (i < n - 1 && sx_fread(s + i, 1, 1, h) == 1)
        if (s[i++] == '\n') break;
    s[i] = 0;
    return i ? s : NULL;
}

/* ---- writing ---- */

static struct { FILE *f; int used; uint8_t *io; } out[MAX_OUT];

int sx_open(const char *path, int flags, int mode) {
    char b[128];
    int i = 0;
    while (i < MAX_OUT && out[i].used) i++;
    if (i == MAX_OUT || !(out[i].io = fio_malloc(IO_STEP))) return -1;
    card_path(path, b, sizeof(b));
    out[i].f = flags & 8 ? FIO_CreateFileOrAppend(b) : FIO_CreateFile(b);
    if (!out[i].f) { free(out[i].io); return -1; }
    out[i].used = 1;
    return i;
}

int sx_write(int fd, const void *p, long n) {
    long done = 0;
    while (done < n) {
        int k = MIN(n - done, IO_STEP);
        memcpy(out[fd].io, (const uint8_t *)p + done, k);
        if (FIO_WriteFile(out[fd].f, out[fd].io, k) != k) return -1;
        done += k;
    }
    return done;
}

int sx_close(int fd) {
    FIO_CloseFile(out[fd].f);
    free(out[fd].io);
    out[fd].used = 0;
    return 0;
}

int sx_mkdir(const char *path) {
    char b[128];
    return FIO_CreateDirectory(card_path(path, b, sizeof(b)));
}

/* ---- folders ---- */

struct sx_dir { struct fio_dirent *d; struct fio_file *file; int first; struct file_info e; char name[128]; };

struct sx_dir *sx_opendir(const char *path) {
    char b[128];
    struct sx_dir *d = malloc(sizeof(*d));
    if (!d) return NULL;
    memset(d, 0, sizeof(*d));
    d->file = alloc_fio_file();
    d->d = d->file ? FIO_FindFirstEx(card_path(path, b, sizeof(b)), d->file) : NULL;
    if (!d->file || IS_ERROR(d->d)) {
        if (d->file) free(d->file);
        free(d);
        return NULL;
    }
    d->first = 1;
    return d;
}

/* struct dirent is a name and nothing else */
char *sx_readdir(struct sx_dir *d) {
    for (;;) {
        if (!d->first && FIO_FindNextEx(d->d, d->file) != 0) return NULL;
        d->first = 0;
        d->e = convert_fio_file_info(d->file);
        if (!d->e.name[0]) continue;
        snprintf(d->name, sizeof(d->name), "%s", d->e.name);
        return d->name;
    }
}

int sx_closedir(struct sx_dir *d) {
    FIO_FindClose(d->d);
    free(d->file);
    free(d);
    return 0;
}

/* A folder is one that can be listed, or that its parent says is one. The time is looked up in the parent
 * folder, for pictures only: nothing else asks for it. */
int sx_stat(const char *path, unsigned long st[4]) {
    char b[128], dir[128];
    uint32_t size = 0;
    memset(st, 0, 4 * sizeof(st[0]));
    if (FIO_GetFileSize(card_path(path, b, sizeof(b)), &size) == 0 && size) {
        st[1] = size;
        if (strncmp(path, "A/DCIM/", 7) != 0) return 0;
    }
    snprintf(dir, sizeof(dir), "%s", path);
    char *slash = strrchr(dir, '/');
    if (!slash) return -1;
    *slash = 0;
    struct sx_dir *d = sx_opendir(slash == dir + 1 ? "A/" : dir);
    int found = -1;
    while (d && found && sx_readdir(d))
        if (!strcmp(d->name, slash + 1)) {
            st[0] = d->e.mode & ATTR_DIRECTORY;
            st[1] = d->e.size;
            st[2] = st[3] = (unsigned long)d->e.timestamp;
            found = 0;
        }
    if (d) sx_closedir(d);
    return found;
}

/* ---- the clock ---- */

struct sx_tm { int sec, min, hour, mday, mon, year; };

struct sx_tm *sx_now(void) {
    static struct sx_tm o;
    struct tm t;
    LoadCalendarFromRTC(&t);
    o = (struct sx_tm){ t.tm_sec, t.tm_min, t.tm_hour, t.tm_mday, t.tm_mon, t.tm_year };
    return &o;
}

/* seconds since 1970, in the camera's own time */
struct sx_tm *sx_localtime(const unsigned long *p) {
    static struct sx_tm o;
    unsigned long t = *p, days = t / 86400, s = t % 86400;
    unsigned long z = days + 719468, era = z / 146097, doe = z - era * 146097;
    unsigned long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned long mp = (5 * doy + 2) / 153, m = mp < 10 ? mp + 3 : mp - 9;
    o = (struct sx_tm){ s % 60, s / 60 % 60, s / 3600, doy - (153 * mp + 2) / 5 + 1, m - 1, yoe + era * 400 + (m <= 2) - 1900 };
    return &o;
}
