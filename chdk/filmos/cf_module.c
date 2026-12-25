/* M-Film's film OS as a CHDK 1.7.0 module for the PowerShot SX200 IS (DIGIC 4, a palette screen).
 *
 * CHDK stays whole around it: it writes the DNG files the darkroom develops. The module is opened from
 * CHDK's Tools menu, in <ALT> mode, where Canon sees no button. The film OS runs in a task of its own; CHDK's
 * keyboard task brings it the buttons and, when it has closed, leaves <ALT>. */
#define CF_MEM_OWN
#include "camera_info.h"
#include "keyboard.h"
#include "gui.h"
#include "gui_draw.h"
#include "gui_batt.h"
#include "task.h"
#include "semaphore.h"
#include "clock.h"
#include "stdlib.h"
#include "string.h"
#include "viewport.h"
#include "module_def.h"
#include "simple_module.h"

#include "cf_cam.h"
extern void mf_log(const char *fmt, ...);
#include "cf_mem.h"
#include "../../ml/filmos/sx_ml.h"

#define PLATFORM_SX200  12736           /* PLATFORMID, 1.00C and 1.00D (which CHDK serves with 1.00C's files) */
#define PALETTE_CONTROL ((volatile char *)0x8D88)       /* palette_control in CHDK's sub/100c/stubs_min.S */
#define WIDE 720
#define HIGH 240
#define TASK_PRIO  0x1A
#define TASK_STACK 0x8000

extern void *vid_get_bitmap_fb(void);
extern void *vid_get_bitmap_active_palette(void);
extern void vid_bitmap_refresh(void);

static volatile int live, done, leaving;

/* ---- memory ---- */

struct piece { struct piece *next, *prev; };
static struct piece *pieces;
static int sem;

void *cf_malloc(unsigned long size) {
    struct piece *p = malloc(size + sizeof(*p));
    if (!p) return NULL;
    TakeSemaphore(sem, 0);
    p->prev = NULL;
    p->next = pieces;
    if (pieces) pieces->prev = p;
    pieces = p;
    GiveSemaphore(sem);
    return p + 1;
}

void cf_free(void *q) {
    if (!q) return;
    struct piece *p = (struct piece *)q - 1;
    TakeSemaphore(sem, 0);
    if (p->prev) p->prev->next = p->next;
    else pieces = p->next;
    if (p->next) p->next->prev = p->prev;
    GiveSemaphore(sem);
    free(p);
}

void cf_free_all(void) {
    while (pieces) cf_free(pieces + 1);
}

/* ---- the screen ---- */

static uint8_t *fb[2];
static int stride;
static uint32_t *pal, canons[256];

int cf_screen_open(void) {
    if (camera_screen.buffer_width < WIDE || camera_screen.buffer_height < HIGH) return 0;
    stride = camera_screen.buffer_width;
    fb[0] = vid_get_bitmap_fb();
    fb[1] = fb[0] + camera_screen.buffer_size;
    return 1;
}

int cf_drawing(void) { return !leaving; }

void cf_screen_row(int y, const uint8_t *ix) {
    memcpy(fb[0] + y * stride, ix, WIDE);
    memcpy(fb[1] + y * stride, ix, WIDE);
}

int cf_screen_at(int x, int y) { return fb[0][y * stride + x]; }

static void canons_colours(void) {
    if (!pal) return;
    memcpy(pal, canons, sizeof(canons));
    pal = NULL;
    *PALETTE_CONTROL = 1;
    vid_bitmap_refresh();
}

void cf_screen_colours(const uint32_t *c) {
    uint32_t *now = vid_get_bitmap_active_palette();
    if (now != pal) {                   /* Canon has one for shooting and one for playback */
        if (pal) memcpy(pal, canons, sizeof(canons));
        pal = now;
        memcpy(canons, pal, sizeof(canons));
    }
    memcpy(pal + 1, c + 1, 255 * 4);
    *PALETTE_CONTROL = 1;
    vid_bitmap_refresh();
}

