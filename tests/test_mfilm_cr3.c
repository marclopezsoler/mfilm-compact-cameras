/* The CR3 reader (src/mfilm_cr3.c) on CR3 files made here by a small encoder: header, colour, rows bit
 * for bit, a whole develop, C-RAW refused, and damaged files. Built with -DMF_WITH_CR3. */
#include "mfilm_cr2.h"
#include "mfilm_dev_s.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); exit(1); } } while (0)
#define LEAK_FREE(t) ((t).live_bytes == 0 && (t).alloc_count == (t).free_count)

static uint8_t g[8 << 20];      /* the file being made */
static size_t gn;
static void u8(unsigned v) { CHECK(gn < sizeof(g)); g[gn++] = (uint8_t)v; }
static void b16(unsigned v) { u8(v >> 8); u8(v & 255); }
static void b32(uint32_t v) { b16(v >> 16); b16(v & 0xFFFF); }
static void l16(unsigned v) { u8(v & 255); u8(v >> 8); }
static void l32(uint32_t v) { l16(v & 0xFFFF); l16(v >> 16); }
static void put32(size_t at, uint32_t v) { for (int i = 0; i < 4; ++i) g[at + (size_t)i] = (uint8_t)(v >> (24 - 8 * i)); }
static void zeros(int n) { while (n-- > 0) u8(0); }
static size_t box(const char *t) { size_t at = gn; b32(0); for (int i = 0; i < 4; ++i) u8((unsigned char)t[i]); return at; }
static void end(size_t at) { put32(at, (uint32_t)(gn - at)); }

/* ---- plane encoder: the decoder's rules, the other way round ---- */

static const int STEP[32] = { 1, 1, 1, 1, 2, 2, 2, 2, 4, 4, 4, 4, 8, 8, 8, 8, 16, 16, 32, 32, 64, 64, 128, 128,
                              256, 512, 1024, 2048, 4096, 8192, 16384, 32768 };
static unsigned acc;
static int accn, K, S;
static void bit(unsigned b) { acc = (acc << 1) | b; if (++accn == 8) { u8(acc); acc = 0; accn = 0; } }
static void bits(uint32_t v, int n) { while (n-- > 0) bit((v >> n) & 1u); }

static uint32_t emit(int diff) {
    uint32_t c = diff >= 0 ? (uint32_t)diff * 2u : (uint32_t)-diff * 2u - 1u, z = c >> K;
    if (z >= 41u) { for (int i = 0; i < 41; ++i) bit(0); bit(1); bits(c, 21); }
    else { while (z--) bit(0); bit(1); bits(c, K); }
    return c;
}
static void adapt(uint32_t c) { K += -(c < ((1u << K) >> 1)) + ((c >> K) > 2) + ((c >> K) > 5); if (K > 15) K = 15; }
static void run(int n, int left) {
    if (!n) { bit(0); return; }
    bit(1);
    int m = 1;
    while (m < left && m + STEP[S] <= n) { bit(1); m += STEP[S]; if (S < 31) S++; }
    if (m == left) return;
    bit(0);
    int w = 0;
    while ((1 << w) < STEP[S]) w++;
    bits((uint32_t)(n - m), w);
    if (S > 0) S--;
}

/* sample(plane x, plane y) in raw units, relative to the middle of the range */
static void plane(int w, int h, int x0, int c, int (*sample)(int x, int y), int mid) {
    int *up = calloc((size_t)w + 2, sizeof(int)), *cur = calloc((size_t)w + 2, sizeof(int));
    K = S = accn = 0;
    acc = 0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) cur[x + 1] = sample(2 * (x0 + x) + (c & 1), 2 * y + (c >> 1)) - mid;
        cur[0] = y ? up[1] : 0;
        for (int x = 0; x < w;) {
            int pred, flat = y ? (w - x > 1 && cur[x] == up[x + 1] && cur[x] == up[x + 2]) : (w - x > 1 && cur[x] == 0);
            if (flat) {
                int n = 0;
                while (x + n < w && cur[x + n + 1] == cur[x]) n++;
                run(n, w - x);
                x += n;
                if (x >= w) break;
                pred = y ? up[x + 1] : cur[x];
            } else if (y) {
                int l = cur[x], a = up[x + 1], k = up[x], hi = l > a ? l : a, lo = l > a ? a : l;
                pred = k >= hi ? lo : k <= lo ? hi : l + a - k;        /* the median predictor, as usually written */
            } else {
                pred = cur[x];
            }
            uint32_t code = emit(cur[x + 1] - pred);
            if (y && w - x > 1) code = (code + 2u * (uint32_t)abs(up[x + 2] - up[x + 1])) >> 1;
            adapt(code);
            x++;
        }
        cur[w + 1] = cur[w] + 1;
        int *t = up; up = cur; cur = t;
    }
    while (accn) bit(0);
    free(up);
    free(cur);
}

typedef struct { int w, h, tile_w, bits, levels, wb; const char *model; int (*sample)(int, int); } cr3_t;

