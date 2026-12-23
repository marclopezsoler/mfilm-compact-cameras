#ifdef MF_WITH_CR3

#include "mfilm_cr3.h"

#include <string.h>

static unsigned be16(const uint8_t *p) { return ((unsigned)p[0] << 8) | p[1]; }
static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static unsigned le16(const uint8_t *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }
static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int read_at(FILE *f, uint32_t off, void *buf, size_t n) {
    if (off > 0x7FFFFFFFu || fseek(f, (long)off, SEEK_SET) != 0) return 0;
    return fread(buf, 1, n, f) == n;
}

/* -------------------------------------------------------------------------
 * Header: MP4 boxes, and the small TIFF blocks Canon keeps in them
 * ------------------------------------------------------------------------- */

typedef struct { uint32_t type, body, end; } box_t;

#define BOX(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

/* The box at *pos, which must end by `end`; *pos moves past it. Returns 0 when there is none. */
static int next_box(FILE *f, uint32_t *pos, uint32_t end, box_t *b) {
    uint8_t h[16];
    if (*pos >= end || end - *pos < 8 || !read_at(f, *pos, h, 8)) return 0;
    uint32_t size = be32(h), head = 8;
    if (size == 1) {
        if (end - *pos < 16 || !read_at(f, *pos + 8, h + 8, 8) || be32(h + 8) != 0) return 0;
        size = be32(h + 12);
        head = 16;
    }
    if (size < head || size > end - *pos) return 0;
    b->type = be32(h + 4);
    b->body = *pos + head;
    b->end = *pos + size;
    *pos = b->end;
    return 1;
}

static int find_box(FILE *f, uint32_t pos, uint32_t end, uint32_t type, box_t *b) {
    while (next_box(f, &pos, end, b))
        if (b->type == type) return 1;
    return 0;
}

/* Tag `want` of the first IFD of the TIFF at `base`: where its data sits in the file, and its count */
static int tiff_find(FILE *f, uint32_t base, unsigned want, uint32_t *at, uint32_t *count) {
    uint8_t h[12];
    if (!read_at(f, base, h, 8) || h[0] != 'I' || h[1] != 'I' || le16(h + 2) != 42) return 0;
    uint32_t ifd = base + le32(h + 4);
    if (!read_at(f, ifd, h, 2)) return 0;
    unsigned n = le16(h);
    if (n > 512) return 0;
    for (unsigned i = 0; i < n; ++i) {
        uint32_t e = ifd + 2u + 12u * i;
        if (!read_at(f, e, h, 12)) return 0;
        if (le16(h) != want) continue;
        unsigned type = le16(h + 2);
        *count = le32(h + 4);
        unsigned size = type == 3 ? 2 : type == 4 ? 4 : 1;
        *at = *count <= 4u / size ? e + 8u : base + le32(h + 8);
        return 1;
    }
    return 0;
}

typedef struct {
    uint32_t entry;             /* sample entry type: CRAW, CTMD, ... */
    uint32_t cmp1;              /* CMP1 box body, 0 = none */
    uint32_t data, size;        /* the track's one sample */
} track_t;

