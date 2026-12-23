#ifndef MFILM_CR3_H
#define MFILM_CR3_H

/* Canon CR3 (PowerShot SX70 HS): lossless RAW, one sensor row at a time, no floating point.
 * Built only with -DMF_WITH_CR3: no camera CHDK runs on writes CR3, so its module leaves it out.
 *
 * The RAW is an MP4 track. Its picture is cut in one or two tiles side by side, each with four
 * planes (R, G, G, B), and every plane of a tile is one independent stream. All of them are read
 * together, a line each, through a shared 32 KB file buffer.
 *
 * C-RAW (wavelet compressed, lossy) is refused with MF_ERR_RAW: the camera must be set to RAW.
 *
 * The format, and the line decoder this one follows, come from LibRaw's crx.cpp:
 *   Copyright (C) 2018-2019 Alexey Danilchenko
 *   Copyright (C) 2019-2026 Alex Tutubalin, LibRaw LLC
 * used here under the GNU LGPL 2.1, whose section 3 allows distribution under the GPL. */

#include "mfilm_cr2.h"

#include <stdio.h>

/* Fill info from an open CR3 (the caller has cleared it). */
mf_err_t mf_cr3_probe(FILE *f, mf_cr2_info_t *info);

typedef struct mf_cr3_dec mf_cr3_dec_t;

/* io / io_size: the file buffer, shared out between the streams. */
mf_cr3_dec_t *mf_cr3_open(FILE *f, const mf_cr2_info_t *info, uint8_t *io, size_t io_size, mf_mem_tracker_t *tr);
void mf_cr3_close(mf_cr3_dec_t *d, mf_mem_tracker_t *tr);
size_t mf_cr3_bytes(const mf_cr3_dec_t *d);
void mf_cr3_rewind(mf_cr3_dec_t *d);

/* The next sensor row (info->raw_w samples). Returns 1 on OK, 0 on a damaged or short file. */
int mf_cr3_next_row(mf_cr3_dec_t *d, uint16_t *row);

#endif /* MFILM_CR3_H */