static size_t track(const char *entry, const cr3_t *d) {        /* returns where size and offset go */
    size_t trak = box("trak"), mdia = box("mdia"), minf = box("minf"), stbl = box("stbl"), stsd = box("stsd");
    b32(0); b32(1);
    size_t e = box(entry);
    if (d) {
        zeros(82);
        size_t c = box("CMP1");
        b16(0xFF00); b16(0x30); b16(0x100); b16(0);
        b32((uint32_t)d->w); b32((uint32_t)d->h); b32((uint32_t)d->tile_w); b32((uint32_t)d->h);
        u8((unsigned)d->bits); u8(0x40); u8((unsigned)d->levels); u8(0);
        b32((d->tile_w < d->w ? 2u : 1u) * 108u);
        zeros(20);
        end(c);
    } else zeros(8);
    end(e); end(stsd);
    size_t sz = box("stsz"); b32(0); b32(0); b32(1); size_t at = gn; b32(0); end(sz);
    size_t co = box("co64"); b32(0); b32(1); b32(0); b32(0); end(co);
    end(stbl); end(minf); end(mdia); end(trak);
    return at;
}

static void place(size_t at, size_t data) { put32(at, (uint32_t)(gn - data)); put32(at + 4 + 8 + 12, (uint32_t)data); }

static void write_cr3(const char *path, const cr3_t *d) {
    gn = 0;
    size_t b = box("ftyp");
    for (const char *s = "crx "; *s; ++s) u8((unsigned char)*s);
    b32(1); end(b);
    size_t moov = box("moov"), uu = box("uuid");
    zeros(16);
    b = box("CMT1");
    l16(0x4949); l16(42); l32(8); l16(2);
    l16(0x0110); l16(2); l32((uint32_t)strlen(d->model) + 1); l32(38);
    l16(0x0112); l16(3); l32(1); l32(1);
    l32(0);
    for (const char *s = d->model; *s; ++s) u8((unsigned char)*s);
    u8(0); end(b);
    b = box("CMT3");
    l16(0x4949); l16(42); l32(8); l16(1);
    l16(0x00E0); l16(3); l32(17); l32(26);
    l32(0);
    l16(34); l16((unsigned)d->w); l16((unsigned)d->h); l16(1); l16(1);
    l16(60); l16(20); l16((unsigned)d->w - 5); l16((unsigned)d->h - 3);
    zeros(16); end(b); end(uu);
    size_t raw = track("CRAW", d), meta = track("CTMD", NULL);
    end(moov);

    size_t mdat = box("mdat"), data = gn;
    int tiles = d->tile_w < d->w ? 2 : 1;
    zeros(108 * tiles);
    for (int t = 0; t < tiles; ++t) {
        size_t h = data + 108u * (size_t)t, tile = gn;
        int w = (t ? d->w - d->tile_w : d->tile_w) / 2;
        for (int c = 0; c < 4; ++c) {
            size_t p = gn, q = h + 12 + 24u * (size_t)c;
            plane(w, d->h / 2, t * d->tile_w / 2, c, d->sample, 1 << (d->bits - 1));
            uint32_t used = (uint32_t)(gn - p), pad = (8u - used % 8u) % 8u;
            zeros((int)pad);
            put32(q, 0xFF020008u); put32(q + 4, used + pad); put32(q + 8, ((uint32_t)c << 28) | 0x08000000u);
            put32(q + 12, 0xFF030008u); put32(q + 16, used + pad); put32(q + 20, 0x08000000u | pad);
        }
        put32(h, 0xFF010008u); put32(h + 4, (uint32_t)(gn - tile)); put32(h + 8, (uint32_t)t << 16);
    }
    place(raw, data);
    data = gn;
    if (d->wb) {
        l32(24); l16(1); zeros(18);                              /* a record to step over */
        l32(12 + 8 + 26 + 3632); l16(8); zeros(6);
        l32(8 + 26 + 3632); l32(0x927C);
        l16(0x4949); l16(42); l32(8); l16(1);
        l16(0x4001); l16(3); l32(1816); l32(26);
        l32(0);
        for (int i = 0; i < 1816; ++i) l16(i == 71 ? 1584 : i == 72 || i == 73 ? 1024 : i == 74 ? 1805 : 0);
    } else zeros(24);
    place(meta, data);
    end(mdat);
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(g, 1, gn, f) == gn && fclose(f) == 0);
}

/* Flat areas (runs), a smooth ramp, fine noise and full-range jumps, 14-bit; masked columns at 511 */
static int busy(int x, int y) {
    uint32_t n = (uint32_t)(x * 7919 + y * 104729);
    n ^= n >> 7; n *= 2654435761u; n ^= n >> 15;
    if (x < 60) return 511;
    if (y < 24) return 8192;
    if (y > 70 && y < 80) return (n & 1u) ? 16383 : 0;
    if (x > 200 && x < 330) return 3000 + (y & 1) * 5;
    return 600 + x * 9 + (int)(n % (x < 150 ? 7u : 300u));
}
static int scene(int x, int y) { return x < 60 ? 511 : 1500 + x / 4 + y / 4 + ((x * 31 + y * 17) & 63); }

