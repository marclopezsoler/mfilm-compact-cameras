#ifndef FOS_CR3_H
#define FOS_CR3_H
/* The darkroom's way to a CR3 (PowerShot SX70 HS), a CHDK DNG (SX200 IS) or a Coolpix JPEG (web/p510): a
 * sensor row at a time. fos_dev.c is built with -DFOS_CR3 to use it in place of its CR2 decoder. */
#include <stdint.h>

struct fos_cr3_info {
    char model[40];
    int raw_w, raw_h, crop_l, crop_t, crop_w, crop_h, ob_l, ob_r;
    int bits, orient;
    int red_odd_row;            /* 1: the red rows of the sensor are the odd ones */
    int wb[3];                  /* red, green, blue as shot; 0s: not known */
    int white;                  /* 0: the camera's usual one (fos_cams.h) */
    const float (*xyz)[3];      /* XYZ -> the camera's colours; NULL: likewise */
};

struct fos_cr3;
/* NULL: not a CR3 this can read, or no memory; *why says which */
struct fos_cr3 *fos_cr3_open(const char *path, struct fos_cr3_info *info, const char **why);
/* the next row, raw_w samples; NULL: the file is damaged or cut short */
const uint16_t *fos_cr3_row(struct fos_cr3 *c);
void fos_cr3_close(struct fos_cr3 *c);

#endif
