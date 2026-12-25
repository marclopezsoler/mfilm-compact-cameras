#include "fos_cr3.h"

#include "mfilm_cr3.h"

#include <stdlib.h>
#include <string.h>

#define IO_BYTES (32 * 1024)

struct fos_cr3 {
    FILE *f;
    mf_cr2_info_t info;
    mf_mem_tracker_t mem;
    mf_cr3_dec_t *dec;
    uint8_t *io;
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
    if (e != MF_ERR_NONE || !i->cr3) {
        *why = e == MF_ERR_NOCR2 ? "can't open the RAW file" : "not a full RAW: set RAW, not C-RAW";
        free(c);
        return NULL;
    }
    c->io = malloc(IO_BYTES);
    c->row = malloc((size_t)i->raw_w * 2);
    c->f = c->io && c->row ? fopen(path, "rb") : NULL;
    c->dec = c->f ? mf_cr3_open(c->f, i, c->io, IO_BYTES, &c->mem) : NULL;
    if (!c->dec) {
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
    *why = NULL;
    return c;
}

const uint16_t *fos_cr3_row(struct fos_cr3 *c) { return c && mf_cr3_next_row(c->dec, c->row) ? c->row : NULL; }

void fos_cr3_close(struct fos_cr3 *c) {
    if (!c) return;
    if (c->dec) mf_cr3_close(c->dec, &c->mem);
    if (c->f) fclose(c->f);
    if (c->row) free(c->row);
    if (c->io) free(c->io);
    free(c);
}
