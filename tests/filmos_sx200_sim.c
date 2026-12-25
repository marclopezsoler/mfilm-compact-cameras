/* The film OS for the SX200 IS (chdk/filmos) on a PC: all of it but cf_module.c, with a folder as the card,
 * a script as the fingers, a 960 x 240 palette screen, and no more memory than SIM_HEAP_KB: one heap, CHDK's
 * own allocator (core/suba.c), as CHDK gives a module.
 *
 *   filmos_sx200_sim CARD_DIR SHOTS_DIR "SCRIPT"
 *
 * SCRIPT: keys L R U D S(et) M(enu) I(nfo) P(lay) < > (wheel), a number = wait so many ms, +n = take picture n, a
 * copy of $SIM_DNG, !name = the screen as SHOTS_DIR/name.ppm (rows doubled), h = half press, O = open again,
 * x = Canon draws over the screen. It fails if a file is written outside MFILM/, a file is left open, memory is
 * not given back, a colour is not the camera's, or something is drawn after M-Film was left. */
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
#include "../chdk/filmos/cf_cam.h"

static const char *card;
static uint8_t fb[240 * 960];
static uint32_t pal[256];
static volatile int running, leaving, open_files, bad;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
#define FAIL(...) do { printf("FAIL " __VA_ARGS__); puts(""); bad = 1; } while (0)

/* ---- memory: suba.c ---- */
extern void *suba_init(void *heap, unsigned long size, unsigned long mincell, char *name);
extern void *suba_alloc(void *heap, unsigned long size, unsigned long zero);
extern int suba_free(void *heap, void *p);
extern void suba_getmeminfo(void *, int *, int *, int *, int *, int *, int *);
static void *heap;
static int peak, refused;
struct info { int start, end, total, allocated, allocated_peak, count, free_size, largest, blocks; };
static pthread_mutex_t sems[16];
static int nsems;
int CreateBinarySemaphore(char *n, int i) { pthread_mutex_init(&sems[nsems % 16], NULL); return nsems++ % 16; }
int TakeSemaphore(int s, int t) { pthread_mutex_lock(&sems[s]); return 0; }
void GiveSemaphore(int s) { pthread_mutex_unlock(&sems[s]); }
void DeleteSemaphore(int s) {}
void DebugAssert(char *w, int l) { FAIL("suba: %s %d", w, l); }
static void now(struct info *o) {
    memset(o, 0, sizeof(*o));
    suba_getmeminfo(heap, &o->allocated, &o->allocated_peak, &o->count, &o->free_size, &o->largest, &o->blocks);
}
int GetExMemInfo(struct info *o) { now(o); return 1; }
void GetCombinedMemInfo(struct info *o) { now(o); }
void GetMemInfo(struct info *o) { memset(o, 0, sizeof(*o)); }          /* Canon's own: count on none of it */
void *cf_malloc(unsigned long n) {
    struct info i;
    void *p = suba_alloc(heap, n, 0);
    if (!p) { ++refused; printf("no memory for %lu KB\n", n / 1024); return NULL; }
    memset(p, 0xA5, n);
    now(&i);
    if (i.allocated > peak) peak = i.allocated;
    return p;
}
void cf_free(void *p) { if (p) suba_free(heap, p); }
void *sx_malloc(size_t n) { return cf_malloc(n); }
void sx_free(void *p) { cf_free(p); }

/* ---- the screen ---- */
int cf_screen_open(void) { return 1; }
int cf_drawing(void) { return !leaving; }
void cf_screen_row(int y, const uint8_t *ix) {
    if (y < 0 || y >= 240) { FAIL("row %d", y); return; }
    if (!running) FAIL("draws when closed");
    memcpy(fb + y * 960, ix, 720);
}
int cf_screen_at(int x, int y) { return fb[y * 960 + x]; }
void cf_screen_colours(const uint32_t *c) {
    for (int i = 1; i < 256; ++i) if (c[i] >> 24 != 3) { FAIL("colour %d is %08x", i, c[i]); break; }
    memcpy(pal + 1, c + 1, 255 * 4);
}
int cf_screen_colours_ok(const uint32_t *c) { return !memcmp(pal + 1, c + 1, 255 * 4); }
int sx_battery(void) { return 100; }
unsigned long get_batt_perc(void) { return 100; }
long get_exposure_counter(void) { return 0; }
int sx_half_shutter(void) { return 0; }
void sx_awake(void) {}
void sx_canon_menu(void) {}

