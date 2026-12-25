/* ml/filmos/sx_io.c, the SX70 HS film OS's files on Magic Lantern's, with a folder as the card. Run in an
 * empty folder. Every read and write must go through memory from fio_malloc, as the camera wants it. */
#include "dryos.h"

#include <dirent.h>
#include <sys/stat.h>
#include <time.h>

struct fio_file { struct file_info i; };
struct fio_dirent { DIR *d; char dir[200]; };
static void *io[64];
static int nopen, fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)

static const char *local(const char *p) { CHECK(!strncmp(p, "B:/", 3)); return p[3] ? p + 3 : "."; }
static int is_io(const void *p) { for (int i = 0; i < 64; ++i) if (io[i] == p) return 1; return 0; }
struct fio_file *alloc_fio_file(void) { return calloc(1, sizeof(struct fio_file)); }
struct file_info convert_fio_file_info(struct fio_file *f) { return f->i; }
int FIO_FindNextEx(struct fio_dirent *d, struct fio_file *f) {
    struct dirent *e = readdir(d->d);
    struct stat st;
    char p[500];
    if (!e) return 1;
    snprintf(p, sizeof(p), "%s/%s", d->dir, e->d_name);
    memset(&f->i, 0, sizeof(f->i));
    snprintf(f->i.name, sizeof(f->i.name), "%.127s", e->d_name);
    if (!stat(p, &st)) {
        f->i.mode = S_ISDIR(st.st_mode) ? ATTR_DIRECTORY : 0;
        f->i.size = (uint32_t)st.st_size;
        f->i.timestamp = (uint64_t)st.st_mtime;
    }
    return 0;
}
struct fio_dirent *FIO_FindFirstEx(const char *dir, struct fio_file *f) {
    struct fio_dirent *d = calloc(1, sizeof(*d));
    snprintf(d->dir, sizeof(d->dir), "%s", local(dir));
    if (!(d->d = opendir(d->dir))) { free(d); return (struct fio_dirent *)1; }
    nopen++;
    FIO_FindNextEx(d, f);
    return d;
}
void FIO_FindClose(struct fio_dirent *d) { nopen--; closedir(d->d); free(d); }
static FILE *counted(FILE *f) { if (f) nopen++; return f; }
FILE *FIO_OpenFile(const char *p, unsigned m) { (void)m; return counted(fopen(local(p), "rb")); }
FILE *FIO_CreateFile(const char *p) { return counted(fopen(local(p), "wb")); }
FILE *FIO_CreateFileOrAppend(const char *p) { return counted(fopen(local(p), "ab")); }
void FIO_CloseFile(FILE *f) { nopen--; fclose(f); }
int FIO_ReadFile(FILE *f, void *p, size_t n) { CHECK(is_io(p)); return (int)fread(p, 1, n, f); }
int FIO_WriteFile(FILE *f, const void *p, size_t n) { CHECK(is_io(p)); return (int)fwrite(p, 1, n, f); }
int64_t FIO_SeekSkipFile(FILE *f, int64_t pos, int whence) { return fseek(f, (long)pos, whence) ? -1 : ftell(f); }
int FIO_GetFileSize(const char *p, uint32_t *size) {
    struct stat st;
    if (stat(local(p), &st) || S_ISDIR(st.st_mode)) return -1;
    *size = (uint32_t)st.st_size;
    return 0;
}
int FIO_CreateDirectory(const char *p) { return mkdir(local(p), 0777); }
void *fio_malloc(size_t n) { static int k; void *p = malloc(n); io[k++ & 63] = p; return p; }
int get_ms_clock(void) { return 5; }
void msleep(int ms) { (void)ms; }
void LoadCalendarFromRTC(struct tm *t) { memset(t, 0, sizeof(*t)); t->tm_year = 126; t->tm_mon = 11; t->tm_mday = 25; }

