/* Between the files built against Magic Lantern's headers (sx_io.c, sx_module.c) and those that are not
 * (sx_core.c and chdk/core): plain types only. */
#ifndef SX_ML_H
#define SX_ML_H
#include <stdint.h>

/* sx_module.c */
uint32_t *sx_layer(void);               /* 0xAARRGGBB, SX_PITCH a row, the 720 x 480 of the screen; NULL: not yet */
#define SX_PITCH 960
void sx_layer_show(void);               /* the camera puts it on the screen */
void sx_layer_wipe(void);
int sx_battery(void);                   /* 0..100, one of Canon's levels */
int sx_half_shutter(void);
void sx_awake(void);
void sx_canon_menu(void);

/* sx_core.c */
int sx_key(int code);                   /* a button, by the camera's own code: 1 = it is M-Film's */
void sx_open_from_menu(void);
void sx_task(void);                     /* never returns */
int sx_run(void);                       /* SX200 IS: M-Film from opening to closing; 0: a file is missing */
void sx_leave(void);                    /* and close it now */
enum { SX_LEFT, SX_RIGHT, SX_UP, SX_DOWN, SX_WHEEL_L, SX_WHEEL_R, SX_SET, SX_MENU, SX_INFO, SX_PLAY, SX_WIRELESS,
       SX_ARROW_UP = 0x100 };           /* or-ed in: an arrow let go */
#endif
