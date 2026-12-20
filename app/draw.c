/* SPDX-License-Identifier: MPL-2.0 */
/* O desenho: um quadro RGB565 de 240 x 240 na RAM, texto com 16 niveis, linhas suaves. So as linhas mexidas vao para
 * o visor. Coordenadas em pontos do visor. */
typedef struct {
    uint32_t off;
    int8_t xo, yo;
    uint8_t w, h;
    uint16_t adv;                            /* 1/16 de ponto */
} glyph_t;
typedef struct {
    const glyph_t *g;
    const uint8_t *d;
    uint8_t cap;
} font_t;
#include "sf_fonts.h"

#define SW 240
#define SH 240
#define C565(r, g, b) ((uint16_t)(((r) >> 3) << 11 | ((g) >> 2) << 5 | (b) >> 3))
#define K_BLACK 0
#define K_PANEL C565(27, 31, 36)
#define K_GRID C565(42, 48, 55)
#define K_DIM C565(167, 175, 184)
#define K_TEXT C565(246, 243, 234)
#define K_WHITE 0xFFFFu
#define K_KEY C565(217, 213, 202)
#define K_ROOM C565(89, 99, 110)
static const uint16_t FAMC[8] = {C565(255, 185, 48), C565(255, 138, 76), C565(255, 111, 145), C565(242, 155, 255),
                                 C565(255, 224, 102), C565(98, 200, 255), C565(63, 214, 160), C565(218, 223, 228)};
static const uint8_t FAMRGB[8][3] = {{255, 120, 8}, {255, 56, 8}, {255, 20, 50}, {190, 30, 255}, {255, 190, 20}, {10, 110, 255}, {0, 255, 80}, {170, 170, 190}};
static const char *const FAMN[8] = {"Pianos", "\xD3rg\xE3os", "Cordas", "Vozes", "Metais", "Synths", "Baixos", "Bateria"};

static uint16_t FB[SW * SH] PLAT_POOL;
static uint16_t BAND[SW * 16] PLAT_POOL;
static int dirty0 = SH, dirty1;

