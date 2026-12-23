#include "mfilm_cr2.h"

#include "mfilm_div.h"
#ifdef MF_WITH_CR3
#include "mfilm_cr3.h"
#endif
#include "mfilm_tables.h"

#include <stdio.h>
#include <string.h>

/* -------------------------------------------------------------------------
 * Canon CR2 reader: TIFF header walk + streaming lossless JPEG (ITU T.81 SOF3)
 * ------------------------------------------------------------------------- */

#define CR2_IO_SIZE     32768u      /* file buffer: the RAW is read 32 KB at a time */
#define HUFF_FAST_BITS  9           /* codes up to 9 bits decode with one lookup */
#define OB_TOP_ROWS     16          /* rows above the picture used for the first black estimate */
static unsigned rd16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int read_at(FILE *f, uint32_t off, void *buf, size_t n) {
    if (fseek(f, (long)off, SEEK_SET) != 0) return 0;
    return fread(buf, 1, n, f) == n;
}

/* TIFF tag `want` in the IFD at `ifd`: its value (SHORT/LONG), or the offset of its data. */
static int tiff_tag(FILE *f, uint32_t ifd, unsigned want, uint32_t *value, uint32_t *count) {
    uint8_t n2[2], e[12];
    if (!ifd || !read_at(f, ifd, n2, 2)) return 0;
    unsigned n = rd16(n2);
    if (n == 0 || n > 512) return 0;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t at = ifd + 2u + 12u * i;
        if (!read_at(f, at, e, 12)) return 0;
        if (rd16(e) != want) continue;
        unsigned type = rd16(e + 2);
        uint32_t cnt = rd32(e + 4);
        if (count) *count = cnt;
        if (type == 3 && cnt <= 2) {
            *value = rd16(e + 8);
        } else if ((type == 2 || type == 7) && cnt <= 4) {
            *value = at + 8u;               /* small ASCII/UNDEFINED data sits in the entry itself */
        } else {
            *value = rd32(e + 8);
        }
        return 1;
    }
    return 0;
}

/* The 2 x 2 colour layout of each CFA, rows then columns: 0 = R, 1 = G, 2 = B */
static const uint8_t CFA_LAYOUT[4][2][2] = {
    { { 0, 1 }, { 1, 2 } },     /* MF_CFA_RGGB */
    { { 1, 2 }, { 0, 1 } },     /* MF_CFA_GBRG */
    { { 1, 0 }, { 2, 1 } },     /* MF_CFA_GRBG */
    { { 2, 1 }, { 1, 0 } }      /* MF_CFA_BGGR */
};

static mf_cfa_t cfa_shift(mf_cfa_t at_origin, int dy, int dx) {
    int o = ((unsigned)at_origin <= 3u) ? (int)at_origin : 0;
    for (int c = 0; c < 4; ++c) {
        int same = 1;
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x)
                if (CFA_LAYOUT[c][y][x] != CFA_LAYOUT[o][(y + dy) & 1][(x + dx) & 1]) same = 0;
        if (same) return (mf_cfa_t)c;
    }
    return MF_CFA_RGGB;
}

/* The lossless JPEG header up to the scan, read a marker at a time with small reads */
static mf_err_t probe_ljpeg(FILE *f, mf_cr2_info_t *info) {
    uint8_t m[4];
    uint32_t pos = info->ljpeg_off;
    if (!read_at(f, pos, m, 2) || m[0] != 0xFF || m[1] != 0xD8) return MF_ERR_RAW;
    pos += 2;
    int have_sof = 0;
    for (int guard = 0; guard < 64; ++guard) {
        if (!read_at(f, pos, m, 4) || m[0] != 0xFF) return MF_ERR_RAW;
        unsigned tag = m[1];
        unsigned len = ((unsigned)m[2] << 8) | m[3];
        if (len < 2) return MF_ERR_RAW;
        if (tag == 0xC3) {
            uint8_t s[24];
            if (len < 2 + 6 + 3 || len - 2 > sizeof(s) || !read_at(f, pos + 4, s, len - 2)) return MF_ERR_RAW;
            info->lj_high = (s[1] << 8) | s[2];
            info->lj_wide = (s[3] << 8) | s[4];
            info->lj_clrs = s[5];
            info->bits = s[0];
            if ((int)len - 2 < 6 + 3 * info->lj_clrs) return MF_ERR_RAW;
            /* sRAW / mRAW: the first component is sub-sampled; v0 needs the sensor's own samples */
            if ((((s[7] >> 4) * (s[7] & 15)) - 1) & 3) return MF_ERR_RAW;
            have_sof = 1;
        } else if (tag == 0xC0 || tag == 0xC1 || tag == 0xC2) {
            return MF_ERR_RAW;              /* a lossy JPEG is not a RAW */
        } else if (tag == 0xDA) {
            uint8_t s[16];
            if (len - 2 > sizeof(s) || !read_at(f, pos + 4, s, len - 2)) return MF_ERR_RAW;
            unsigned ns = s[0];
            if (ns < 1 || ns > 4 || len < 2 + 1 + 2 * ns + 3) return MF_ERR_RAW;
            info->lj_psv = s[1 + 2 * ns];
            info->lj_pt = s[3 + 2 * ns] & 15;
            return have_sof ? MF_ERR_NONE : MF_ERR_RAW;
        }
        pos += 2u + len;
        if (pos >= info->ljpeg_end) return MF_ERR_RAW;
    }
    return MF_ERR_RAW;
}

/* -------------------------------------------------------------------------
 * CHDK DNG header
 * ------------------------------------------------------------------------- */

/* sRGB (D65) -> XYZ in Q13: XYZ_RGB of tools/gen_tables.py */
static const int32_t XYZ_RGB_Q13[3][3] = {
    { 3379, 2929, 1478 }, { 1742, 5859, 591 }, { 158, 976, 7784 }
};

/* DNG ColorMatrix1 (XYZ -> camera, 9 SRATIONAL) -> camera RGB -> linear sRGB in Q12 and the daylight
 * balance, as camera_entry() in tools/gen_tables.py does in floating point. Returns 0 (nothing
 * written) when the matrix is missing or cannot be used. */