static int read_track(FILE *f, const box_t *trak, track_t *t) {
    box_t b, e;
    uint8_t h[24];
    memset(t, 0, sizeof(*t));
    if (!find_box(f, trak->body, trak->end, BOX('m', 'd', 'i', 'a'), &b) ||
        !find_box(f, b.body, b.end, BOX('m', 'i', 'n', 'f'), &b) ||
        !find_box(f, b.body, b.end, BOX('s', 't', 'b', 'l'), &b)) return 0;
    const box_t stbl = b;
    if (!find_box(f, stbl.body, stbl.end, BOX('c', 'o', '6', '4'), &b) || !read_at(f, b.body, h, 16) ||
        be32(h + 4) < 1 || be32(h + 8) != 0) return 0;
    t->data = be32(h + 12);
    if (!find_box(f, stbl.body, stbl.end, BOX('s', 't', 's', 'z'), &b) || !read_at(f, b.body, h, 12)) return 0;
    t->size = be32(h + 4);
    if (t->size == 0 && (!read_at(f, b.body + 12, h, 4) || (t->size = be32(h)) == 0)) return 0;
    if (t->data > 0x7FFFFFFFu || t->size > 0x7FFFFFFFu - t->data) return 0;
    if (!find_box(f, stbl.body, stbl.end, BOX('s', 't', 's', 'd'), &b)) return 0;
    uint32_t pos = b.body + 8u;
    if (!next_box(f, &pos, b.end, &e)) return 0;
    t->entry = e.type;
    if (e.type == BOX('C', 'R', 'A', 'W') && e.end - e.body > 82u &&
        find_box(f, e.body + 82u, e.end, BOX('C', 'M', 'P', '1'), &b) && b.end - b.body >= 36u) t->cmp1 = b.body;
    return 1;
}

/* The compression header, then where each plane of each tile starts and ends */
static mf_err_t read_planes(FILE *f, const track_t *t, mf_cr2_info_t *info) {
    uint8_t c[36], h[12 + 4 * 24];
    if (!read_at(f, t->cmp1, c, sizeof(c))) return MF_ERR_RAW;
    const uint32_t w = be32(c + 8), hgt = be32(c + 12), tw = be32(c + 16), th = be32(c + 20), hdr = be32(c + 28);
    if ((be16(c + 4) != 0x100 && be16(c + 4) != 0x200) || (c[25] >> 4) != 4) return MF_ERR_RAW;
    if (c[26] != 0) return MF_ERR_RAW;                          /* C-RAW, or a layout other than Bayer */
    if (c[24] < 10 || c[24] > 14 || (c[25] & 15) > 3) return MF_ERR_RAW;
    if (w < 128 || w > MF_CR2_MAX_WIDTH || hgt < 128 || hgt > MF_CR2_MAX_WIDTH || ((w | hgt | tw) & 1u) ||
        tw < 64 || tw > w || w > 2u * tw || (w != tw && w - tw < 64) || th != hgt) return MF_ERR_RAW;
    info->bits = c[24];
    info->raw_w = (int)w;
    info->raw_h = (int)hgt;
    info->cr3_tile_w = (int)tw;
    const int tiles = w == tw ? 1 : 2;
    if (hdr != (uint32_t)tiles * sizeof(h) || hdr > t->size) return MF_ERR_RAW;
    const uint32_t end = t->data + t->size;
    uint32_t tile_at = t->data + hdr;
    for (int k = 0; k < tiles; ++k) {
        if (!read_at(f, t->data + (uint32_t)k * (uint32_t)sizeof(h), h, sizeof(h))) return MF_ERR_RAW;
        if ((be16(h) != 0xFF01 && be16(h) != 0xFF11) || be16(h + 2) != 8 || be16(h + 8) != (unsigned)k) return MF_ERR_RAW;
        const uint32_t tile_size = be32(h + 4);
        if (tile_size > end - tile_at) return MF_ERR_RAW;
        uint32_t at = tile_at, left = tile_size;
        for (int p = 0; p < 4; ++p) {
            const uint8_t *q = h + 12 + 24 * p, *s = q + 12;    /* plane header, its one sub-band */
            if ((be16(q) != 0xFF02 && be16(q) != 0xFF12) || be16(q + 2) != 8 || (q[8] >> 4) != p) return MF_ERR_RAW;
            /* bit 3: lines predicted from the one above; bits 1-2: rounded (lossy) samples */
            if (!(q[8] & 8) || (q[8] & 6)) return MF_ERR_RAW;
            if (be16(s) != 0xFF03 || be16(s + 2) != 8 || (s[8] >> 4) != 0) return MF_ERR_RAW;
            const uint32_t size = be32(q + 4), used = be32(s + 4), pad = be32(s + 8) & 0x7FFFFu;
            if (size > left || used > size || pad >= used) return MF_ERR_RAW;
            info->cr3_at[4 * k + p] = at;
            info->cr3_end[4 * k + p] = at + used - pad;
            at += size;
            left -= size;
        }
        tile_at += tile_size;
    }
    return MF_ERR_NONE;
}