static mf_err_t read_all(const char *path, const cr3_t *d) {      /* d: compare with what was written */
    static uint16_t row[8192];
    mf_cr2_info_t in;
    mf_cr2_reader_t *r = NULL;
    mf_raw_source_t s;
    mf_mem_tracker_t tr;
    mf_mem_init(&tr, 0);
    mf_err_t e = mf_cr2_probe(path, &in);
    if (e == MF_ERR_NONE) e = mf_cr2_reader_open(&r, path, &in, &tr);
    if (e != MF_ERR_NONE) return e;
    mf_cr2_bind_source(&s, r, &in);
    for (int pass = 0; pass < 2 && e == MF_ERR_NONE; ++pass) {
        for (int y = 0; y < in.crop_h && e == MF_ERR_NONE; y += 1 + pass) {
            if (!s.read_row(s.ctx, y, row)) e = MF_ERR_RAW;
            for (int x = 0; d && x < in.crop_w; ++x) CHECK(row[x] == d->sample(x + in.crop_l, y + in.crop_t));
        }
        CHECK(s.rewind(s.ctx));
    }
    mf_cr2_reader_close(r, &tr);
    CHECK(LEAK_FREE(tr));
    return e;
}

int main(void) {
    const char *path = "tests/out/synth.CR3", *out = "tests/out/MF_CR3.JPG";
    mkdir("tests", 0755);
    mkdir("tests/out", 0755);
    cr3_t d = { 640, 200, 336, 14, 0, 1, "Canon PowerShot SX70 HS", busy };
    mf_cr2_info_t in;

    write_cr3(path, &d);
    CHECK(mf_cr2_probe(path, &in) == MF_ERR_NONE);
    CHECK(in.cr3 && in.known_camera && !strcmp(in.model, d.model) && in.raw_w == 640 && in.raw_h == 200 && in.bits == 14);
    CHECK(in.crop_l == 60 && in.crop_t == 20 && in.crop_w == 576 && in.crop_h == 178 && in.cfa == MF_CFA_RGGB);
    CHECK(in.white == 16383 && in.black_default == 512 && in.orientation == 1);
    CHECK(in.wb_from_camera && in.wb_q12[0] == 6336 && in.wb_q12[1] == 4096 && in.wb_q12[2] == 7220);
    CHECK(read_all(path, &d) == MF_ERR_NONE);
    d.tile_w = 640;                                     /* one tile, and no white balance record */
    d.wb = 0;
    write_cr3(path, &d);
    CHECK(read_all(path, &d) == MF_ERR_NONE);
    CHECK(mf_cr2_probe(path, &in) == MF_ERR_NONE && !in.wb_from_camera && in.wb_q12[0] == 6694);
    puts("PASS header, colour, rows bit for bit");

    d.levels = 3;
    write_cr3(path, &d);
    CHECK(mf_cr2_probe(path, &in) == MF_ERR_RAW);
    puts("PASS C-RAW refused");

    /* Cut short at many places, and random bytes changed: an error or a wrong picture, never a crash */
    d.levels = 0; d.tile_w = 336; d.wb = 1;
    write_cr3(path, &d);
    static uint8_t good[sizeof(g)];
    const size_t n = gn;
    memcpy(good, g, n);
    srand(1);
    int refused = 0;
    for (int i = 0; i < 600; ++i) {
        size_t len = i < 200 ? n * (size_t)i / 200u : n;
        memcpy(g, good, n);
        for (int k = 0; i >= 200 && k < 1 + i % 4; ++k) g[(size_t)rand() % (i % 2 ? 2200u : n)] = (uint8_t)rand();
        FILE *f = fopen(path, "wb");
        CHECK(f && fwrite(g, 1, len, f) == len && fclose(f) == 0);
        refused += read_all(path, NULL) != MF_ERR_NONE;
    }
    CHECK(refused >= 200);
    printf("PASS 600 damaged files (%d refused)\n", refused);

    cr3_t full = { 1600, 1040, 864, 14, 0, 1, "Canon PowerShot SX70 HS", scene };
    write_cr3(path, &full);
    mf_mem_tracker_t tr;
    mf_dev_request_t q;
    mf_mem_init(&tr, MF_RAM_MODE_B_WORK);
    memset(&q, 0, sizeof(q));
    q.cr2_path = path;
    q.out_jpg_path = out;
    q.free_ram_bytes = q.sys_free_bytes = 4u << 20;
    q.max_block_bytes = 1u << 20;
    q.free_card_kb = 1u << 20;
    q.battery_pct = -1;
    mf_dev_result_t r = mf_dev_s_run(&q, &tr);
    if (r.err != MF_ERR_NONE) fprintf(stderr, "develop: %s\n", mf_err_code(r.err));
    CHECK(r.err == MF_ERR_NONE && r.out_width == 720 && r.black_q4 == 511 * 16 && !r.unknown_camera && LEAK_FREE(tr));
    puts("PASS develop");
    remove(path);
    remove(out);
    puts("ALL CR3 TESTS PASSED");
    return 0;
}