int cf_screen_colours_ok(const uint32_t *c) {
    uint32_t *now = vid_get_bitmap_active_palette();
    return now == pal && now[1] == c[1] && now[60] == c[60] && now[128] == c[128] && now[200] == c[200] && now[254] == c[254];
}

/* ---- the camera ---- */

/* suba.c found its memory damaged */
void DebugAssert(char *why, int at) { mf_log("memory: %s, line %d", why, at); }

int sx_battery(void) { return (int)get_batt_perc(); }
int sx_half_shutter(void) { return leaving; }
void sx_awake(void) {}
void sx_canon_menu(void) {}

/* ---- the task, and CHDK's side ---- */

static void task(void) {
    done = sx_run() ? 1 : 2;
    leaving = 1;
    canons_colours();
    cf_free_all();
    live = 0;                           /* the module may go from memory now */
    ExitTask();
}

static int keys(void) {
    static const struct { short key, to; } map[] = {
        { KEY_LEFT, SX_LEFT }, { KEY_RIGHT, SX_RIGHT }, { KEY_UP, SX_UP }, { KEY_DOWN, SX_DOWN },
        { KEY_SET, SX_SET }, { KEY_MENU, SX_MENU }, { KEY_DISPLAY, SX_INFO }, { KEY_ZOOM_IN, SX_PLAY }, { KEY_ZOOM_OUT, SX_PLAY },
    };
    static unsigned down = 0xFFFF;      /* the button that opened M-Film is not one for it */
    if (done) {
        if (live) return 0;             /* the memory is on its way back */
        if (done == 2) gui_set_need_restore();
        done = 0;
        exit_alt();
        return 0;
    }
    if (kbd_is_key_pressed(KEY_SHOOT_HALF)) {
        sx_leave();
        return 0;
    }
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        unsigned bit = 1u << i, is = kbd_is_key_pressed(map[i].key) ? bit : 0;
        if ((down & bit) == is) continue;
        down ^= bit;
        if (is) sx_key(map[i].to);
        else if (map[i].to <= SX_DOWN) sx_key(map[i].to | SX_ARROW_UP);
    }
    long jog = get_jogdial_direction();
    if (jog == JOGDIAL_LEFT) sx_key(SX_WHEEL_L);
    else if (jog == JOGDIAL_RIGHT) sx_key(SX_WHEEL_R);
    return 0;
}

static void redraw(int force) {}

static gui_handler mode = { GUI_MODE_MODULE, redraw, keys, 0, 0, GUI_MODE_FLAG_NODRAWRESTORE };

int _run(void) {
    if (live) return 0;                 /* still closing */
    if (!sem) sem = CreateBinarySemaphore("mfilmos", 1);
    done = leaving = 0;
    live = 1;
    gui_set_mode(&mode);
    if (CreateTask("MFilmOS", TASK_PRIO, TASK_STACK, task) < 0) {
        live = 0;
        done = 2;
    }
    return 0;
}

int _module_unload(void) {
    if (sem) DeleteSemaphore(sem);
    sem = 0;
    return 0;
}

int _module_can_unload(void) { return !live; }

/* <ALT> was left by its button: M-Film closes at once */
int _module_exit_alt(void) {
    leaving = 1;                        /* nothing more is drawn: the screen is CHDK's */
    sx_leave();
    return 0;
}

libsimple_sym _librun = {
    { 0, _module_unload, _module_can_unload, _module_exit_alt, _run }
};

ModuleInfo _module_info = {
    MODULEINFO_V1_MAGICNUM, sizeof(ModuleInfo), SIMPLE_MODULE_VERSION,
    ANY_CHDK_BRANCH, 0, OPT_ARCHITECTURE, PLATFORM_SX200,
    (int32_t)"M-Film film shelf", MTYPE_TOOL, &_librun.base,
    ANY_VERSION, CAM_SCREEN_VERSION, ANY_VERSION, CAM_INFO_VERSION, 0,
};