static int dng_colour(const uint8_t *t, int32_t matrix_q12[3][3], int32_t daylight_q12[3]) {
    int64_t v[9], max = 0;
    for (int i = 0; i < 9; ++i) {
        int32_t num = (int32_t)rd32(t + 8 * i), den = (int32_t)rd32(t + 8 * i + 4);
        if (den <= 0) return 0;
        v[i] = mf_sdiv64_32((int64_t)num * (1 << 20), (uint32_t)den);
        int64_t a = v[i] < 0 ? -v[i] : v[i];
        if (a > max) max = a;
    }
    if (max == 0) return 0;
    /* The scale cancels out below (CHDK's ports use any denominator): bring the largest value to
     * 14 bits, so that three products with Q13 stay in 32 */
    int down = 0, up = 0;
    while ((max >> down) >= 16384) ++down;
    while (down == 0 && (max << up) < 8192) ++up;
    int32_t m[3][3];
    int32_t sum[3];
    for (int i = 0; i < 3; ++i) {
        int32_t row[3];
        sum[i] = 0;
        for (int j = 0; j < 3; ++j) {
            row[j] = 0;
            for (int k = 0; k < 3; ++k) {
                int32_t x = (int32_t)((v[3 * i + k] * (1 << up)) >> down);
                row[j] += x * XYZ_RGB_Q13[k][j];
            }
            row[j] >>= 2;
            sum[i] += row[j];
        }
        if (sum[i] < 65536) return 0;               /* no response to white: not a camera matrix */
        for (int j = 0; j < 3; ++j) {
            int64_t q = mf_sdiv64_32((int64_t)row[j] * 16384, (uint32_t)sum[i]);
            if (q > 65535 || q < -65535) return 0;
            m[i][j] = (int32_t)q;                    /* Q14, each row adds up to 1 */
        }
    }
    int32_t cof[3][3];                              /* adjugate, Q14 */
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, d = (i + 2) % 3;
            cof[i][j] = (int32_t)(((int64_t)m[a][c] * m[b][d] - (int64_t)m[a][d] * m[b][c]) >> 14);
        }
    int32_t det = (int32_t)(((int64_t)m[0][0] * cof[0][0] + (int64_t)m[0][1] * cof[1][0] +
                             (int64_t)m[0][2] * cof[2][0]) >> 14);
    if (det < 256) return 0;
    int32_t out[3][3];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            int64_t q = mf_sdiv64_32((int64_t)cof[i][j] * 4096, (uint32_t)det);
            if (q > 32767 || q < -32767) return 0;  /* light_px sums three of these x Q12 */
            out[i][j] = (int32_t)q;
        }
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) matrix_q12[i][j] = out[i][j];
        daylight_q12[i] = (int32_t)mf_udiv64_32((uint64_t)(uint32_t)sum[1] * 4096u, (uint32_t)sum[i]);
    }
    return 1;
}

/* n LONG values of a tag whose data sits outside the entry */
static int tiff_longs(FILE *f, uint32_t ifd, unsigned want, uint32_t *out, uint32_t n) {
    uint32_t at = 0, cnt = 0;
    uint8_t b[16];
    if (n > 4 || !tiff_tag(f, ifd, want, &at, &cnt) || cnt != n || !read_at(f, at, b, 4u * n)) return 0;
    for (uint32_t i = 0; i < n; ++i) out[i] = rd32(b + 4 * i);
    return 1;
}