/* As-shot white balance: ColorData (0x4001) in the maker notes of the timed metadata track */
static void read_wb(FILE *f, const track_t *t, mf_cr2_info_t *info) {
    uint8_t h[12], w[8];
    uint32_t pos = t->data, at = 0, n = 0;
    const uint32_t end = t->data + t->size;
    while (end - pos >= 12u && read_at(f, pos, h, 12)) {
        const uint32_t size = le32(h), rec_end = pos + size;
        if (size < 12u || size > end - pos) return;
        for (uint32_t c = pos + 12u; le16(h + 4) == 8 && rec_end - c >= 16u;) {
            uint8_t q[8];
            if (!read_at(f, c, q, 8)) return;
            const uint32_t cs = le32(q);
            if (cs < 8u || cs > rec_end - c) break;
            if (le32(q + 4) == 0x927Cu && tiff_find(f, c + 8u, 0x4001, &at, &n) && n == 1816u &&
                read_at(f, at + 2u * 71u, w, 8)) {
                const int r = (int)le16(w), g = (int)le16(w + 2), g2 = (int)le16(w + 4), b = (int)le16(w + 6);
                if (g == g2 && g >= 512 && g <= 4096 && r * 4 >= g && r <= g * 8 && b * 4 >= g && b <= g * 8) {
                    info->wb_from_camera = 1;
                    info->wb_q12[0] = (r * 4096 + g / 2) / g;
                    info->wb_q12[1] = 4096;
                    info->wb_q12[2] = (b * 4096 + g / 2) / g;
                }
                return;
            }
            c += cs;
        }
        pos = rec_end;
    }
}

mf_err_t mf_cr3_probe(FILE *f, mf_cr2_info_t *info) {
    box_t moov, b, c;
    uint32_t pos = 0, at = 0, n = 0;
    if (!find_box(f, 0, 0x7FFFFFFFu, BOX('m', 'o', 'o', 'v'), &moov)) return MF_ERR_RAW;

    track_t raw, meta, t;
    memset(&raw, 0, sizeof(raw));
    memset(&meta, 0, sizeof(meta));
    uint32_t best = 0;
    int have_crop = 0;
    info->orientation = 1;
    pos = moov.body;
    while (next_box(f, &pos, moov.end, &b)) {
        if (b.type == BOX('t', 'r', 'a', 'k') && read_track(f, &b, &t)) {
            uint8_t w[4];
            /* the reduced picture is a CRAW track too: take the widest */
            if (t.cmp1 && read_at(f, t.cmp1 + 8u, w, 4) && be32(w) > best) { best = be32(w); raw = t; }
            if (t.entry == BOX('C', 'T', 'M', 'D')) meta = t;
        } else if (b.type == BOX('u', 'u', 'i', 'd') && b.end - b.body > 16u) {
            uint32_t q = b.body + 16u;
            while (next_box(f, &q, b.end, &c)) {
                uint8_t s[18];
                if (c.type == BOX('C', 'M', 'T', '1')) {
                    if (tiff_find(f, c.body, 0x0110, &at, &n) && n > 0) {
                        size_t len = n < MF_CR2_MODEL_LEN ? (size_t)n : (size_t)MF_CR2_MODEL_LEN - 1;
                        if (!read_at(f, at, info->model, len)) len = 0;
                        info->model[len] = '\0';
                    }
                    if (tiff_find(f, c.body, 0x0112, &at, &n) && read_at(f, at, s, 2)) info->orientation = (int)le16(s);
                } else if (c.type == BOX('C', 'M', 'T', '3') && tiff_find(f, c.body, 0x00E0, &at, &n) && n >= 9 &&
                           read_at(f, at, s, 18)) {
                    /* SensorInfo: left, top, right, bottom, the last two inclusive */
                    info->crop_l = (int)le16(s + 10);
                    info->crop_t = (int)le16(s + 12);
                    info->crop_w = (int)le16(s + 14) - info->crop_l + 1;
                    info->crop_h = (int)le16(s + 16) - info->crop_t + 1;
                    have_crop = 1;
                }
            }
        }
    }
    if (!raw.cmp1 || !have_crop) return MF_ERR_RAW;
    mf_err_t err = read_planes(f, &raw, info);
    if (err != MF_ERR_NONE) return err;
    if (info->crop_w < 66 || info->crop_h < 66 || info->crop_l + info->crop_w > info->raw_w ||
        info->crop_t + info->crop_h > info->raw_h) return MF_ERR_RAW;
    info->cr3 = 1;
    info->lj_psv = 1;
    if (meta.size) read_wb(f, &meta, info);
    return MF_ERR_NONE;
}

