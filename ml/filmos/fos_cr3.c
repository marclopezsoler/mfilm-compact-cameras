#include "fos_cr3.h"

#include "mfilm_cr3.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef MF_SX200
#define RAW_ONLY "not a RAW of this camera: set DNG format in CHDK"
#else
#define RAW_ONLY "not a full RAW: set RAW, not C-RAW"
#endif
#define IO_BYTES (32 * 1024)

#ifdef MF_SX200
/* CHDK's own for the SX200 IS (platform_camera.h), which its DNG files carry too */
static const float XYZ_SX200[3][3] = {
    { 1.4134f, -0.5576f, -0.1527f }, { -0.1991f, 1.0719f, 0.1273f }, { -0.1158f, 0.1929f, 0.3581f } };
#endif

struct fos_cr3 {
    FILE *f;
    mf_cr2_info_t info;
    mf_mem_tracker_t mem;
    mf_cr3_dec_t *dec;
    uint8_t *io;
    int dng_at, dng_n;          /* a DNG: bytes of io read and there */
    uint16_t *row;
};

struct fos_cr3 *fos_cr3_open(const char *path, struct fos_cr3_info *o, const char **why) {
    struct fos_cr3 *c = malloc(sizeof(*c));
    *why = "out of memory";
    if (!c) return NULL;
    memset(c, 0, sizeof(*c));
    mf_mem_init(&c->mem, 0);
    mf_cr2_info_t *i = &c->info;
    /* the same checks and camera table as M-Film's own develop */
    mf_err_t e = mf_cr2_probe(path, i);
    if (e != MF_ERR_NONE || !(i->cr3 || i->packed)) {
        *why = e == MF_ERR_NOCR2 ? "can't open the RAW file" : RAW_ONLY;
        free(c);
        return NULL;
    }
    c->io = malloc(IO_BYTES);
    c->row = malloc((size_t)i->raw_w * 2);
    c->f = c->io && c->row ? fopen(path, "rb") : NULL;
    int ok = 0;
    if (c->f && i->packed) ok = fseek(c->f, (long)i->ljpeg_off, SEEK_SET) == 0;
#ifndef MF_SX200
    else if (c->f) ok = (c->dec = mf_cr3_open(c->f, i, c->io, IO_BYTES, &c->mem)) != NULL;
#endif
    if (!ok) {
        fos_cr3_close(c);
        return NULL;
    }
    memset(o, 0, sizeof(*o));
    memcpy(o->model, i->model, sizeof(o->model) - 1);
    o->raw_w = i->raw_w; o->raw_h = i->raw_h;
    o->crop_l = i->crop_l; o->crop_t = i->crop_t;
    o->crop_w = i->crop_w; o->crop_h = i->crop_h;
    o->ob_l = i->ob_l; o->ob_r = i->ob_r;
    o->bits = i->bits;
    o->orient = i->orientation;
    /* The darkroom takes red to be on an even column. Rows may be either way. */
    int red_y = i->crop_t + (i->cfa == MF_CFA_GBRG || i->cfa == MF_CFA_BGGR);
    int red_x = i->crop_l + (i->cfa == MF_CFA_GRBG || i->cfa == MF_CFA_BGGR);
    if (red_x & 1) {
        *why = "unsupported RAW layout";
        fos_cr3_close(c);
        return NULL;
    }
    o->red_odd_row = red_y & 1;
    if (i->wb_from_camera)
        for (int k = 0; k < 3; ++k) o->wb[k] = i->wb_q12[k];
#ifdef MF_SX200
    o->white = i->white;
    o->xyz = XYZ_SX200;
#endif
    *why = NULL;
    return c;
}

/* a DNG's next row: samples packed one after the other, the highest bit first */
static const uint16_t *dng_row(struct fos_cr3 *c) {
    const int bits = c->info.bits, w = c->info.raw_w;
    uint32_t acc = 0;
    int have = 0;
    for (int x = 0; x < w; ++x) {
        while (have < bits) {
            if (c->dng_at == c->dng_n) {
                c->dng_n = (int)fread(c->io, 1, IO_BYTES, c->f);
                c->dng_at = 0;
                if (c->dng_n <= 0) return c->dng_n = 0, NULL;
            }
            acc = acc << 8 | c->io[c->dng_at++];
            have += 8;
        }
        have -= bits;
        c->row[x] = (uint16_t)(acc >> have & ((1u << bits) - 1));
    }
    return c->row;
}

const uint16_t *fos_cr3_row(struct fos_cr3 *c) {
    if (!c) return NULL;
    if (c->info.packed) return dng_row(c);
#ifdef MF_SX200
    return NULL;
#else
    return mf_cr3_next_row(c->dec, c->row) ? c->row : NULL;
#endif
}

void fos_cr3_close(struct fos_cr3 *c) {
    if (!c) return;
#ifndef MF_SX200
    if (c->dec) mf_cr3_close(c->dec, &c->mem);
#endif
    if (c->f) fclose(c->f);
    if (c->row) free(c->row);
    if (c->io) free(c->io);
    free(c);
}