/* A DNG as CHDK writes it: IFD0 (model, colour) and one SubIFD with the uncompressed RAW */
static mf_err_t probe_dng(FILE *f, uint32_t ifd0, mf_cr2_info_t *info) {
    uint32_t sub = 0, cnt = 0, v = 0, w = 0, h = 0, bits = 0, size = 0;
    if (!tiff_tag(f, ifd0, 0x014A, &sub, &cnt) || cnt != 1) return MF_ERR_RAW;
    if (!tiff_tag(f, sub, 0x0103, &v, NULL) || v != 1) return MF_ERR_RAW;           /* uncompressed */
    if (!tiff_tag(f, sub, 0x0106, &v, NULL) || v != 0x8023) return MF_ERR_RAW;      /* CFA */
    if (!tiff_tag(f, sub, 0x0100, &w, NULL) || !tiff_tag(f, sub, 0x0101, &h, NULL) ||
        !tiff_tag(f, sub, 0x0102, &bits, NULL) || !tiff_tag(f, sub, 0x0117, &size, NULL) ||
        !tiff_tag(f, sub, 0x0111, &info->ljpeg_off, NULL) || info->ljpeg_off == 0) return MF_ERR_RAW;
    if ((bits != 10 && bits != 12 && bits != 14) || w == 0 || w > (uint32_t)MF_CR2_MAX_WIDTH || h == 0 ||
        h > (uint32_t)MF_CR2_MAX_WIDTH || (w * bits) % 8u || size < w * bits / 8u * h) return MF_ERR_RAW;
    info->packed = 1;
    info->raw_w = (int)w;
    info->raw_h = (int)h;
    info->bits = (int)bits;
    info->ljpeg_end = info->ljpeg_off + size;
    info->lj_psv = 1;

    /* The picture: DefaultCrop inside ActiveArea (top, left, bottom, right), on whole Bayer blocks */
    uint32_t act[4], org[2], siz[2];
    if (!tiff_longs(f, sub, 0xC68D, act, 4) || !tiff_longs(f, sub, 0xC61F, org, 2) ||
        !tiff_longs(f, sub, 0xC620, siz, 2)) return MF_ERR_RAW;
    if (act[0] >= h || act[1] >= w || org[0] >= w || org[1] >= h || siz[0] > w || siz[1] > h ||
        act[1] + org[0] + siz[0] > w || act[0] + org[1] + siz[1] > h || siz[0] < 66 || siz[1] < 66) return MF_ERR_RAW;
    info->crop_l = (int)(act[1] + org[0]);
    info->crop_t = (int)(act[0] + org[1]);
    info->crop_w = (int)siz[0];
    info->crop_h = (int)siz[1];
    if (info->crop_l & 1) { info->crop_l++; info->crop_w--; }
    if (info->crop_t & 1) { info->crop_t++; info->crop_h--; }
    info->crop_w &= ~1;
    info->crop_h &= ~1;

    /* CFAPattern: four bytes, 0 = R, 1 = G, 2 = B, from the corner of the active area */
    if (!tiff_tag(f, sub, 0x828E, &v, &cnt) || cnt != 4) return MF_ERR_RAW;
    int cfa = -1;
    for (int c = 0; c < 4; ++c)
        if (v == ((uint32_t)CFA_LAYOUT[c][0][0] | ((uint32_t)CFA_LAYOUT[c][0][1] << 8) |
                  ((uint32_t)CFA_LAYOUT[c][1][0] << 16) | ((uint32_t)CFA_LAYOUT[c][1][1] << 24))) cfa = c;
    if (cfa < 0) return MF_ERR_RAW;
    info->cfa = cfa_shift((mf_cfa_t)cfa, (info->crop_t - (int)act[0]) & 1, (info->crop_l - (int)act[1]) & 1);

    /* Black and white: CHDK's numbers; the masked columns refine the black as for a CR2 */
    const int full = (1 << info->bits) - 1;
    info->white = tiff_tag(f, sub, 0xC61D, &v, NULL) && v > 0 && v <= (uint32_t)full ? (int)v : full;
    info->black_default = tiff_tag(f, sub, 0xC61A, &v, NULL) && v < (uint32_t)info->white / 2u
                              ? (int)v : (1 << (info->bits - 5)) - 1;
    info->ob_l = 4;
    info->ob_r = (int)act[1] / 2;
    if (info->ob_r - info->ob_l < 8 || info->crop_l < (int)act[1]) info->ob_r = info->ob_l;

    /* Colour */
    uint8_t t[72];
    int32_t mat[3][3], day[3];
    info->wb_q12[0] = 8192; info->wb_q12[1] = 4096; info->wb_q12[2] = 6144;
    if (tiff_tag(f, ifd0, 0xC621, &v, &cnt) && cnt == 9 && read_at(f, v, t, 72) && dng_colour(t, mat, day)) {
        info->known_camera = 1;
        for (int i = 0; i < 3; ++i) {
            info->wb_q12[i] = day[i];
            for (int j = 0; j < 3; ++j) info->matrix_q12[i][j] = mat[i][j];
        }
    } else {
        for (int i = 0; i < 3; ++i) info->matrix_q12[i][i] = 4096;
    }
    /* AsShotNeutral is 1 / gain; CHDK writes 1000 / Canon's own multiplier for each channel */
    if (tiff_tag(f, ifd0, 0xC628, &v, &cnt) && cnt == 3 && read_at(f, v, t, 24)) {
        uint32_t num = rd32(t), g[3];
        for (int i = 0; i < 3; ++i) g[i] = rd32(t + 8 * i) == num && num ? rd32(t + 8 * i + 4) : 0u;
        if (g[1] >= 64u && g[1] <= 65535u && g[0] >= g[1] / 4u && g[0] <= g[1] * 8u && g[2] >= g[1] / 4u &&
            g[2] <= g[1] * 8u) {
            info->wb_from_camera = 1;
            for (int i = 0; i < 3; ++i) info->wb_q12[i] = (int)mf_udiv64_32((uint64_t)g[i] * 4096u + g[1] / 2u, g[1]);
        }
    }
    return MF_ERR_NONE;
}

/* Colour from the camera's own table entry, or identity for a camera not in it (NULL) */
static const mf_camera_color_t *camera_colour(mf_cr2_info_t *info) {
    const mf_camera_color_t *cam = NULL;
    for (int i = 0; i < MF_CAMERA_COUNT; ++i) {
        if (strcmp(info->model, MF_CAMERAS[i].model) == 0) cam = &MF_CAMERAS[i];
    }
    mf_cfa_t origin = MF_CFA_RGGB;
    if (cam) {
        info->known_camera = 1;
        origin = (mf_cfa_t)cam->cfa_at_origin;
        /* nominal black at the file's precision: ~128 on the 12-bit DIGIC 4 / 5 PowerShots, 512 on
         * the 12-bit G7 X, 2048 / 512 on the 14-bit G5 X / G1 X */
        info->black_default = cam->black_bits <= info->bits ? cam->black << (info->bits - cam->black_bits)
                                                             : cam->black >> (cam->black_bits - info->bits);
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) info->matrix_q12[r][c] = cam->rgb_cam_q12[r][c];
    } else {
        for (int r = 0; r < 3; ++r) info->matrix_q12[r][r] = 4096;
    }
    info->cfa = cfa_shift(origin, info->crop_t & 1, info->crop_l & 1);
    return cam;
}

/* What follows from the crop and the precision: whole Bayer blocks, masked columns, white, black */
static int settle_layout(mf_cr2_info_t *info) {
    if (info->crop_l & 1) { info->crop_l++; info->crop_w--; }
    if (info->crop_t & 1) { info->crop_t++; info->crop_h--; }
    info->crop_w &= ~1;
    info->crop_h &= ~1;
    if (info->crop_w < 64 || info->crop_h < 64) return 0;

    /* Masked columns left of the picture, well clear of it */
    info->ob_l = 4;
    info->ob_r = info->crop_l / 2;
    if (info->ob_r - info->ob_l < 8) info->ob_r = info->ob_l;     /* none: the default black is used */

    info->white = (1 << info->bits) - 1;
    info->black_default = 1 << (info->bits - 3);
    return 1;
}

static void default_wb(mf_cr2_info_t *info, const mf_camera_color_t *cam) {
    if (cam) {
        for (int c = 0; c < 3; ++c) info->wb_q12[c] = cam->daylight_q12[c];
    } else {
        info->wb_q12[0] = 8192; info->wb_q12[1] = 4096; info->wb_q12[2] = 6144;
    }
}