/* -------------------------------------------------------------------------
 * Plane streams: adaptive Golomb-Rice codes, run lengths, a gradient predictor
 * ------------------------------------------------------------------------- */

typedef struct {
    uint32_t start, end;                    /* the stream in the file */
    uint32_t file_pos;                      /* file offset of the byte after the buffer */
    uint8_t *io;
    uint32_t io_len, io_pos;
    uint32_t acc;                           /* unread bits, first one on top; zeros below */
    int nbits;
    int pad_bits;                           /* zeros added after the end of the stream */
    int k, s;                               /* Rice parameter, run length state */
    int line;
    int width;
    int32_t *buf[2];                        /* the last two lines, one sample of margin each side */
} plane_t;

struct mf_cr3_dec {
    FILE *f;
    size_t bytes, line_bytes;
    uint32_t io_cap;
    int32_t *lines;
    int planes, bits, tile_w;
    int raw_y, failed;
    plane_t pl[8];
};

static const uint16_t RUN_STEP[32] = {
    1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 8, 8, 8, 8, 16, 16, 32, 32, 64, 64, 128, 128,
    256, 512, 1024, 2048, 4096, 8192, 16384, 32768
};
static const uint8_t RUN_BITS[32] = {
    0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15
};

static void fill(mf_cr3_dec_t *d, plane_t *p) {
    while (p->nbits <= 24) {
        uint32_t b = 0;
        if (p->io_pos >= p->io_len && p->file_pos < p->end) {
            uint32_t want = p->end - p->file_pos;
            if (want > d->io_cap) want = d->io_cap;
            if (!read_at(d->f, p->file_pos, p->io, want)) { d->failed = 1; p->file_pos = p->end; want = 0; }
            p->file_pos += want;
            p->io_len = want;
            p->io_pos = 0;
        }
        if (p->io_pos < p->io_len) b = p->io[p->io_pos++];
        else p->pad_bits += 8;
        p->acc |= b << (24 - p->nbits);
        p->nbits += 8;
    }
}

static void take(mf_cr3_dec_t *d, plane_t *p, int n) {
    p->acc = n < 32 ? p->acc << n : 0u;
    p->nbits -= n;
    if (p->nbits < p->pad_bits) d->failed = 1;      /* read past the end: a damaged file */
}

static uint32_t get_bits(mf_cr3_dec_t *d, plane_t *p, int n) {      /* n: 1 .. 21 */
    fill(d, p);
    uint32_t v = p->acc >> (32 - n);
    take(d, p, n);
    return v;
}

static int leading_zeros(uint32_t v) {
    int n = 0;
    if (!(v & 0xFFFF0000u)) { n += 16; v <<= 16; }
    if (!(v & 0xFF000000u)) { n += 8; v <<= 8; }
    if (!(v & 0xF0000000u)) { n += 4; v <<= 4; }
    if (!(v & 0xC0000000u)) { n += 2; v <<= 2; }
    return n + !(v & 0x80000000u);
}