static void dirty(int y0, int y1)
{
    if (y0 < 0) y0 = 0;
    if (y1 > SH) y1 = SH;
    if (y0 < dirty0) dirty0 = y0;
    if (y1 > dirty1) dirty1 = y1;
}
static void flush(void)
{
    int y, y0 = dirty0, y1 = dirty1;
    dirty0 = SH;
    dirty1 = 0;
    for (y = y0; y < y1; y += 16) {
        int h = y1 - y < 16 ? y1 - y : 16, i;
        const uint16_t *s = FB + y * SW;
        lcd_sync();
        for (i = 0; i < h * SW; i++) BAND[i] = (uint16_t)(s[i] >> 8 | s[i] << 8);
        lcd_blit(0, (uint32_t)y, SW, (uint32_t)h, BAND);
    }
}
static inline uint16_t mix(uint16_t bg, uint16_t c, uint32_t a)   /* a 0..32 */
{
    uint32_t b = (bg | (uint32_t)bg << 16) & 0x07E0F81Fu, f = (c | (uint32_t)c << 16) & 0x07E0F81Fu;
    b = (b * (32u - a) + f * a) >> 5 & 0x07E0F81Fu;
    return (uint16_t)(b | b >> 16);
}
static inline void px(int x, int y, uint16_t c, uint32_t a)
{
    if ((unsigned)x < SW && (unsigned)y < SH && a) {
        uint16_t *p = FB + y * SW + x;
        *p = a >= 32u ? c : mix(*p, c, a);
    }
}
static void fill(int x, int y, int w, int h, uint16_t c)
{
    int i, j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SW) w = SW - x;
    if (y + h > SH) h = SH - y;
    if (w <= 0 || h <= 0) return;
    for (j = y; j < y + h; j++)
        for (i = x; i < x + w; i++) FB[j * SW + i] = c;
    dirty(y, y + h);
}
static void rfill(int x, int y, int w, int h, uint16_t c, uint16_t bg)   /* cantos de 2 pontos */
{
    fill(x, y, w, h, c);
    px(x, y, bg, 32); px(x + w - 1, y, bg, 32); px(x, y + h - 1, bg, 32); px(x + w - 1, y + h - 1, bg, 32);
}
static void hdots(int x0, int x1, int y, uint16_t c)
{
    for (; x0 < x1; x0 += 4) { px(x0, y, c, 32); px(x0 + 1, y, c, 32); }
}
/* ASCII e os acentos do portugues; as outras letras acentuadas aparecem sem acento */
static const glyph_t *sf_glyph(const font_t *f, uint8_t c)
{
    static const char FOLD[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
    int i;
    if (c >= 32 && c < 127) return &f->g[c - 32];
    for (i = 0; i < (int)sizeof SF_EXTRA; i++) if (SF_EXTRA[i] == c) return &f->g[95 + i];
    return &f->g[(c >= 0xC0 ? FOLD[c - 0xC0] : '?') - 32];
}
static int tw(const font_t *f, const char *s)
{
    int w = 0;
    while (*s) w += sf_glyph(f, (uint8_t)*s++)->adv;
    return (w + 15) >> 4;
}
/* y e a linha de base; an 'l' 'c' 'r'; maxw > 0 corta o que nao cabe */
static int text(int x, int y, const font_t *f, const char *s, uint16_t c, char an, int maxw)
{
    int pen, x0;
    if (an != 'l') x -= an == 'c' ? tw(f, s) / 2 : tw(f, s);
    pen = x << 4;
    x0 = x;
    for (; *s; s++) {
        const glyph_t *g = sf_glyph(f, (uint8_t)*s);
        const uint8_t *d = f->d + g->off;
        int gx = ((pen + 8) >> 4) + g->xo, gy = y + g->yo, i, j, k = 0;
        if (maxw > 0 && ((pen + g->adv) >> 4) - x0 > maxw) break;
        for (j = 0; j < g->h; j++)
            for (i = 0; i < g->w; i++, k++) {
                uint32_t a = k & 1 ? d[k >> 1] >> 4 : d[k >> 1] & 15u;
                if (a) px(gx + i, gy + j, c, a * 2u + (a >> 2) - (a == 15u));
            }
        dirty(gy, gy + g->h);
        pen += g->adv;
    }
    return (pen + 15) >> 4;
}
/* um traco com pontas redondas, r = meia largura */
static void seg(float ax, float ay, float bx, float by, float r, uint16_t c)
{
    float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy, il = l2 > 1e-6f ? 1.0f / l2 : 0.0f, ro = r + 0.5f, ri = r > 0.5f ? r - 0.5f : 0.0f;
    int x0 = (int)((ax < bx ? ax : bx) - r - 1), x1 = (int)((ax > bx ? ax : bx) + r + 2), y0 = (int)((ay < by ? ay : by) - r - 1), y1 = (int)((ay > by ? ay : by) + r + 2), x, y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > SW) x1 = SW;
    if (y1 > SH) y1 = SH;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++) {
            float qx = x + 0.5f - ax, qy = y + 0.5f - ay, t = (qx * dx + qy * dy) * il, d2;
            t = t < 0 ? 0 : t > 1 ? 1 : t;
            qx -= t * dx;
            qy -= t * dy;
            d2 = qx * qx + qy * qy;
            if (d2 < ri * ri) px(x, y, c, 32);
            else if (d2 < ro * ro) { float a = (ro * ro - d2) / (ro * ro - ri * ri); px(x, y, c, (uint32_t)(a * 32.0f + 0.5f)); }
        }
    dirty(y0, y1);
}
/* uma curva por pontos (x crescente): area ate a base e traco */
typedef struct { float x[48], y[48]; int n; } curve_t;
static void cv(curve_t *k, float x, float y) { if (k->n < 48) { k->x[k->n] = x; k->y[k->n++] = y; } }
static void cv_ease(curve_t *k, float x1, float y1, int n)        /* queda suave do ultimo ponto ate (x1, y1) */
{
    float x0 = k->x[k->n - 1], y0 = k->y[k->n - 1];
    int i;
    for (i = 1; i <= n; i++) { float t = (float)i / n, e = t * t * (3.0f - 2.0f * t); cv(k, x0 + (x1 - x0) * t, y0 + (y1 - y0) * e); }
}
static void area(const curve_t *k, int base, uint16_t c, uint32_t a)
{
    int i, x, y;
    for (i = 0; i + 1 < k->n; i++)
        for (x = (int)(k->x[i] + 0.5f); x < (int)(k->x[i + 1] + 0.5f); x++) {
            float w = k->x[i + 1] - k->x[i], v = k->y[i] + (k->y[i + 1] - k->y[i]) * ((x + 0.5f - k->x[i]) / (w > 0.01f ? w : 1.0f));
            int a0 = (int)v, b0 = base;
            if (a0 > b0) { int t = a0; a0 = b0; b0 = t; }
            for (y = a0; y < b0; y++) px(x, y, c, a);
        }
}
static void stroke(const curve_t *k, float r, uint16_t c)
{
    int i;
    for (i = 0; i + 1 < k->n; i++) seg(k->x[i], k->y[i], k->x[i + 1], k->y[i + 1], r, c);
}
static void stroke_dots(const curve_t *k, uint16_t c)
{
    int i;
    float acc = 0;
    for (i = 0; i + 1 < k->n; i++) {
        float dx = k->x[i + 1] - k->x[i], dy = k->y[i + 1] - k->y[i], l = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy), p;
        for (p = acc; p < l; p += 5.0f) { int x = (int)(k->x[i] + dx * p / l), y = (int)(k->y[i] + dy * p / l); px(x, y, c, 32); px(x + 1, y, c, 20); }
        acc = p - l;
    }
}