mf_err_t mf_cr2_probe(const char *path, mf_cr2_info_t *info) {
    if (!info) return MF_ERR_RAW;
    memset(info, 0, sizeof(*info));
    if (!path || !path[0]) return MF_ERR_NOCR2;
    FILE *f = fopen(path, "rb");
    if (!f) return MF_ERR_NOCR2;

    mf_err_t err = MF_ERR_RAW;
    uint8_t h[16];
    uint32_t v = 0, cnt = 0;
    if (!read_at(f, 0, h, sizeof(h))) goto done;
#ifdef MF_WITH_CR3
    if (memcmp(h + 4, "ftypcrx ", 8) == 0) {
        err = mf_cr3_probe(f, info);
        if (err == MF_ERR_NONE && !settle_layout(info)) err = MF_ERR_RAW;
        if (err == MF_ERR_NONE) {
            const mf_camera_color_t *known = camera_colour(info);
            if (!info->wb_from_camera) default_wb(info, known);
        }
        goto done;
    }
#endif
    if (h[0] != 'I' || h[1] != 'I' || h[2] != 42 || h[3] != 0) goto done;
    const int is_cr2 = h[8] == 'C' && h[9] == 'R';
    if (!is_cr2 && !tiff_tag(f, rd32(h + 4), 0xC612, &v, NULL)) goto done;      /* DNGVersion */
    uint32_t ifd0 = rd32(h + 4), raw_ifd = rd32(h + 12);

    /* Model (IFD0 0x0110) */
    if (tiff_tag(f, ifd0, 0x0110, &v, &cnt) && cnt > 0) {
        size_t n = cnt < MF_CR2_MODEL_LEN ? (size_t)cnt : (size_t)MF_CR2_MODEL_LEN - 1;
        if (read_at(f, v, info->model, n)) {
            info->model[n] = '\0';
            for (size_t i = strlen(info->model); i > 0 && (info->model[i - 1] == ' '); --i) info->model[i - 1] = '\0';
        } else {
            info->model[0] = '\0';
        }
    }
    info->orientation = tiff_tag(f, ifd0, 0x0112, &v, NULL) ? (int)v : 1;

    if (!is_cr2) {
        err = probe_dng(f, ifd0, info);
        goto done;
    }

    /* Canon maker note: SensorInfo (0x00E0) and ColorData (0x4001) */
    uint32_t exif = 0, mn = 0, si = 0, cd = 0, si_cnt = 0, cd_cnt = 0;
    if (!tiff_tag(f, ifd0, 0x8769, &exif, NULL) || !tiff_tag(f, exif, 0x927C, &mn, NULL)) goto done;
    if (!tiff_tag(f, mn, 0x00E0, &si, &si_cnt) || si_cnt < 9) goto done;
    uint8_t s[18];
    if (!read_at(f, si, s, sizeof(s))) goto done;
    uint32_t sensor_w = rd16(s + 2);
    int crop_l = (int)rd16(s + 10), crop_t = (int)rd16(s + 12);
    int crop_r = (int)rd16(s + 14), crop_b = (int)rd16(s + 16);

    int wb_ok = 0, wr = 0, wg = 0, wb = 0;
    if (tiff_tag(f, mn, 0x4001, &cd, &cd_cnt) && cd_cnt > 75) {
        /* As-shot R, G, G, B: index 71 in the 5120-value block (PowerShot G5 X / G7 X / G15, checked
         * against LibRaw on CC0 samples), index 63 on the EOS layouts M-Film already reads. */
        uint32_t idx = (cd_cnt == 5120u) ? 71u : 63u;
        uint8_t w[8];
        if (read_at(f, cd + 2u * idx, w, 8)) {
            int r = (int)rd16(w), g = (int)rd16(w + 2), g2 = (int)rd16(w + 4), b = (int)rd16(w + 6);
            if (g == g2 && g >= 512 && g <= 4096 && r * 4 >= g && r <= g * 8 && b * 4 >= g && b <= g * 8) {
                wb_ok = 1; wr = r; wg = g; wb = b;
            }
        }
    }

    /* Raw IFD (#3): strip, length, cr2_slice */
    if (!tiff_tag(f, raw_ifd, 0x0111, &info->ljpeg_off, NULL) || info->ljpeg_off == 0) goto done;
    uint32_t len = 0;
    info->ljpeg_end = tiff_tag(f, raw_ifd, 0x0117, &len, NULL) && len > 0 ? info->ljpeg_off + len : 0xFFFFFFFFu;
    uint32_t sl = 0, sl_cnt = 0;
    if (tiff_tag(f, raw_ifd, 0xC640, &sl, &sl_cnt) && sl_cnt == 3) {
        uint8_t q[6];
        if (read_at(f, sl, q, 6)) {
            info->slices[0] = (int)rd16(q);
            info->slices[1] = (int)rd16(q + 2);
            info->slices[2] = (int)rd16(q + 4);
        }
    }
    info->sliced = info->slices[0] != 0;

    err = probe_ljpeg(f, info);
    if (err != MF_ERR_NONE) goto done;
    err = MF_ERR_RAW;
    info->bits -= info->lj_pt;
    if (info->bits < 8 || info->bits > 16 || info->lj_clrs < 1 || info->lj_clrs > 4 ||
        info->lj_wide < 1 || info->lj_high < 1 || info->lj_psv < 1 || info->lj_psv > 7) goto done;
    if ((uint32_t)info->lj_wide * (uint32_t)info->lj_clrs > (uint32_t)MF_CR2_MAX_WIDTH) goto done;

    /* The sensor as stored. Unsigned math: cr2_slice values come from the file (up to 65535 each).
     * Unsliced: rows as wide as SensorInfo says, as LibRaw reads them (the G16 writes a cr2_slice
     * of [0, 0, 4176] for its 4192-sample rows, so that tag is not used here). */
    {
        uint32_t total = (uint32_t)info->lj_wide * (uint32_t)info->lj_clrs * (uint32_t)info->lj_high;
        uint32_t w;
        if (info->sliced) {
            const uint32_t n = (uint32_t)info->slices[0], sw = (uint32_t)info->slices[1];
            const uint32_t lw = (uint32_t)info->slices[2], clrs = (uint32_t)info->lj_clrs;
            /* each strip row is whole lossless JPEG columns; the strips need predictor 1 (all
             * Canon files use it), which carries no state from the row above */
            if (n + 1u > (uint32_t)MF_CR2_MAX_SLICES || sw == 0 || lw == 0 || sw % clrs || lw % clrs ||
                info->lj_psv != 1) goto done;
            w = n * sw + lw;
            if (sensor_w && w != sensor_w) goto done;
        } else {
            w = sensor_w ? sensor_w : (uint32_t)info->lj_wide * (uint32_t)info->lj_clrs;
        }
        if (w == 0 || w > (uint32_t)MF_CR2_MAX_WIDTH || total % w) goto done;
        info->raw_w = (int)w;
        info->raw_h = (int)(total / w);
    }
    if (info->raw_w % info->lj_clrs) goto done;

    /* The picture: Canon's crop, aligned to whole 2 x 2 Bayer blocks */
    if (crop_r <= crop_l || crop_b <= crop_t || crop_r >= info->raw_w || crop_b >= info->raw_h) goto done;
    info->crop_l = crop_l;
    info->crop_t = crop_t;
    info->crop_w = crop_r - crop_l + 1;
    info->crop_h = crop_b - crop_t + 1;
    if (!settle_layout(info)) goto done;

    /* Colour: the camera's own matrix and daylight, or identity for a camera not in the table */
    const mf_camera_color_t *cam = camera_colour(info);

    if (wb_ok) {
        info->wb_from_camera = 1;
        info->wb_q12[0] = (int)(((uint32_t)wr * 4096u + (uint32_t)wg / 2u) / (uint32_t)wg);
        info->wb_q12[1] = 4096;
        info->wb_q12[2] = (int)(((uint32_t)wb * 4096u + (uint32_t)wg / 2u) / (uint32_t)wg);
    } else {
        default_wb(info, cam);
    }
    err = MF_ERR_NONE;

done:
    fclose(f);
    return err;
}

