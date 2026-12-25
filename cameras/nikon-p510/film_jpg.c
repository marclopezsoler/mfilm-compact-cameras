/* Give a Coolpix JPEG a film look, on a computer (the P510 saves no RAW files).
 *
 *   film_jpg IN.JPG OUT.JPG LOOKnn.LUT|- EV [--slide]
 *
 * The steps after "undo" are those of the in-camera develop (src/mfilm_dev_s.c), at the photo's full size:
 *
 *   JPEG -> undo the camera's tone curve -> linear light -> exposure meter -> vignette -> Cineon place
 *        -> 33^3 film table -> JPEG, with the photo's EXIF (date, exposure, orientation)
 */
#include "mfilm_config.h"
#include "mfilm_dev_s.h"
#include "mfilm_tables.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb/stb_image_write.h"

#define JPG_QUALITY     95          /* above 90: stb keeps full colour resolution */
#define METER_KEY       0.11        /* the meter brings the log-average luminance here */
#define METER_EV_MIN    (-2.0)
#define METER_EV_MAX    2.0         /* the RAW develop goes to 3.5; 8-bit shadows cannot take that */
#define SLIDE_EV        1.0         /* slide film: nothing is measured */
#define VIGNETTE        0.06
#define MAX_FILE        (64L * 1024 * 1024)

/* JPEG value -> scene light (1.0 = sensor full). Measured on one Coolpix P7100 photo (same EXPEED C2
 * generation, Picture Control and D-Lighting on Normal) from raw.pixls.us: its RAW green against its own
 * JPEG, in near-neutral flat areas. The P510's own curve cannot be measured, since it saves no RAW. */
static const struct { double code, light; } CURVE[] = {
    { 0, 0 },        { 6, .0022 },    { 13, .0044 },   { 20, .0071 },   { 27, .0103 },   { 34, .0134 },
    { 41, .0170 },   { 55, .0240 },   { 69, .0337 },   { 83, .0465 },   { 97, .0630 },   { 111, .0830 },
    { 125, .1020 },  { 139, .1233 },  { 153, .1540 },  { 167, .1880 },  { 181, .2430 },  { 195, .3130 },
    { 209, .4120 },  { 223, .5250 },  { 237, .6640 },  { 247, .8000 },  { 255, 1.0 }
};
#define CURVE_N ((int)(sizeof(CURVE) / sizeof(CURVE[0])))

/* Smooth curve through the points that never turns back (Fritsch-Carlson) */
static void curve_table(float lin[256]) {
    double d[CURVE_N], m[CURVE_N];
    for (int i = 0; i + 1 < CURVE_N; ++i)
        d[i] = (CURVE[i + 1].light - CURVE[i].light) / (CURVE[i + 1].code - CURVE[i].code);
    m[0] = d[0];
    m[CURVE_N - 1] = d[CURVE_N - 2];
    for (int i = 1; i + 1 < CURVE_N; ++i) m[i] = 2 * d[i - 1] * d[i] / (d[i - 1] + d[i]);
    for (int v = 0, i = 0; v < 256; ++v) {
        while (i + 2 < CURVE_N && v > CURVE[i + 1].code) i++;
        double h = CURVE[i + 1].code - CURVE[i].code, t = (v - CURVE[i].code) / h, t2 = t * t, t3 = t2 * t;
        lin[v] = (float)((2 * t3 - 3 * t2 + 1) * CURVE[i].light + (t3 - 2 * t2 + t) * h * m[i]
                         + (3 * t2 - 2 * t3) * CURVE[i + 1].light + (t3 - t2) * h * m[i + 1]);
    }
}

static double meter_ev(const uint8_t *rgb, int w, int h, const float lin[256]) {
    int step = w / 360 > 1 ? w / 360 : 1;
    double sum = 0;
    long n = 0;
    for (int y = 0; y < h; y += step)
        for (int x = 0; x < w; x += step, ++n) {
            const uint8_t *p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3u;
            sum += log2(0.2126 * lin[p[0]] + 0.7152 * lin[p[1]] + 0.0722 * lin[p[2]] + 1e-4);
        }
    double ev = log2(METER_KEY) - sum / (double)n;
    return ev < METER_EV_MIN ? METER_EV_MIN : ev > METER_EV_MAX ? METER_EV_MAX : ev;
}

static void develop(uint8_t *rgb, int w, int h, const float lin[256], const uint8_t *lut, double ev) {
    double gain = pow(2.0, ev) * 4096.0;
    for (int y = 0; y < h; ++y) {
        double ty = h > 1 ? 2.0 * y / (h - 1) - 1 : 0;
        for (int x = 0; x < w; ++x) {
            uint8_t *p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3u;
            double tx = w > 1 ? 2.0 * x / (w - 1) - 1 : 0;
            double g = gain * (1 - VIGNETTE * (tx * tx + ty * ty));
            int place[3];
            for (int c = 0; c < 3; ++c) {
                double v = lin[p[c]] * g;
                uint32_t l = v >= 65535.0 ? 65535u : (uint32_t)(v + 0.5);
                place[c] = MF_CIN_PLACE[l < 4096u ? l : 4096u + ((l - 4096u) >> 4)];
            }
            mf_dev_lut_apply(lut, place[0], place[1], place[2], p);
        }
    }
}

