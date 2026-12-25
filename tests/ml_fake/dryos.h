/* Just enough of Magic Lantern to run ml/mfilm/mfilm.c on a PC (tests/ml_sim.c). "B:/" is the current folder. */
#ifndef ML_FAKE_H
#define ML_FAKE_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define O_RDONLY 0
#define O_SYNC 0
#define ATTR_DIRECTORY 0x10
#define COUNT(x) ((int)(sizeof(x) / sizeof((x)[0])))
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define IS_ERROR(p) (((intptr_t)(p)) & 1)
#define COLOR_WHITE 0
#define COLOR_BLACK 0
#define FONT_MED 0
#define FONT(a, b, c) 0
struct file_info { uint16_t mode; uint32_t size; uint64_t timestamp; char name[128]; };
struct fio_file;
struct fio_dirent;
struct fio_file *alloc_fio_file(void);
struct file_info convert_fio_file_info(struct fio_file *f);
struct fio_dirent *FIO_FindFirstEx(const char *dir, struct fio_file *f);
int FIO_FindNextEx(struct fio_dirent *d, struct fio_file *f);
void FIO_FindClose(struct fio_dirent *d);
FILE *FIO_OpenFile(const char *path, unsigned mode);
FILE *FIO_CreateFile(const char *path);
FILE *FIO_CreateFileOrAppend(const char *path);
int FIO_ReadFile(FILE *f, void *p, size_t n);
int FIO_WriteFile(FILE *f, const void *p, size_t n);
int64_t FIO_SeekSkipFile(FILE *f, int64_t pos, int whence);
void FIO_CloseFile(FILE *f);
int FIO_GetFileSize(const char *path, uint32_t *size);
void *fio_malloc(size_t n);
int get_ms_clock(void);
int FIO_CreateDirectory(const char *path);
struct tm;
void LoadCalendarFromRTC(struct tm *t);
void msleep(int ms);
int bmp_printf(uint32_t font, int x, int y, const char *fmt, ...);
struct menu_entry {
    const char *name, *help;
    void *priv;
    int max;
    void (*select)(void *priv, int delta);
    void (*update)(struct menu_entry *e, char *value);
    struct menu_entry *children;
};
#define MENU_UPDATE_FUNC(f) void f(struct menu_entry *entry, char *value)
#define MENU_SELECT_FUNC(f) void f(void *priv, int delta)
#define MENU_SET_VALUE(...) snprintf(value, 64, __VA_ARGS__)
#define MENU_EOL { .name = NULL }
void menu_open_submenu(void *priv, int delta);
void run_in_separate_task(void *routine, int argument);
void menu_add(const char *tab, struct menu_entry *e, int n);
#define CONFIG_INT(name, var, value) int var = value
#define MODULE_INFO_START() unsigned (*const ml_init)(void) =
#define MODULE_INIT(f) (unsigned (*)(void))f;
#define MODULE_DEINIT(f) unsigned (*const ml_deinit)(void) = (unsigned (*)(void))f;
#define MODULE_INFO_END()
#define MODULE_CONFIGS_START()
#define MODULE_CONFIG(v) int *const ml_config = &v;
#define MODULE_CONFIGS_END()
#endif