/* -------------------------------------------------------------------------
 * Stream decoder
 * ------------------------------------------------------------------------- */

typedef struct {
    uint16_t fast[1u << HUFF_FAST_BITS];    /* (len << 8) | symbol; 0 = a longer code */
    int32_t maxcode[18];
    int32_t valoff[17];                     /* index of the first value of a length, minus its first code */
    uint8_t vals[256];
    int defined;
} huff_t;

/* A place in the scan and the decoder state there. A sliced file has one cursor per strip. */
typedef struct {
    /* file buffer (a share of the reader's 32 KB) */
    uint8_t *io;
    size_t io_cap, io_len, io_pos;
    uint32_t file_pos;                      /* file offset of the byte after the buffer */
    /* bit reader */
    uint32_t bitbuf;
    int nbits;
    int at_marker;
    int pad_bits;                           /* zero bits added after a marker (the low end of bitbuf) */
    /* lossless JPEG position and predictors */
    int lj_row, lj_col;
    int vpred[4], last[4];
} cursor_t;

struct mf_cr2_reader {
    FILE *fp;
    mf_cr2_info_t info;
    size_t bytes;
    uint8_t *io;                            /* CR2_IO_SIZE, shared out between the cursors */
    uint32_t scan_start;
    int failed;
    /* lossless JPEG */
    huff_t huff[4];
    int comp_tab[4];
    int bits, psv, clrs, lj_w;
    uint16_t *lj_cur, *lj_prev;             /* only for predictors 2..7 (unsliced files) */
    /* strips: cursor k reads strip k; start[k] is where strip k begins (found once) */
    int ncur;
    cursor_t cur[MF_CR2_MAX_SLICES];
    cursor_t start[MF_CR2_MAX_SLICES];
    int starts_known;
    /* sensor rows */
    uint16_t *raw_row;
    int raw_y;                              /* row now in raw_row (-1: none yet) */
    int pk_have, pk_next;                   /* DNG: rows in io, and the next one to unpack */
    int pass;
#ifdef MF_WITH_CR3
    mf_cr3_dec_t *cr3;
#endif
    /* black level from the masked columns */
    uint64_t ob_sum, top_sum;
    uint32_t ob_n, top_n;
    long clamped;
};

static int build_huff(huff_t *h, const uint8_t *counts, const uint8_t *vals, int nvals) {
    memset(h, 0, sizeof(*h));
    if (nvals > 256) return 0;
    for (int i = 0; i < nvals; ++i)
        if (vals[i] > 16) return 0;
    memcpy(h->vals, vals, (size_t)nvals);
    int code = 0, k = 0;
    for (int len = 1; len <= 16; ++len) {
        int n = counts[len - 1];
        if (code + n > (1 << len)) return 0;
        h->valoff[len] = k - code;
        for (int i = 0; i < n; ++i, ++k, ++code) {
            if (len <= HUFF_FAST_BITS) {
                int shift = HUFF_FAST_BITS - len;
                for (int j = 0; j < (1 << shift); ++j)
                    h->fast[(code << shift) | j] = (uint16_t)((len << 8) | vals[k]);
            }
        }
        h->maxcode[len] = n ? code - 1 : -1;
        code <<= 1;
    }
    h->maxcode[17] = 0x7FFFFFFF;
    h->defined = 1;
    return 1;
}

static int next_byte(mf_cr2_reader_t *r, cursor_t *k) {
    if (k->io_pos >= k->io_len) {
        uint32_t want = (uint32_t)k->io_cap;
        if (r->info.ljpeg_end != 0xFFFFFFFFu) {
            if (k->file_pos >= r->info.ljpeg_end) { r->failed = 1; return 0; }
            if (r->info.ljpeg_end - k->file_pos < want) want = r->info.ljpeg_end - k->file_pos;
        }
        if (fseek(r->fp, (long)k->file_pos, SEEK_SET) != 0) { r->failed = 1; return 0; }
        size_t n = fread(k->io, 1, want, r->fp);
        if (n == 0) { r->failed = 1; return 0; }
        k->file_pos += (uint32_t)n;
        k->io_len = n;
        k->io_pos = 0;
    }
    return k->io[k->io_pos++];
}

/* At least 25 bits in the buffer. Byte stuffing (FF 00) is removed; at a marker zeros follow.
 * The zeros are counted in pad_bits so that a code reaching into them is caught (take_bits). */