/* The photo's EXIF segment (FF E1 ... ), or NULL */
static uint8_t *find_exif(uint8_t *d, size_t n, size_t *len) {
    size_t i = 2;
    while (i + 4 <= n && d[i] == 0xFF && d[i + 1] != 0xDA) {
        size_t l = 2u + ((size_t)d[i + 2] << 8 | d[i + 3]);
        if (l < 4 || l > n - i) return NULL;
        if (d[i + 1] == 0xE1 && l >= 18 && !memcmp(d + i + 4, "Exif\0", 6)) {
            *len = l;
            return d + i;
        }
        i += l;
    }
    return NULL;
}

/* Unlink the small preview inside the EXIF (IFD1): it still shows the photo without the film */
static void drop_thumbnail(uint8_t *seg, size_t len) {
    uint8_t *t = seg + 10;
    size_t n = len - 10;
    int le = t[0] == 'I';
#define U16(o) (le ? (size_t)(t[o] | t[(o) + 1] << 8) : (size_t)(t[o] << 8 | t[(o) + 1]))
    size_t ifd = le ? (U16(6) << 16 | U16(4)) : (U16(4) << 16 | U16(6));
    if (ifd < 8 || ifd > n - 2) return;
    size_t next = ifd + 2 + 12 * U16(ifd);
#undef U16
    if (next + 4 <= n) memset(t + next, 0, 4);
}

typedef struct { FILE *f; const uint8_t *exif; size_t exif_len, pos; int bad; } out_t;

/* stb starts with SOI + a 18-byte JFIF segment; with EXIF, that takes the JFIF segment's place */
static void put(void *ctx, void *data, int size) {
    out_t *o = (out_t *)ctx;
    const uint8_t *p = (const uint8_t *)data;
    for (int i = 0; i < size; ++i, ++o->pos) {
        if (o->pos == 2 && o->exif && fwrite(o->exif, 1, o->exif_len, o->f) != o->exif_len) o->bad = 1;
        if (o->pos >= 2 && o->pos < 20 && o->exif) continue;
        if (fputc(p[i], o->f) == EOF) o->bad = 1;
    }
}

static uint8_t *read_file(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    uint8_t *d = size > 0 && size <= MAX_FILE ? (uint8_t *)malloc((size_t)size) : NULL;
    rewind(f);
    if (d && fread(d, 1, (size_t)size, f) != (size_t)size) { free(d); d = NULL; }
    fclose(f);
    *n = (size_t)size;
    return d;
}

/* A cut-short file still opens in stb, with grey below the cut: follow the markers to the end one.
 * (What comes after it does not matter: Nikon may fill up the file with other bytes.) */
static int has_end(const uint8_t *d, size_t n) {
    int in_scan = 0;
    for (size_t i = 2; i + 1 < n;) {
        int m = d[i + 1];
        if (d[i] != 0xFF || m == 0xFF) {
            if (d[i] != 0xFF && !in_scan) return 0;
            i++;
        } else if (in_scan && (m == 0 || (m >= 0xD0 && m <= 0xD7))) {
            i += 2;
        } else if (m == 0xD9) {
            return 1;
        } else {
            if (i + 3 >= n) return 0;
            i += 2u + ((size_t)d[i + 2] << 8 | d[i + 3]);
            in_scan = m == 0xDA;
        }
    }
    return 0;
}

static int film_jpg(const char *in, const char *out, const char *lut_path, double film_ev, int slide) {
    int w = 0, h = 0, comp = 0, rc = 1;
    size_t n = 0, exif_len = 0;
    char tmp[1024];
    uint8_t *file = read_file(in, &n), *rgb = NULL, *lut = (uint8_t *)malloc(MF_LUT_BYTES);
    if (!file || !lut) { fprintf(stderr, "%s: cannot read it\n", in); goto done; }
    if (snprintf(tmp, sizeof(tmp), "%s.part", out) >= (int)sizeof(tmp)) goto done;
    if (mf_dev_load_lut(lut_path, lut) != MF_ERR_NONE) { fprintf(stderr, "%s: bad film table\n", lut_path); goto done; }
    if (n < 4 || file[0] != 0xFF || file[1] != 0xD8 || !has_end(file, n) ||
        !(rgb = stbi_load_from_memory(file, (int)n, &w, &h, &comp, 3))) {
        fprintf(stderr, "%s: not a whole JPEG photo\n", in);
        goto done;
    }
    uint8_t *exif = find_exif(file, n, &exif_len);
    if (exif) drop_thumbnail(exif, exif_len);

    float lin[256];
    curve_table(lin);
    double ev = film_ev + (slide ? SLIDE_EV : meter_ev(rgb, w, h, lin));
    develop(rgb, w, h, lin, lut, ev);

    out_t o = { fopen(tmp, "wb"), exif, exif_len, 0, 0 };
    if (!o.f) { fprintf(stderr, "%s: cannot write it\n", out); goto done; }
    int ok = stbi_write_jpg_to_func(put, &o, w, h, 3, rgb, JPG_QUALITY) && !o.bad;
    if (fclose(o.f) || !ok || rename(tmp, out)) {
        remove(tmp);
        fprintf(stderr, "%s: cannot write it\n", out);
        goto done;
    }
    printf("%dx%d ev=%.2f exif=%d\n", w, h, ev, exif != NULL);
    rc = 0;
done:
    stbi_image_free(rgb);
    free(file);
    free(lut);
    return rc;
}

#ifndef FILM_JPG_TEST
int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: %s IN.JPG OUT.JPG LOOKnn.LUT|- EV [--slide]\n", argv[0]);
        return 2;
    }
    return film_jpg(argv[1], argv[2], strcmp(argv[3], "-") ? argv[3] : NULL, atof(argv[4]),
                    argc > 5 && !strcmp(argv[5], "--slide"));
}
#endif
