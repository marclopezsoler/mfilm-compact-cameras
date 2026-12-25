/* cameras/nikon-p510/film_jpg.c on made-up JPEG files. Run from the repository root, with a build folder. */
#define FILM_JPG_TEST
#ifdef __SANITIZE_ADDRESS__      /* stb_image's NEON code lets damaged pictures wrap 16-bit sums, which UBSan reports */
#define STBI_NO_SIMD
#endif
#include "../cameras/nikon-p510/film_jpg.c"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)

#define W 509       /* not a multiple of 8 */
#define H 300
static uint8_t img[W * H * 3], jpg[1 << 20];
static size_t jpg_n;

static void grab(void *ctx, void *d, int n) {
    (void)ctx;
    memcpy(jpg + jpg_n, d, (size_t)n);
    jpg_n += (size_t)n;
}

static void save(const char *path, const uint8_t *d, size_t n) {
    FILE *f = fopen(path, "wb");
    CHECK(f && fwrite(d, 1, n, f) == n);
    if (f) fclose(f);
}

static int exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/* Orientation 6 in IFD0, and a link to a preview (IFD1) at 26 */
static const uint8_t EXIF_LE[] = {
    0xFF, 0xE1, 0, 40, 'E', 'x', 'i', 'f', 0, 0, 'I', 'I', 42, 0, 8, 0, 0, 0, 1, 0,
    0x12, 1, 3, 0, 1, 0, 0, 0, 6, 0, 0, 0, 26, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
static const uint8_t EXIF_BE[] = {
    0xFF, 0xE1, 0, 40, 'E', 'x', 'i', 'f', 0, 0, 'M', 'M', 0, 42, 0, 0, 0, 8, 0, 1,
    1, 0x12, 0, 3, 0, 0, 0, 1, 0, 6, 0, 0, 0, 0, 0, 26, 0, 0, 0, 0, 0, 0 };

static void one(const uint8_t *exif, size_t exif_len) {
    static uint8_t in[1 << 20];
    size_t n = 0;
    memcpy(in, jpg, 20); n = 20;
    if (exif) { memcpy(in + n, exif, exif_len); n += exif_len; }
    memcpy(in + n, jpg + 20, jpg_n - 20); n += jpg_n - 20;
    memset(in + n, 0xFF, 64); in[n + 9] = 0xDA; n += 64;        /* filler after the end, as Nikon's */
    save("build/t_in.jpg", in, n);
    CHECK(film_jpg("build/t_in.jpg", "build/t_out.jpg", NULL, 0, 0) == 0);
    CHECK(!exists("build/t_out.jpg.part"));

    size_t on = 0, el = 0;
    int w, h, c;
    uint8_t *o = read_file("build/t_out.jpg", &on);
    CHECK(o != NULL);
    if (!o) return;
    CHECK(has_end(o, on));
    uint8_t *e = find_exif(o, on, &el);
    CHECK((e != NULL) == (exif != NULL));
    if (e && exif) {
        CHECK(e == o + 2 && el == exif_len);
        CHECK(!memcmp(e, exif, 32));                            /* orientation is kept */
        CHECK(!e[32] && !e[33] && !e[34] && !e[35]);            /* the old preview is not */
    }
    uint8_t *px = stbi_load_from_memory(o, (int)on, &w, &h, &c, 3);
    CHECK(px && w == W && h == H);
    if (px) {                                                   /* the grey ramp still rises, and is grey */
        int y = H / 2, prev = 0;
        for (int x = 20; x < W - 20; x += 24) {
            const uint8_t *p = px + (y * W + x) * 3;
            CHECK(p[1] + 3 >= prev);
            CHECK(abs(p[0] - p[1]) <= 3 && abs(p[2] - p[1]) <= 3);
            prev = p[1];
        }
        CHECK(prev > 150);
    }
    stbi_image_free(px);
    free(o);
}

int main(void) {
    float lin[256];
    curve_table(lin);
    CHECK(lin[0] == 0 && fabsf(lin[255] - 1) < 1e-5f);
    for (int v = 1; v < 256; ++v) CHECK(lin[v] > lin[v - 1]);
    for (int i = 0; i < CURVE_N; ++i) CHECK(fabs(lin[(int)CURVE[i].code] - CURVE[i].light) < 1e-5);

    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            memset(img + (y * W + x) * 3, x * 255 / (W - 1), 3);
    CHECK(stbi_write_jpg_to_func(grab, NULL, W, H, 3, img, 95));
    one(NULL, 0);
    one(EXIF_LE, sizeof(EXIF_LE));
    one(EXIF_BE, sizeof(EXIF_BE));

    remove("build/t_out.jpg");
    for (size_t cut = 0; cut < jpg_n - 1; cut += 1 + cut / 7) {      /* cut-short files: no print */
        save("build/t_in.jpg", jpg, cut);
        CHECK(film_jpg("build/t_in.jpg", "build/t_out.jpg", NULL, 0, 0) != 0);
    }
    CHECK(film_jpg("build/t_none.jpg", "build/t_out.jpg", NULL, 0, 0) != 0);
    CHECK(!exists("build/t_out.jpg"));
    uint32_t r = 1;
    for (int k = 0; k < 400; ++k) {                                 /* damaged files: no crash */
        static uint8_t d[1 << 20];
        size_t n = 20 + sizeof(EXIF_LE) + jpg_n - 20;
        memcpy(d, jpg, 20);
        memcpy(d + 20, EXIF_LE, sizeof(EXIF_LE));
        memcpy(d + 20 + sizeof(EXIF_LE), jpg + 20, jpg_n - 20);
        for (int j = 0; j < 4; ++j) {
            r = r * 1664525u + 1013904223u;
            d[2 + (r >> 8) % (k & 1 ? 700 : n - 2)] = (uint8_t)(r >> 3);
        }
        size_t el;
        uint8_t *e = find_exif(d, n, &el);
        if (e) drop_thumbnail(e, el);
        int w, h, c;
        if (has_end(d, n) && stbi_info_from_memory(d, (int)n, &w, &h, &c) && (long)w * h < 1000000)
            stbi_image_free(stbi_load_from_memory(d, (int)n, &w, &h, &c, 3));
    }
    remove("build/t_in.jpg");
    remove("build/t_out.jpg");
    if (!fails) printf("film_jpg: all checks passed\n");
    return fails != 0;
}