static void fill_bits(mf_cr2_reader_t *r, cursor_t *k) {
    while (k->nbits <= 24) {
        unsigned b = 0;
        if (!k->at_marker) {
            b = (unsigned)next_byte(r, k);
            if (b == 0xFF) {
                unsigned b2 = (unsigned)next_byte(r, k);
                if (b2 != 0x00) { k->at_marker = 1; b = 0; }
            }
        }
        if (k->at_marker) k->pad_bits += 8;
        k->bitbuf = (k->bitbuf << 8) | b;
        k->nbits += 8;
    }
}

/* Drop n decoded bits. A marker (EOI, RST, ...) inside the picture data means the scan ended early:
 * the codes would come from the padding zeros, so the file is reported as unreadable (E-RAW). */
static void take_bits(mf_cr2_reader_t *r, cursor_t *k, int n) {
    k->nbits -= n;
    if (k->at_marker && k->nbits < k->pad_bits) r->failed = 1;
}

static int huff_diff(mf_cr2_reader_t *r, cursor_t *k, const huff_t *h) {
    fill_bits(r, k);
    unsigned peek = (k->bitbuf >> (k->nbits - HUFF_FAST_BITS)) & ((1u << HUFF_FAST_BITS) - 1u);
    unsigned e = h->fast[peek];
    int len, sym;
    if (e) {
        len = (int)(e >> 8);
        sym = (int)(e & 0xFF);
    } else {
        int code16 = (int)((k->bitbuf >> (k->nbits - 16)) & 0xFFFFu);
        int code = 0;
        for (len = HUFF_FAST_BITS + 1; len <= 16; ++len) {
            code = code16 >> (16 - len);
            if (code <= h->maxcode[len]) break;
        }
        if (len > 16) { r->failed = 1; return 0; }
        int at = h->valoff[len] + code;
        if (at < 0 || at > 255) { r->failed = 1; return 0; }
        sym = h->vals[at];
    }
    take_bits(r, k, len);
    if (r->failed || sym == 0) return 0;
    if (sym == 16) return -32768;
    fill_bits(r, k);
    int v = (int)((k->bitbuf >> (k->nbits - sym)) & ((1u << sym) - 1u));
    take_bits(r, k, sym);
    if (r->failed) return 0;
    if (!(v >> (sym - 1))) v -= (1 << sym) - 1;
    return v;
}

/* Put cursor k back at a saved place: the buffer is read again from the saved byte on */
static void cursor_restore(cursor_t *k, const cursor_t *at) {
    uint8_t *io = k->io;
    size_t cap = k->io_cap;
    *k = *at;
    k->io = io;
    k->io_cap = cap;
    k->io_len = k->io_pos = 0;
}

/* Cursor k's place as a restorable copy: the next byte to read becomes the file offset */
static void cursor_save(const cursor_t *k, cursor_t *at) {
    *at = *k;
    at->file_pos = k->file_pos - (uint32_t)(k->io_len - k->io_pos);
    at->io = NULL;
    at->io_cap = at->io_len = at->io_pos = 0;
}

static void reset_stream(mf_cr2_reader_t *r) {
    r->failed = 0;
    r->raw_y = -1;
    r->pk_have = r->pk_next = 0;
#ifdef MF_WITH_CR3
    if (r->cr3) mf_cr3_rewind(r->cr3);
#endif
    cursor_restore(&r->cur[0], &r->start[0]);
    if (r->starts_known)
        for (int s = 1; s < r->ncur; ++s) cursor_restore(&r->cur[s], &r->start[s]);
}

/* x >> 1 as ITU T.81 means it (an arithmetic shift), without relying on how C shifts a negative */
static int half_floor(int x) {
    return x >= 0 ? x >> 1 : -((-x + 1) >> 1);
}

/* Decode the next `count` samples (whole lossless JPEG columns) of cursor k's stream into out
 * (NULL: decode and drop them) */
static int decode_run(mf_cr2_reader_t *r, cursor_t *k, uint16_t *out, int count) {
    const int wide = r->info.lj_wide;
    const int clrs = r->clrs;
    const int maxv = (1 << r->bits) - 1;
    for (int fill = 0; fill < count; fill += clrs) {
        if (k->lj_col >= wide) {
            k->lj_col = 0;
            k->lj_row++;
            if (k->lj_row >= r->info.lj_high) { r->failed = 1; return 0; }
            if (r->lj_cur) { uint16_t *t = r->lj_prev; r->lj_prev = r->lj_cur; r->lj_cur = t; }
        }
        const int col = k->lj_col;
        for (int c = 0; c < clrs; ++c) {
            int diff = huff_diff(r, k, &r->huff[r->comp_tab[c]]);
            if (r->failed) return 0;
            int pred;
            if (col == 0) {
                pred = k->vpred[c];
                k->vpred[c] += diff;
            } else {
                pred = k->last[c];
            }
            if (r->psv != 1 && k->lj_row > 0 && col > 0) {
                int idx = col * clrs + c;
                int up = r->lj_prev[idx], ul = r->lj_prev[idx - clrs];
                switch (r->psv) {
                    case 2: pred = up; break;
                    case 3: pred = ul; break;
                    case 4: pred = pred + up - ul; break;
                    case 5: pred = pred + half_floor(up - ul); break;
                    case 6: pred = up + half_floor(pred - ul); break;
                    case 7: pred = half_floor(pred + up); break;
                    default: break;
                }
            }
            int val = pred + diff;
            if (val < 0 || val > maxv) {
                r->clamped++;
                val = val < 0 ? 0 : maxv;
            }
            k->last[c] = val;
            if (r->lj_cur) r->lj_cur[col * clrs + c] = (uint16_t)val;
            if (out) out[fill + c] = (uint16_t)val;
        }
        k->lj_col++;
    }
    return 1;
}

/* Sliced file: decode strips 0 .. n-1 once, top to bottom, and keep where each next strip
 * begins. Costs one decode of those strips (half the scan for 2 strips), on the first row read. */