struct sx_file; struct sx_dir;
struct sx_tm { int sec, min, hour, mday, mon, year; };
struct sx_file *sx_fopen(const char *path, const char *mode);
int sx_fclose(struct sx_file *f), sx_fseek(struct sx_file *f, long off, int whence), sx_mkdir(const char *path), sx_closedir(struct sx_dir *d);
size_t sx_fread(void *p, size_t size, size_t n, struct sx_file *f);
char *sx_fgets(char *s, int n, struct sx_file *f), *sx_readdir(struct sx_dir *d);
int sx_open(const char *path, int flags, int mode), sx_write(int fd, const void *p, long n), sx_close(int fd), sx_stat(const char *path, unsigned long st[4]);
struct sx_dir *sx_opendir(const char *path);
struct sx_tm *sx_now(void), *sx_localtime(const unsigned long *t);

int main(void) {
    enum { N = 100003 };                /* some buffers and a bit */
    static uint8_t a[N], b[N];
    unsigned long st[4];
    char line[64];
    for (int i = 0; i < N; ++i) a[i] = (uint8_t)(i * 7 + (i >> 8));
    CHECK(sx_stat("A/MFILM", st) < 0);
    CHECK(sx_mkdir("A/MFILM") == 0 && sx_stat("A/MFILM", st) == 0 && st[0]);
    sx_mkdir("A/DCIM");
    sx_mkdir("A/DCIM/100CANON");
    int fd = sx_open("A/DCIM/100CANON/IMG_0001.CR3", 1 | 0x100 | 0x200, 0);
    CHECK(fd >= 0 && sx_write(fd, a, 5) == 5 && sx_write(fd, a + 5, N - 5) == N - 5 && sx_close(fd) == 0);
    CHECK(sx_stat("A/DCIM/100CANON/IMG_0001.CR3", st) == 0 && !st[0] && st[1] == N && st[3] > 1000000000ul);
    struct sx_file *f = sx_fopen("A/DCIM/100CANON/IMG_0001.CR3", "rb");
    CHECK(f && sx_fread(b, 1, N + 10 - 10, f) == N && !memcmp(a, b, N) && sx_fread(b, 1, 1, f) == 0);
    for (long at = 1; f && at < N - 40000; at = at * 3 + 11) {
        CHECK(sx_fseek(f, at, 0) == 0 && sx_fread(b, 1, 40000, f) == 40000 && !memcmp(a + at, b, 40000));
        CHECK(sx_fread(b, 4, 3, f) == 3 && !memcmp(a + at + 40000, b, 12));
    }
    if (f) sx_fclose(f);
    fd = sx_open("A/MFILM/T.TXT", 1 | 0x100, 0); sx_write(fd, "one\ntw", 6); sx_close(fd);
    fd = sx_open("A/MFILM/T.TXT", 1 | 0x100 | 8, 0); sx_write(fd, "o\nend", 5); sx_close(fd);
    f = sx_fopen("A/MFILM/T.TXT", "rb");
    CHECK(f && !strcmp(sx_fgets(line, 64, f), "one\n") && !strcmp(sx_fgets(line, 64, f), "two\n") && !strcmp(sx_fgets(line, 64, f), "end") && !sx_fgets(line, 64, f));
    if (f) sx_fclose(f);
    CHECK(!sx_fopen("A/NONE.TXT", "rb") && !sx_opendir("A/NONE"));
    int seen = 0;
    struct sx_dir *d = sx_opendir("A/");
    for (char *n; d && (n = sx_readdir(d));) seen += !strcmp(n, "DCIM") || !strcmp(n, "MFILM");
    if (d) sx_closedir(d);
    CHECK(seen == 2 && sx_now()->year == 126 && sx_now()->mday == 25);
    for (unsigned long t = 0; t < 4100000000ul; t += 7654321) {     /* against the PC's own calendar */
        time_t v = (time_t)t;
        struct tm *g = gmtime(&v);
        struct sx_tm *o = sx_localtime(&t);
        CHECK(g->tm_sec == o->sec && g->tm_min == o->min && g->tm_hour == o->hour && g->tm_mday == o->mday && g->tm_mon == o->mon && g->tm_year == o->year);
    }
    CHECK(nopen == 0);
    if (!fails) puts("sx_io: all checks passed");
    return fails != 0;
}
