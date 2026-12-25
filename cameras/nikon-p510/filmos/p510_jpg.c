/* The film OS's darkroom reads a RAW a sensor row at a time (ml/filmos/fos_cr3.h). A P510 only saves JPEG: this
 * gives it one as if from a sensor of twice the size each way, where a pixel of the photograph is one group of
 * red, green, green and blue. Nothing is interpolated, and the biggest print has the photograph's own size.
 * Nikon's tone curve is taken out first (../film_jpg.c, which says where the curve is from). */
#define FILM_JPG_TEST           /* not its main() */
#include "../film_jpg.c"
#include "../../../ml/filmos/fos_cr3.h"

#define EDGE        64          /* black columns at the left, where the darkroom measures black */
#define WHITE       16000
#define MAX_PIXELS  60000000

/* XYZ (D65) -> linear sRGB: the photograph's colours are sRGB already */
static const float XYZ_SRGB[3][3] = {
    { 3.2406f, -1.5372f, -0.4986f }, { -0.9689f, 1.8758f, 0.0415f }, { 0.0557f, -0.2040f, 1.0570f } };

struct fos_cr3 { uint8_t *rgb; int w, h, y; uint16_t lin[256], *row; };

/* the EXIF orientation, 1 if there is none */
static int orientation(uint8_t *file, size_t n) {
    size_t len = 0;
    const uint8_t *seg = find_exif(file, n, &len), *t = seg + 10;
    if (!seg) return 1;
    len -= 10;
    int le = t[0] == 'I';
#define U16(o) (le ? (unsigned)(t[o] | t[(o) + 1] << 8) : (unsigned)(t[o] << 8 | t[(o) + 1]))
    size_t ifd = le ? ((size_t)U16(6) << 16 | U16(4)) : ((size_t)U16(4) << 16 | U16(6));
    if (ifd < 8 || ifd + 2 > len) return 1;
    unsigned count = U16(ifd);
    for (size_t p = ifd + 2; count-- && p + 12 <= len; p += 12)
        if (U16(p) == 0x112) { unsigned o = U16(p + 8); return o >= 1 && o <= 8 ? (int)o : 1; }
#undef U16
    return 1;
}

struct fos_cr3 *fos_cr3_open(const char *path, struct fos_cr3_info *o, const char **why) {
    size_t n = 0;
    int comp, w = 0, h = 0;
    uint8_t *file = read_file(path, &n);
    struct fos_cr3 *c = calloc(1, sizeof(*c));
    *why = "not a whole JPEG photo";
    if (!file || !c || n < 4 || file[0] != 0xFF || file[1] != 0xD8 || !has_end(file, n)) goto bad;
    if (!stbi_info_from_memory(file, (int)n, &w, &h, &comp) || w < 64 || h < 64) goto bad;
    if (w > 30000 || h > 30000 || w > MAX_PIXELS / h) { *why = "this photo is too big"; goto bad; }
    if (!(c->rgb = stbi_load_from_memory(file, (int)n, &w, &h, &comp, 3))) goto bad;
    if (!(c->row = calloc((size_t)(EDGE + 2 * w), 2))) { *why = "out of memory"; goto bad; }
    c->w = w;
    c->h = h;
    float lin[256];
    curve_table(lin);
    for (int i = 0; i < 256; ++i) c->lin[i] = (uint16_t)(lin[i] * WHITE + 0.5f);
    memset(o, 0, sizeof(*o));
    strcpy(o->model, "Nikon Coolpix P510");
    o->raw_w = EDGE + 2 * w; o->raw_h = 2 * h;
    o->crop_l = EDGE; o->crop_w = 2 * w; o->crop_h = 2 * h;
    o->ob_l = 0; o->ob_r = EDGE - 24;
    o->bits = 14;
    o->orient = orientation(file, n);
    o->wb[0] = o->wb[1] = o->wb[2] = 1024;
    o->white = WHITE;
    o->xyz = XYZ_SRGB;
    *why = NULL;
    free(file);
    return c;
bad:
    free(file);
    fos_cr3_close(c);
    return NULL;
}

const uint16_t *fos_cr3_row(struct fos_cr3 *c) {
    if (!c || c->y >= 2 * c->h) return NULL;
    const uint8_t *p = c->rgb + (size_t)(c->y >> 1) * (size_t)c->w * 3u;
    uint16_t *q = c->row + EDGE;
    int k = c->y++ & 1;                         /* red, green / green, blue */
    for (int x = 0; x < c->w; ++x, p += 3, q += 2) { q[0] = c->lin[p[k]]; q[1] = c->lin[p[k + 1]]; }
    return c->row;
}

void fos_cr3_close(struct fos_cr3 *c) {
    if (!c) return;
    stbi_image_free(c->rgb);
    free(c->row);
    free(c);
}