static int find_strip_starts(mf_cr2_reader_t *r) {
    cursor_t *k = &r->cur[0];
    long clamped = r->clamped;
    for (int s = 1; s < r->ncur; ++s) {
        for (int y = 0; y < r->info.raw_h; ++y)
            if (!decode_run(r, k, NULL, r->info.slices[1])) return 0;
        cursor_save(k, &r->start[s]);
    }
    r->clamped = clamped;                   /* counted again when the rows are read */
    for (int s = 0; s < r->ncur; ++s) cursor_restore(&r->cur[s], &r->start[s]);
    r->starts_known = 1;
    return 1;
}

/* DNG: the next row, bits packed most significant first. The file is read as many whole rows at a
 * time as the 32 KB buffer holds. */
static int unpack_raw_row(mf_cr2_reader_t *r) {
    const int bits = r->info.bits, w = r->info.raw_w;
    const size_t rowb = (size_t)w * (size_t)bits / 8u;
    if (r->pk_next >= r->pk_have) {
        int want = (int)(CR2_IO_SIZE / rowb), left = r->info.raw_h - (r->raw_y + 1);
        if (want > left) want = left;
        if (want < 1) return 0;
        if (r->raw_y < 0 && fseek(r->fp, (long)r->info.ljpeg_off, SEEK_SET) != 0) return 0;
        if (fread(r->io, 1, (size_t)want * rowb, r->fp) != (size_t)want * rowb) return 0;
        r->pk_have = want;
        r->pk_next = 0;
    }
    const uint8_t *p = r->io + (size_t)r->pk_next++ * rowb;
    uint16_t *o = r->raw_row;
    if (bits == 12) {
        for (const uint8_t *end = p + rowb; p + 3 <= end; p += 3) {
            *o++ = (uint16_t)((p[0] << 4) | (p[1] >> 4));
            *o++ = (uint16_t)(((p[1] & 15) << 8) | p[2]);
        }
        return 1;
    }
    uint32_t acc = 0;
    int n = 0;
    for (int x = 0; x < w; ++x) {
        while (n < bits) { acc = (acc << 8) | *p++; n += 8; }
        n -= bits;
        *o++ = (uint16_t)((acc >> n) & ((1u << bits) - 1u));
    }
    return 1;
}

/* Decode the next sensor row into raw_row: unsliced, the stream in order; sliced, one strip row
 * from each cursor, side by side */
static int decode_raw_row(mf_cr2_reader_t *r) {
    if (r->info.packed) return unpack_raw_row(r);
#ifdef MF_WITH_CR3
    if (r->cr3) return mf_cr3_next_row(r->cr3, r->raw_row);
#endif
    if (r->ncur == 1) return decode_run(r, &r->cur[0], r->raw_row, r->info.raw_w);
    if (!r->starts_known && !find_strip_starts(r)) return 0;
    const int sw = r->info.slices[1];
    for (int s = 0; s < r->ncur; ++s) {
        int w = (s < r->ncur - 1) ? sw : r->info.slices[2];
        if (!decode_run(r, &r->cur[s], r->raw_row + s * sw, w)) return 0;
    }
    return 1;
}

static void measure_black(mf_cr2_reader_t *r, int y) {
    const mf_cr2_info_t *in = &r->info;
    if (r->pass != 1 || in->ob_r <= in->ob_l) return;
    int top = y >= in->crop_t - OB_TOP_ROWS && y < in->crop_t;
    int pic = y >= in->crop_t && y < in->crop_t + in->crop_h;
    if (!top && !pic) return;
    uint32_t s = 0;
    for (int x = in->ob_l; x <= in->ob_r; ++x) s += r->raw_row[x];
    uint32_t n = (uint32_t)(in->ob_r - in->ob_l + 1);
    if (top) { r->top_sum += s; r->top_n += n; }
    else     { r->ob_sum += s;  r->ob_n += n; }
}

static int src_read_row(void *ctx, int y, uint16_t *row_buf) {
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)ctx;
    if (!r || y < 0 || y >= r->info.crop_h) return 0;
    int target = r->info.crop_t + y;
    if (target < r->raw_y) return 0;            /* rows only go forward within a pass */
    while (r->raw_y < target) {
        if (!decode_raw_row(r)) return 0;
        r->raw_y++;
        measure_black(r, r->raw_y);
    }
    memcpy(row_buf, r->raw_row + r->info.crop_l, (size_t)r->info.crop_w * sizeof(uint16_t));
    return 1;
}

static int src_rewind(void *ctx) {
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)ctx;
    if (!r) return 0;
    reset_stream(r);
    r->pass++;
    return 1;
}

static int src_black_q4(void *ctx) {
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)ctx;
    const mf_cr2_info_t *in = &r->info;
    int def = in->black_default * 16;
    int b;
    if (r->ob_n >= 256u)       b = (int)mf_udiv64_32(r->ob_sum * 16u + r->ob_n / 2u, r->ob_n);
    else if (r->top_n >= 64u)  b = (int)mf_udiv64_32(r->top_sum * 16u + r->top_n / 2u, r->top_n);
    else                       return def;
    /* not believable (light in the mask, a bias strip): fall back to the nominal black */
    int tol = (in->white / 256 > 8 ? in->white / 256 : 8) * 16;
    if (b < 0 || b > in->white * 8 || b - def > tol || def - b > tol) return def;
    return b;
}