static uint32_t get_code(mf_cr3_dec_t *d, plane_t *p) {
    uint32_t zeros = 0;
    fill(d, p);
    while (p->acc == 0u) {
        zeros += (uint32_t)p->nbits;
        take(d, p, p->nbits);
        if (d->failed || zeros > 1024u) { d->failed = 1; return 0; }
        fill(d, p);
    }
    int z = leading_zeros(p->acc);
    zeros += (uint32_t)z;
    take(d, p, z + 1);
    if (zeros >= 41u) return get_bits(d, p, 21);
    return p->k ? (zeros << p->k) | get_bits(d, p, p->k) : zeros;
}

static int32_t code_value(uint32_t code) {
    return (code & 1u) ? -(int32_t)(code >> 1) - 1 : (int32_t)(code >> 1);
}

static void adapt(plane_t *p, uint32_t code) {
    const uint32_t q = code >> p->k;
    int k = p->k - (code < ((1u << p->k) >> 1)) + (q > 2u) + (q > 5u);
    p->k = k < 15 ? k : 15;
}

/* How many samples repeat the one before: 0 .. left */
static int run_length(mf_cr3_dec_t *d, plane_t *p, int left) {
    if (!get_bits(d, p, 1)) return 0;
    int n = 1;
    while (!d->failed && get_bits(d, p, 1)) {
        n += RUN_STEP[p->s];
        if (n > left) { n = left; break; }
        if (p->s < 31) p->s++;
        if (n == left) break;
    }
    if (n < left) {
        if (RUN_BITS[p->s]) n += (int)get_bits(d, p, RUN_BITS[p->s]);
        if (p->s > 0) p->s--;
        if (n > left) d->failed = 1;
    }
    return d->failed ? 0 : n;
}

/* Samples are kept well inside 32 bits however damaged the file is */
static int32_t bounded(mf_cr3_dec_t *d, int32_t v) {
    if (v > (1 << 24) || v < -(1 << 24)) { d->failed = 1; return 0; }
    return v;
}

static void top_line(mf_cr3_dec_t *d, plane_t *p, int32_t *cur) {
    int x = 0;                                      /* cur[x] is the sample before the next one */
    cur[0] = 0;
    while (x < p->width && !d->failed) {
        if (cur[x] == 0 && p->width - x > 1) {
            for (int n = run_length(d, p, p->width - x); n > 0; --n, ++x) cur[x + 1] = cur[x];
            if (x >= p->width) break;
        }
        const uint32_t code = get_code(d, p);
        cur[x + 1] = bounded(d, cur[x] + code_value(code));
        adapt(p, code);
        ++x;
    }
    cur[p->width + 1] = cur[p->width] + 1;
}

static void next_line(mf_cr3_dec_t *d, plane_t *p, const int32_t *up, int32_t *cur) {
    int x = 0;
    cur[0] = up[1];
    while (x < p->width && !d->failed) {
        const int last = p->width - x == 1;
        int32_t pred;
        if (last || cur[x] != up[x + 1] || cur[x] != up[x + 2]) {
            const int32_t left = cur[x], above = up[x + 1], corner = up[x], delta = above - corner;
            const int i = (((corner < left) ^ (delta < 0)) << 1) + ((left < above) ^ (delta < 0));
            pred = i == 3 ? above : i == 2 ? left : left + delta;
        } else {
            for (int n = run_length(d, p, p->width - x); n > 0; --n, ++x) cur[x + 1] = cur[x];
            if (x >= p->width) break;
            pred = up[x + 1];
        }
        uint32_t code = get_code(d, p);
        cur[x + 1] = bounded(d, pred + code_value(code));
        if (p->width - x > 1) {
            int32_t ahead = (up[x + 2] - up[x + 1]) * 2;
            code = (code + (uint32_t)(ahead < 0 ? -ahead : ahead)) >> 1;
        }
        adapt(p, code);
        ++x;
    }
    cur[p->width + 1] = cur[p->width] + 1;
}