/* ---- files, time: as tests/filmos_sx70_sim.c ---- */
static const char *real(const char *p, char *b) {
    if (strncmp(p, "A/", 2)) FAIL("path %s", p);
    snprintf(b, 600, "%s/%s", card, p + 2);
    return b;
}
static void ours(const char *p) { if (strncmp(p, "A/MFILM", 7)) FAIL("writes %s", p); }
static void count(int n) { pthread_mutex_lock(&lock); open_files += n; pthread_mutex_unlock(&lock); }
FILE *sx_fopen(const char *p, const char *m) { char b[600]; FILE *f = fopen(real(p, b), m); if (f) count(1); return f; }
int sx_fclose(FILE *f) { count(-1); return fclose(f); }
size_t sx_fread(void *p, size_t s, size_t n, FILE *f) { return fread(p, s, n, f); }
int sx_fseek(FILE *f, long o, int w) { return fseek(f, o, w); }
char *sx_fgets(char *s, int n, FILE *f) { return fgets(s, n, f); }
int sx_open(const char *p, int fl, int mode) {
    char b[600];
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
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (t.tv_sec % 100000) * 1000 + t.tv_nsec / 1000000;
}
void sx_msleep(int ms) { usleep((useconds_t)ms * 1000); }

/* ---- the task ---- */
static pthread_t thread;
static void *task(void *a) {
    if (!sx_run()) FAIL("did not start");
    leaving = 1;
    running = 0;
    return a;
}
static void open_it(void) {
    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 1 << 20);
    leaving = 0;
    running = 1;
    pthread_create(&thread, &at, task, NULL);
    usleep(1200000);
}
static void close_it(void) {
    sx_leave();
    pthread_join(thread, NULL);
    for (int i = 0; i < 240; ++i) for (int x = 0; x < 720; ++x) if (fb[i * 960 + x]) { FAIL("left on the screen"); return; }
}

static int clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static void save(const char *dir, const char *name) {
    char p[600];
    snprintf(p, sizeof(p), "%s/%s.ppm", dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) { bad = 1; return; }
    int drawn = 0;
    for (int i = 0; i < 240 * 960; ++i) drawn += fb[i] != 0;
    if (drawn < 720 * 200) FAIL("%s: next to nothing on the screen", name);
    fprintf(f, "P6 720 480 255\n");
    for (int y = 0; y < 480; ++y)
        for (int x = 0; x < 720; ++x) {
            uint32_t c = pal[fb[y / 2 * 960 + x]];
            int Y = c >> 16 & 255, u = (int8_t)(c >> 8), v = (int8_t)c;
            fputc(clip(Y + 1402 * v / 1000), f);
            fputc(clip(Y - (344 * u + 714 * v) / 1000), f);
            fputc(clip(Y + 1772 * u / 1000), f);
        }
    fclose(f);
}

static void report(unsigned long kb) {
    struct info i;
    now(&i);
    printf("open files %d; memory %lu KB: most %d KB, %d refused\n", open_files, kb, peak / 1024, refused);
}

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    card = argv[1];
    unsigned long kb = getenv("SIM_HEAP_KB") ? strtoul(getenv("SIM_HEAP_KB"), NULL, 10) : 3300;
    heap = suba_init(malloc(kb * 1024), kb * 1024, 8, "exmem");
    setvbuf(stdout, NULL, _IONBF, 0);
    open_it();
    for (char *w = strtok(argv[3], " "); w; w = strtok(NULL, " ")) {
        static const char keys[] = "LRUD<>SMIP";
        const char *k = strchr(keys, w[0]);
        if (w[0] == '!') save(argv[2], w + 1);
        else if (w[0] >= '0' && w[0] <= '9') usleep((useconds_t)atoi(w) * 1000);
        else if (w[0] == '+') {
            char cmd[1500];
            snprintf(cmd, sizeof(cmd), "cp '%s' '%s/DCIM/100CANON/CRW_%04d.DNG'", getenv("SIM_DNG"), card, atoi(w + 1));
            if (system(cmd)) bad = 1;
        } else if (w[0] == 'h') close_it();
        else if (w[0] == 'O') {         /* CHDK loads the module anew */
            char *rest = strtok(NULL, "");
            if (running) close_it();
            report(kb);
            if (bad || open_files) return 1;
            execl("/proc/self/exe", argv[0], argv[1], argv[2], rest ? rest : "", (char *)NULL);
            return 1;
        }
        else if (w[0] == 'x') memset(fb + 40 * 960, 77, 60 * 960);
        else if (k) {
            int c = (int)(k - keys);
            sx_key(c);
            if (c < 4) { usleep(60000); sx_key(c | SX_ARROW_UP); }
            usleep(500000);
        }
    }
    if (running) close_it();
    report(kb);
    return bad || open_files;
}
