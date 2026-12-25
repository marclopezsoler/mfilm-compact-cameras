/* M-Film's film OS on the PowerShot SX70 HS, as a Magic Lantern module: the screen, the buttons and the
 * task. What it does with them is in sx_core.c.
 *
 * It draws in Magic Lantern's own layer over Canon's picture, changes no camera setting or property, and
 * writes only in MFILM/ on the card. */
#include <module.h>
#include <dryos.h>
#include <bmp.h>
#include <menu.h>
#include <config.h>
#include <powersave.h>
#include <property.h>
#include <propvalues.h>

#include "../../platform/SX70.111/gui.h" /* the buttons' codes: modules are not given them */
#include "sx_ml.h"

/* As Magic Lantern has them for this camera (bmp.h, SX70.111/consts.h), which modules are not given either */
struct MARV {
    uint32_t signature;
    uint8_t *bitmap_data;
    uint8_t *opacity_data;
    uint32_t flags;
    uint32_t width;
    uint32_t height;
    uint32_t pmem;
};
extern struct MARV *rgb_vram_info;
#define XIMR_CONTEXT ((void *)(*(uint32_t *)0xFBA0 + 0x10))

extern int XimrExe(void *);
extern struct semaphore *winsys_sem;

#define LAYER_TOP  30                   /* the screen's 720 x 480 in Magic Lantern's 960 x 540 */
#define LAYER_LEFT 120

uint32_t *sx_layer(void) {
    struct MARV *m = rgb_vram_info;
    if (!m || !m->bitmap_data || m->width != SX_PITCH) return NULL;
    return (uint32_t *)m->bitmap_data + LAYER_TOP * SX_PITCH + LAYER_LEFT;
}

void sx_layer_show(void) {
    take_semaphore(winsys_sem, 0);
    XimrExe(XIMR_CONTEXT);
    give_semaphore(winsys_sem);
}

void sx_layer_wipe(void) {
    struct MARV *m = rgb_vram_info;
    if (!m || !m->bitmap_data) return;
    memset(m->bitmap_data, 0, SX_PITCH * 540 * 4);
    sx_layer_show();
}

int sx_battery(void) { return battery_level_bars >= 2 ? 100 : battery_level_bars == 1 ? 30 : 5; }
int sx_half_shutter(void) { return get_halfshutter_pressed(); }
void sx_awake(void) { powersave_prolong(); }
void sx_canon_menu(void) { fake_simple_button(BGMT_MENU); }

static unsigned int key(unsigned int ctx) {
    int k;
    struct event *e = (struct event *)ctx;
    if (gui_menu_shown()) return 1;     /* Magic Lantern's menu has them */
    switch (e->param) {
        case BGMT_PRESS_LEFT:    k = SX_LEFT; break;
        case BGMT_PRESS_RIGHT:   k = SX_RIGHT; break;
        case BGMT_PRESS_UP:      k = SX_UP; break;
        case BGMT_PRESS_DOWN:    k = SX_DOWN; break;
        case BGMT_UNPRESS_LEFT:  k = SX_ARROW_UP | SX_LEFT; break;
        case BGMT_UNPRESS_RIGHT: k = SX_ARROW_UP | SX_RIGHT; break;
        case BGMT_UNPRESS_UP:    k = SX_ARROW_UP | SX_UP; break;
        case BGMT_UNPRESS_DOWN:  k = SX_ARROW_UP | SX_DOWN; break;
        case BGMT_WHEEL_LEFT:    k = SX_WHEEL_L; break;
        case BGMT_WHEEL_RIGHT:   k = SX_WHEEL_R; break;
        case BGMT_PRESS_SET:     k = SX_SET; break;
        case BGMT_MENU:          k = SX_MENU; break;
        case BGMT_INFO:          k = SX_INFO; break;
        case BGMT_PLAY:          k = SX_PLAY; break;
        case BGMT_TRASH:         k = lv ? SX_WIRELESS : -1; break;     /* playing back: Magic Lantern's menu, as ever */
        default: return 1;
    }
    return k < 0 || !sx_key(k);         /* 0: Canon and Magic Lantern do not see it */
}

static MENU_SELECT_FUNC(open_select) {
    gui_stop_menu();
    sx_open_from_menu();
}

static struct menu_entry filmos_menu[] = {
    {
        .name = "M-Film",
        .select = open_select,
        .help = "The film shelf, the roll in the camera, the darkroom.",
        .help2 = "While shooting, the Wireless button opens it too.",
    },
};

static void run(void *unused) { sx_task(); }

static unsigned int filmos_init() {
    if (!is_camera("SX70", "1.1.1")) return 1;      /* addresses and button codes are this camera's */
    menu_add("Shoot", filmos_menu, COUNT(filmos_menu));
    task_create("mfilm", 0x1c, 0x8000, run, 0);
    return 0;
}

static unsigned int filmos_deinit() { return 0; }

MODULE_INFO_START()
    MODULE_INIT(filmos_init)
    MODULE_DEINIT(filmos_deinit)
MODULE_INFO_END()

MODULE_CBRS_START()
    MODULE_CBR(CBR_KEYPRESS_RAW, key, 0)
MODULE_CBRS_END()
