/* The film OS for the SX70 HS (ml/filmos) on a PC: its own core, port, rolls and darkroom, with a folder
 * as the card and a script as the fingers.
 *
 *   filmos_sx70_sim CARD_DIR SHOTS_DIR "SCRIPT"
 *
 * SCRIPT: keys L R U D S(et) M(enu) I(nfo) P(lay) W(ireless) < > (wheel), a number = wait so many ms,
 * +n = take picture n, a copy of the file in $SIM_CR3, !name = save the screen as SHOTS_DIR/name.ppm, h = half press. The run fails if a file is opened for
 * writing outside MFILM/, or a file or folder is left open. */
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../ml/filmos/sx_ml.h"

static const char *card;
static uint32_t layer[540 * SX_PITCH];
static volatile int half, open_files, bad;
static long used, peak;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

uint32_t *sx_layer(void) { return layer + 30 * SX_PITCH + 120; }
void sx_layer_show(void) {}
void sx_layer_wipe(void) { memset(layer, 0, sizeof(layer)); }
int sx_battery(void) { return 100; }
int sx_half_shutter(void) { return half; }
void sx_awake(void) {}
void sx_canon_menu(void) { puts("canon menu"); }

static const char *real(const char *p, char *b) {
    if (strncmp(p, "A/", 2)) { printf("FAIL path %s\n", p); bad = 1; }
    snprintf(b, 600, "%s/%s", card, p + 2);
    return b;
}
static void ours(const char *p) { if (strncmp(p, "A/MFILM", 7)) { printf("FAIL writes %s\n", p); bad = 1; } }
static void count(int n) { pthread_mutex_lock(&lock); open_files += n; pthread_mutex_unlock(&lock); }

void *sx_malloc(size_t n) {
    long *p = malloc(n + 16);
    pthread_mutex_lock(&lock);
    p[0] = (long)n;
    used += (long)n;
    if (used > peak) peak = used;
    pthread_mutex_unlock(&lock);
    memset(p + 2, 0xA5, n);
    return p + 2;
}
void sx_free(void *q) {
    if (!q) return;
    long *p = (long *)q - 2;
    pthread_mutex_lock(&lock);
    used -= p[0];
    pthread_mutex_unlock(&lock);
    free(p);
}
FILE *sx_fopen(const char *p, const char *m) { char b[600]; FILE *f = fopen(real(p, b), m); if (f) count(1); return f; }
int sx_fclose(FILE *f) { count(-1); return fclose(f); }
size_t sx_fread(void *p, size_t s, size_t n, FILE *f) { return fread(p, s, n, f); }
int sx_fseek(FILE *f, long o, int w) { return fseek(f, o, w); }
char *sx_fgets(char *s, int n, FILE *f) { return fgets(s, n, f); }
int sx_open(const char *p, int fl, int mode) {
    char b[600];
    (void)mode;
    ours(p);
    int fd = open(real(p, b), O_WRONLY | O_CREAT | (fl & 8 ? O_APPEND : O_TRUNC), 0644);
    if (fd >= 0) count(1);
    return fd;
}
int sx_write(int fd, const void *p, long n) { return (int)write(fd, p, (size_t)n); }
int sx_close(int fd) { count(-1); return close(fd); }
int sx_mkdir(const char *p) { char b[600]; ours(p); return mkdir(real(p, b), 0755); }
struct sx_dir { DIR *d; char name[128]; };
struct sx_dir *sx_opendir(const char *p) {
    char b[600];
    DIR *d = opendir(real(p, b));
    if (!d) return NULL;
    struct sx_dir *o = calloc(1, sizeof(*o));
    o->d = d;
    count(1);
    return o;
}
char *sx_readdir(struct sx_dir *d) {
    struct dirent *e = readdir(d->d);
    if (!e) return NULL;
    snprintf(d->name, sizeof(d->name), "%.127s", e->d_name);
    return d->name;
}
int sx_closedir(struct sx_dir *d) { count(-1); closedir(d->d); free(d); return 0; }
int sx_stat(const char *p, unsigned long st[4]) {
    char b[600];
    struct stat s;
    if (stat(real(p, b), &s)) return -1;
    st[0] = S_ISDIR(s.st_mode) ? 0x10 : 0;
    st[1] = (unsigned long)s.st_size;
    st[2] = st[3] = (unsigned long)s.st_mtime;
    return 0;
}
struct sx_tm { int v[6]; };
static struct sx_tm *cal(time_t t) {
    static __thread struct sx_tm o;
    struct tm m;
    gmtime_r(&t, &m);
    o = (struct sx_tm){ { m.tm_sec, m.tm_min, m.tm_hour, m.tm_mday, m.tm_mon, m.tm_year } };
    return &o;
}
struct sx_tm *sx_now(void) { return cal(time(NULL)); }
struct sx_tm *sx_localtime(const unsigned long *t) { return cal((time_t)*t); }
long get_tick_count(void) {
    static struct timespec t0;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (!t0.tv_sec) t0 = t;
    return (t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000 + 1;
}
void sx_msleep(int ms) { usleep((useconds_t)ms * 1000); }

static void *task(void *a) { sx_task(); return a; }

static void save(const char *dir, const char *name) {
    char p[600];
    snprintf(p, sizeof(p), "%s/%s.ppm", dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) { bad = 1; return; }
    fprintf(f, "P6 720 480 255\n");
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 720; ++x) {
            uint32_t c = sx_layer()[y * SX_PITCH + x];
            fputc(c >> 16 & 255, f); fputc(c >> 8 & 255, f); fputc(c & 255, f);
        }
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    card = argv[1];
    setvbuf(stdout, NULL, _IONBF, 0);
    pthread_attr_t at;
    pthread_t t;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1 << 20);
    pthread_create(&t, &at, task, NULL);
    usleep(1500000);
    for (char *w = strtok(argv[3], " "); w; w = strtok(NULL, " ")) {
        static const char keys[] = "LRUD<>SMIPW";
        const char *k = strchr(keys, w[0]);
        if (w[0] == '!') save(argv[2], w + 1);
        else if (w[0] >= '0' && w[0] <= '9') usleep((useconds_t)atoi(w) * 1000);
        else if (w[0] == '+') {
            char cmd[1500];
            snprintf(cmd, sizeof(cmd), "cp '%s' '%s/DCIM/100CANON/IMG_%04d.CR3'", getenv("SIM_CR3"), card, atoi(w + 1));
            if (system(cmd)) bad = 1;
        } else if (w[0] == 'h') { half = 1; usleep(400000); half = 0; }
        else if (k) {
            int c = (int)(k - keys);
            printf("key %c: %s\n", w[0], sx_key(c) ? "M-Film's" : "Canon's");
            if (c < 4) { usleep(60000); sx_key(c | SX_ARROW_UP); }
            usleep(500000);
        }
    }
    half = 1;
    usleep(1500000);
    printf("open files %d, memory now %ld KB, most %ld KB\n", open_files, used / 1024, peak / 1024);
    return bad || open_files;
}
