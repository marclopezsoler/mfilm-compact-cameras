/* What cf_screen.c asks of the camera (cf_module.c; tests/filmos_sx200_sim.c on a PC) */
#ifndef CF_CAM_H
#define CF_CAM_H
#include <stdint.h>

int cf_screen_open(void);                       /* 0: not a screen this knows */
int cf_drawing(void);                           /* 0: M-Film is being left, the screen is Canon's again */
void cf_screen_row(int y, const uint8_t *ix);   /* 720 palette indices into row y of 240 */
int cf_screen_at(int x, int y);
void cf_screen_colours(const uint32_t *c);      /* 0x03YYUUVV for 1..255 */
int cf_screen_colours_ok(const uint32_t *c);    /* they are still there */
#endif
