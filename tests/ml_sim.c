/* The Magic Lantern module (ml/mfilm/mfilm.c) on a PC: its own code, a pretend camera around it.
 *
 *   cd CARD && ml_sim FILM_INDEX newest|all [free KB]
 *
 * CARD holds DCIM/100CANON/IMG_0001.CR3 ... and MFILM/LUT. Every read and write goes through a buffer the
 * module got from fio_malloc, as the camera requires, and nothing may be written outside MFILM/. */
#include "dryos.h"

#include <assert.h>
#include <dirent.h>
#include <stdarg.h>
#include <sys/stat.h>

extern unsigned (*const ml_init)(void);
extern int *const ml_config;

struct fio_file { struct file_info i; };
struct fio_dirent { DIR *d; char dir[200]; };
static struct menu_entry *g_menu;
static void *g_io[16];
static int g_open;

static const char *local(const char *p) { assert(!strncmp(p, "B:/", 3)); return p + 3; }
static int is_io(const void *p) { for (int i = 0; i < 16; ++i) if (g_io[i] == p) return 1; return 0; }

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
    f->i.mode = stat(p, &st) == 0 && S_ISDIR(st.st_mode) ? ATTR_DIRECTORY : 0;
    return 0;
}
struct fio_dirent *FIO_FindFirstEx(const char *dir, struct fio_file *f) {
    struct fio_dirent *d = calloc(1, sizeof(*d));
    snprintf(d->dir, sizeof(d->dir), "%s", local(dir));
    d->d = opendir(d->dir);
    if (!d->d || FIO_FindNextEx(d, f)) { if (d->d) closedir(d->d); free(d); return (struct fio_dirent *)1; }
    return d;
}
void FIO_FindClose(struct fio_dirent *d) { closedir(d->d); free(d); }

static FILE *counted(FILE *f) { if (f) g_open++; return f; }
FILE *FIO_OpenFile(const char *p, unsigned m) { (void)m; return counted(fopen(local(p), "rb")); }
FILE *FIO_CreateFile(const char *p) { assert(!strncmp(p, "B:/MFILM/", 9)); mkdir("MFILM/ML", 0777); return counted(fopen(local(p), "wb")); }
FILE *FIO_CreateFileOrAppend(const char *p) { assert(!strncmp(p, "B:/MFILM/", 9)); return counted(fopen(local(p), "ab")); }
void FIO_CloseFile(FILE *f) { g_open--; fclose(f); }
int FIO_ReadFile(FILE *f, void *p, size_t n) { assert(is_io(p)); return (int)fread(p, 1, n, f); }
int FIO_WriteFile(FILE *f, const void *p, size_t n) { assert(is_io(p)); return (int)fwrite(p, 1, n, f); }
int64_t FIO_SeekSkipFile(FILE *f, int64_t pos, int whence) { return fseek(f, (long)pos, whence) ? -1 : ftell(f); }
int FIO_GetFileSize(const char *p, uint32_t *size) {
    struct stat st;
    if (stat(local(p), &st)) return -1;
    *size = (uint32_t)st.st_size;
    return 0;
}
/* The slot is not cleared on free(): enough to catch a buffer that never came from here */
void *fio_malloc(size_t n) { static int k; void *p = malloc(n); g_io[k++ & 15] = p; return p; }
int get_ms_clock(void) { return 0; }
void msleep(int ms) { (void)ms; }
int bmp_printf(uint32_t font, int x, int y, const char *fmt, ...) {
    (void)font; (void)x; (void)y;
    va_list a;
    va_start(a, fmt);
    vprintf(fmt, a);
    va_end(a);
    putchar('\n');
    return 0;
}
void menu_open_submenu(void *p, int d) { (void)p; (void)d; }
void run_in_separate_task(void *routine, int argument) { ((void (*)(int))routine)(argument); }
void menu_add(const char *tab, struct menu_entry *e, int n) { (void)tab; assert(n == 1); g_menu = e; }

int main(int argc, char **argv) {
    char value[64];
    assert(argc >= 3);
    *ml_config = atoi(argv[1]);
    ml_init();
    struct menu_entry *c = &g_menu->children[!strcmp(argv[2], "all") ? 2 : 1];
    g_menu->children[0].update(&g_menu->children[0], value);
    printf("film: %s\nmenu: %s\n", value, c->name);
    c->select(c->priv, 1);
    g_menu->update(g_menu, value);
    printf("status: %s\nopen files: %d\n", value, g_open);
    return g_open != 0;
}