void mf_cr3_rewind(mf_cr3_dec_t *d) {
    d->raw_y = 0;
    d->failed = 0;
    for (int i = 0; i < d->planes; ++i) {
        plane_t *p = &d->pl[i];
        p->file_pos = p->start;
        p->io_len = p->io_pos = 0;
        p->acc = 0;
        p->nbits = p->pad_bits = p->k = p->s = p->line = 0;
    }
}

mf_cr3_dec_t *mf_cr3_open(FILE *f, const mf_cr2_info_t *info, uint8_t *io, size_t io_size, mf_mem_tracker_t *tr) {
    mf_cr3_dec_t *d = (mf_cr3_dec_t *)mf_mem_alloc(tr, sizeof(*d));
    if (!d) return NULL;
    memset(d, 0, sizeof(*d));
    d->f = f;
    d->bits = info->bits;
    d->tile_w = info->cr3_tile_w;
    d->planes = info->raw_w > info->cr3_tile_w ? 8 : 4;
    d->io_cap = (uint32_t)(io_size / (size_t)d->planes);
    /* four planes, each raw_w / 2 samples a line over all tiles, two lines, margins */
    size_t samples = 4u * (size_t)info->raw_w + 4u * (size_t)d->planes;
    d->lines = (int32_t *)mf_mem_alloc(tr, samples * sizeof(int32_t));
    if (!d->lines) { mf_mem_free(tr, d, sizeof(*d)); return NULL; }
    d->line_bytes = samples * sizeof(int32_t);
    d->bytes = sizeof(*d) + d->line_bytes;
    int32_t *at = d->lines;
    for (int i = 0; i < d->planes; ++i) {
        plane_t *p = &d->pl[i];
        p->start = info->cr3_at[i];
        p->end = info->cr3_end[i];
        p->io = io + (size_t)i * d->io_cap;
        p->width = (i < 4 ? info->cr3_tile_w : info->raw_w - info->cr3_tile_w) / 2;
        for (int k = 0; k < 2; ++k, at += p->width + 2) p->buf[k] = at;
    }
    mf_cr3_rewind(d);
    return d;
}

void mf_cr3_close(mf_cr3_dec_t *d, mf_mem_tracker_t *tr) {
    if (!d) return;
    mf_mem_free(tr, d->lines, d->line_bytes);
    mf_mem_free(tr, d, sizeof(*d));
}

size_t mf_cr3_bytes(const mf_cr3_dec_t *d) { return d ? d->bytes : 0; }

int mf_cr3_next_row(mf_cr3_dec_t *d, uint16_t *row) {
    const int32_t mid = 1 << (d->bits - 1), max = (1 << d->bits) - 1;
    const int pair = (d->raw_y & 1) * 2;            /* even rows: planes 0 and 1; odd rows: 2 and 3 */
    for (int t = 0; t < d->planes; t += 4) {
        for (int c = 0; c < 2; ++c) {
            plane_t *p = &d->pl[t + pair + c];
            int32_t *cur = p->buf[p->line & 1];
            if (p->line == 0) top_line(d, p, cur);
            else next_line(d, p, p->buf[(p->line & 1) ^ 1], cur);
            if (d->failed) return 0;
            p->line++;
            uint16_t *o = row + (t ? d->tile_w : 0) + c;
            for (int x = 1; x <= p->width; ++x, o += 2) {
                const int32_t v = cur[x] + mid;
                *o = (uint16_t)(v < 0 ? 0 : v > max ? max : v);
            }
        }
    }
    d->raw_y++;
    return 1;
}

#else
typedef int mf_cr3_not_built;       /* ISO C wants a declaration in every file */
#endif /* MF_WITH_CR3 */
