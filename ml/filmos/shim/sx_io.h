#ifndef SX_IO_H
#define SX_IO_H
/* The few CHDK and C library calls that chdk/core's mf_port.c and mf_rolls.c, and M-Film's src/, make,
 * on Magic Lantern's functions (sx_io.c). "A/..." is the card, as CHDK has it. Every read and write goes
 * through memory from fio_malloc, as the camera's file functions want it. */
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>

typedef struct sx_file FILE;
#define SEEK_SET 0
#define fopen  sx_fopen
#define fclose sx_fclose
#define fread  sx_fread
#define fseek  sx_fseek
#define fgets  sx_fgets
FILE *sx_fopen(const char *path, const char *mode);     /* "rb" only */
int sx_fclose(FILE *f);
size_t sx_fread(void *p, size_t size, size_t n, FILE *f);
int sx_fseek(FILE *f, long off, int whence);
char *sx_fgets(char *s, int n, FILE *f);

#define SX_WRONLY 1
#define SX_CREAT  0x100
#define SX_TRUNC  0x200
#define SX_APPEND 8
#ifndef O_WRONLY
#define O_WRONLY SX_WRONLY
#define O_CREAT  SX_CREAT
#define O_TRUNC  SX_TRUNC
#define O_APPEND SX_APPEND
#endif
#define open   sx_open
#define write  sx_write
#define close  sx_close
#define mkdir  sx_mkdir
int sx_open(const char *path, int flags, int mode);     /* writing only; < 0: failed */
int sx_write(int fd, const void *p, long n);
int sx_close(int fd);
int sx_mkdir(const char *path);

#define DOS_ATTR_DIRECTORY 0x10
struct stat { unsigned long st_attrib, st_size, st_ctime, st_mtime; };
#define stat(p, s) sx_stat(p, s)
int sx_stat(const char *path, struct stat *st);

typedef struct sx_dir DIR;
struct dirent { char d_name[128]; };
#define opendir  sx_opendir
#define readdir  sx_readdir
#define closedir sx_closedir
DIR *sx_opendir(const char *path);
struct dirent *sx_readdir(DIR *d);
int sx_closedir(DIR *d);

#define malloc  sx_malloc
#define free    sx_free
#define umalloc sx_malloc
#define ufree   sx_free
void *sx_malloc(size_t n);
void sx_free(void *p);

struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year; };
#define localtime     sx_localtime
#define get_localtime sx_now
struct tm *sx_localtime(const unsigned long *t);
struct tm *sx_now(void);

long get_tick_count(void);
#define msleep sx_msleep
void sx_msleep(int ms);
long get_exposure_counter(void);

long strtol(const char *s, char **end, int base);
#ifdef MF_SX200                         /* tests/filmos_sx200_sim.c: CHDK's own names */
typedef struct {
    int start_address, end_address, total_size, allocated_size, allocated_peak, allocated_count, free_size,
        free_block_max_size, free_block_count;
} cam_meminfo;
void GetMemInfo(cam_meminfo *);
int GetExMemInfo(cam_meminfo *);
void GetCombinedMemInfo(cam_meminfo *);
unsigned long get_batt_perc(void);
#endif
#endif