mf_err_t mf_cr2_reader_open(mf_cr2_reader_t **out, const char *path, const mf_cr2_info_t *info,
                            mf_mem_tracker_t *tr) {
    if (!out || !info) return MF_ERR_RAW;
    *out = NULL;
    const int ncur = info->sliced ? info->slices[0] + 1 : 1;
    if (ncur < 1 || ncur > MF_CR2_MAX_SLICES || (ncur > 1 && info->lj_psv != 1)) return MF_ERR_RAW;
    mf_cr2_reader_t *r = (mf_cr2_reader_t *)mf_mem_alloc(tr, sizeof(*r));
    if (!r) return MF_ERR_MEM;
    r->bytes = sizeof(*r);
    r->info = *info;
    r->clrs = info->lj_clrs;
    r->lj_w = info->lj_wide * info->lj_clrs;
    r->psv = info->lj_psv;
    r->bits = info->bits;
    r->ncur = ncur;
    mf_err_t err = MF_ERR_MEM;

    r->io = (uint8_t *)mf_mem_alloc(tr, CR2_IO_SIZE);
    r->raw_row = (uint16_t *)mf_mem_alloc(tr, (size_t)info->raw_w * sizeof(uint16_t));
    if (r->io) r->bytes += CR2_IO_SIZE;
    if (r->raw_row) r->bytes += (size_t)info->raw_w * sizeof(uint16_t);
    if (!r->io || !r->raw_row) goto fail;
    /* the file buffer, shared out: 32 KB for one cursor, 16 KB each for two */
    for (int s = 0; s < ncur; ++s) {
        r->cur[s].io_cap = (CR2_IO_SIZE / (unsigned)ncur) & ~15u;
        r->cur[s].io = r->io + (size_t)s * r->cur[s].io_cap;
    }
    if (r->psv != 1) {
        r->lj_cur = (uint16_t *)mf_mem_alloc(tr, (size_t)r->lj_w * sizeof(uint16_t));
        r->lj_prev = (uint16_t *)mf_mem_alloc(tr, (size_t)r->lj_w * sizeof(uint16_t));
        if (r->lj_cur) r->bytes += (size_t)r->lj_w * sizeof(uint16_t);
        if (r->lj_prev) r->bytes += (size_t)r->lj_w * sizeof(uint16_t);
        if (!r->lj_cur || !r->lj_prev) goto fail;
    }

    err = MF_ERR_NOCR2;
    r->fp = fopen(path, "rb");
    if (!r->fp) goto fail;

#ifdef MF_WITH_CR3
    if (info->cr3) {
        err = MF_ERR_MEM;
        r->cr3 = mf_cr3_open(r->fp, info, r->io, CR2_IO_SIZE, tr);
        if (!r->cr3) goto fail;
        r->bytes += mf_cr3_bytes(r->cr3);
    }
#endif
    if (info->packed || info->cr3) {
        reset_stream(r);
        r->pass = 1;
        *out = r;
        return MF_ERR_NONE;
    }

    /* Parse the header again, this time keeping the Huffman tables */
    err = MF_ERR_RAW;
    uint32_t pos = info->ljpeg_off + 2u;
    int ntab = 0;
    for (int guard = 0; guard < 64; ++guard) {
        uint8_t m[4];
        if (!read_at(r->fp, pos, m, 4) || m[0] != 0xFF) goto fail;
        unsigned tag = m[1];
        unsigned len = ((unsigned)m[2] << 8) | m[3];
        if (len < 2) goto fail;
        if (tag == 0xC4) {
            if (len - 2 > CR2_IO_SIZE || !read_at(r->fp, pos + 4, r->io, len - 2)) goto fail;
            const uint8_t *q = r->io, *end = r->io + (len - 2);
            while (q < end) {
                if (end - q < 17) goto fail;
                unsigned id = *q++;
                if (id > 3) goto fail;              /* lossless tables are class 0, ids 0..3 */
                int total = 0;
                for (int i = 0; i < 16; ++i) total += q[i];
                if (end - q < 16 + total || !build_huff(&r->huff[id], q, q + 16, total)) goto fail;
                if ((int)id + 1 > ntab) ntab = (int)id + 1;
                q += 16 + total;
            }
        } else if (tag == 0xDD) {
            uint8_t ri[2];
            if (len < 4 || !read_at(r->fp, pos + 4, ri, 2) || (ri[0] | ri[1])) goto fail;   /* restart markers */
        } else if (tag == 0xDA) {
            r->scan_start = pos + 2u + len;
            break;
        }
        pos += 2u + len;
    }
    if (!r->scan_start || ntab == 0 || !r->huff[0].defined) goto fail;
    /* LibRaw's rule, which Canon follows: component c takes table c, or the last one defined before it */
    for (int c = 0; c < 4; ++c) {
        int t = c;
        while (t > 0 && !r->huff[t].defined) t--;
        r->comp_tab[c] = t;
    }
    /* strip 0 starts with the scan; the others are found on the first row read */
    r->start[0].file_pos = r->scan_start;
    for (int c = 0; c < 4; ++c) r->start[0].vpred[c] = 1 << (r->bits - 1);
    reset_stream(r);
    r->pass = 1;
    *out = r;
    return MF_ERR_NONE;

fail:
    mf_cr2_reader_close(r, tr);
    return err;
}

void mf_cr2_reader_close(mf_cr2_reader_t *r, mf_mem_tracker_t *tr) {
    if (!r) return;
    if (r->fp) fclose(r->fp);
#ifdef MF_WITH_CR3
    mf_cr3_close(r->cr3, tr);
#endif
    mf_mem_free(tr, r->lj_prev, (size_t)r->lj_w * sizeof(uint16_t));
    mf_mem_free(tr, r->lj_cur, (size_t)r->lj_w * sizeof(uint16_t));
    mf_mem_free(tr, r->raw_row, (size_t)r->info.raw_w * sizeof(uint16_t));
    mf_mem_free(tr, r->io, CR2_IO_SIZE);
    mf_mem_free(tr, r, sizeof(*r));
}

size_t mf_cr2_reader_bytes(const mf_cr2_reader_t *r) {
    return r ? r->bytes : 0;
}

long mf_cr2_reader_clamped(const mf_cr2_reader_t *r) {
    return r ? r->clamped : 0;
}

void mf_cr2_bind_source(mf_raw_source_t *src, mf_cr2_reader_t *r, const mf_cr2_info_t *info) {
    memset(src, 0, sizeof(*src));
    src->width = info->crop_w;
    src->height = info->crop_h;
    src->bits = info->bits;
    src->black = info->black_default;
    src->white = info->white;
    for (int c = 0; c < 3; ++c) src->wb_q12[c] = info->wb_q12[c];
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) src->matrix_q12[i][j] = info->matrix_q12[i][j];
    src->cfa = info->cfa;
    src->cr2_sliced = info->sliced;
    src->ctx = r;
    src->read_row = src_read_row;
    src->rewind = src_rewind;
    src->black_q4 = src_black_q4;
}
