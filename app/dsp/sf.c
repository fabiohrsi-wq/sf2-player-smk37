/* SPDX-License-Identifier: MPL-2.0 */
/* O motor do SF2 Player. Ver sf.h. Ponto flutuante simples (o chip tem FPU simples; nada de double nem de 64 bits). */
#include "sf.h"
#include "erk_codec.h"
#include <string.h>
#ifdef PLAT_HOST
#define POOL
#else
#define POOL __attribute__((section(".pool")))
#endif

typedef struct {
    uint8_t st, part, note, vel, held, sus, excl, kill;   /* st: 0 livre 1 hold/ataque 2 decay 3 release */
    uint8_t oneshot, filt, ver;
    int16_t pre;
    sf_edit e;
    const sf_bank *b;
    const sf_zone *z;
    const sf_smp *s;
    uint32_t age, pos;                   /* pos: amostras do sample ja decodificadas */
    erk_dec dec;
    int32_t h[4];                        /* 4 amostras para a interpolacao */
    uint32_t frac, inc0;                 /* Q16 */
    int fade;                            /* fim sem laco: amostras que faltam */
    float env, att, dmul, rmul, sus_l, gl, gr, pl, pr;
    int hold;                            /* blocos */
    float me, matt, mdec, msus, cut0, menv, k;
    int mst;
    float s1, s2, g, gt;                 /* filtro */
    float ph, vib, vinc;
} voice;

static voice vc[SF_NV];
static struct {
    const sf_bank *b;
    int pre;
    sf_edit e;
    float lvl;
    uint8_t ver;
} part[SF_PARTS];
static uint32_t clock_;
static int sus_, modw;
static float bend_ = 1.0f;
static volatile int peak_, gr_;

/* ------------------------------------------------------------ matematica sem libm */
float sf_pow2(float x)
{
    union { float f; uint32_t u; } v;
    int i;
    float f;
    if (x < -120.0f) return 0.0f;
    if (x > 120.0f) x = 120.0f;
    i = (int)x;
    if ((float)i > x) i--;
    f = x - (float)i;
    v.f = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f + f * 0.00133336f))));
    v.u += (uint32_t)i << 23;
    return v.f;
}
float sf_log2(float x)
{
    union { float f; uint32_t u; } v;
    float m, y, y2, e;
    if (x <= 1e-30f) return -100.0f;
    v.f = x;
    e = (float)((int)(v.u >> 23 & 255u) - 127);
    v.u = (v.u & 0x7FFFFFu) | 0x3F800000u;
    m = v.f;
    if (m > 1.41421356f) { m *= 0.5f; e += 1.0f; }
    y = (m - 1.0f) / (m + 1.0f);
    y2 = y * y;
    return e + 2.88539008f * y * (1.0f + y2 * (0.33333333f + y2 * (0.2f + y2 * 0.14285714f)));
}
static float db2(float db) { return sf_pow2(db * 0.16609640f); }
static float sinq(float p)                   /* sen(2 pi p), p 0..~1,3 */
{
    float x, x2;
    if (p >= 1.0f) p -= 1.0f;
    if (p > 0.75f) p -= 1.0f;
    else if (p > 0.25f) p = 0.5f - p;
    x = p * 6.28318531f;
    x2 = x * x;
    return x * (1.0f - x2 * (1.0f / 6.0f - x2 * (1.0f / 120.0f - x2 * (1.0f / 5040.0f - x2 * (1.0f / 362880.0f)))));
}
static float tanf_(float x)                  /* 0 .. ~1.45 */
{
    float x2 = x * x;
    return x * (945.0f - 105.0f * x2 + x2 * x2) / (945.0f - 420.0f * x2 + 15.0f * x2 * x2);
}
static float clf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
#define L2_5000 12.28771206f
float sf_x2ms(float x) { return 2.0f * sf_pow2(L2_5000 * clf(x, 0, 1)); }
float sf_ms2x(float ms) { return ms <= 2.0f ? 0.0f : clf(sf_log2(ms * 0.5f) / L2_5000, 0, 1); }

uint32_t sf_crc(const uint8_t *p, uint32_t n, uint32_t c)
{
    static const uint32_t T[16] = {0, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu, 0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
        0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu, 0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu};
    c = ~c;
    while (n--) {
        c ^= *p++;
        c = c >> 4 ^ T[c & 15u];
        c = c >> 4 ^ T[c & 15u];
    }
    return ~c;
}

/* um banco so e aceito se cada indice e cada sample ficam dentro dele: nada que venha pela USB faz o motor ler fora */
int sf_open(sf_bank *b, const void *img, uint32_t max)
{
    const sf_hdr *h = (const sf_hdr *)img;
    uint32_t i, dsize;
    b->h = 0;
    if (!img || max < sizeof *h || h->magic != SF_MAGIC || h->ver != 1u || h->size > max || h->size < sizeof *h || (h->size & 3u))
        return -1;
    if (!h->npre || h->npre > SF_MAXPRE || !h->nzone || h->nzone > SF_MAXZONE || !h->nsmp || h->nsmp > SF_MAXSMP)
        return -2;
    if (h->o_pre != sizeof *h || h->o_zone != h->o_pre + h->npre * sizeof(sf_preset) ||
        h->o_smp != h->o_zone + h->nzone * sizeof(sf_zone) || h->o_data != h->o_smp + h->nsmp * sizeof(sf_smp) || h->o_data > h->size)
        return -3;
    if (sf_crc((const uint8_t *)img + 12, h->size - 12u, 0) != h->crc)
        return -4;
    b->pre = (const sf_preset *)((const uint8_t *)img + h->o_pre);
    b->zone = (const sf_zone *)((const uint8_t *)img + h->o_zone);
    b->smp = (const sf_smp *)((const uint8_t *)img + h->o_smp);
    b->data = (const uint8_t *)img + h->o_data;
    dsize = h->size - h->o_data;
    for (i = 0; i < h->npre; i++)
        if (b->pre[i].z0 + b->pre[i].nz > h->nzone || !b->pre[i].nz || b->pre[i].fam > 7 || b->pre[i].l1[13] || b->pre[i].l2[13])
            return -5;
    for (i = 0; i < h->nzone; i++)
        if (b->zone[i].smp >= h->nsmp || b->zone[i].klo > b->zone[i].khi)
            return -6;
    for (i = 0; i < h->nsmp; i++) {
        const sf_smp *s = &b->smp[i];
        uint32_t nb = (s->len + 31u) / 32u;
        if (!s->len || s->len > 0x400000u || s->off > dsize || nb * ERK_BLKB > dsize - s->off || s->rate < 16u * 1000u || s->rate > 16u * 96000u)
            return -7;
        if (s->ll && ((s->ls & 31u) || s->ls >= s->len || s->ls + s->ll != s->len || s->ll < 16u))
            return -8;
    }
    b->h = h;
    return 0;
}

/* ------------------------------------------------------------ vozes */
/* n amostras do sample, em corridas dentro de um bloco ADPCM: sem teste por amostra alem do contador */
static void dec_run(voice *v, int32_t *o, int n)
{
    erk_dec *d = &v->dec;
    const sf_smp *s = v->s;
    while (n > 0) {
        int m, i, sh, c1, c2, s1, s2, nib;
        const uint8_t *q;
        if (v->pos >= s->len) {
            if (!s->ll) {
                v->fade = 1;
                while (n-- > 0) *o++ = 0;
                return;
            }
            erk_dec_start(d, v->b->data + s->off + (s->ls >> 5) * ERK_BLKB, s->h1, s->h2);
            v->pos = s->ls;
        }
        if (d->nib == ERK_BLK) {
            int h = d->next[0];
            d->sh = h & 15;
            d->c1 = erk_filt[h >> 4][0];
            d->c2 = erk_filt[h >> 4][1];
            d->cur = d->next + 1;
            d->next += ERK_BLKB;
            d->nib = 0;
        }
        m = ERK_BLK - d->nib;
        if (m > n) m = n;
        if ((uint32_t)m > s->len - v->pos) m = (int)(s->len - v->pos);
        sh = d->sh; c1 = d->c1; c2 = d->c2; s1 = d->s1; s2 = d->s2; nib = d->nib; q = d->cur;
        for (i = 0; i < m; i++, nib++) {
            int x = q[nib >> 1] >> ((nib & 1) << 2) & 15, y = ((c1 * s1 + c2 * s2 + 32) >> 6) + ((x ^ 8) - 8) * (1 << sh);
            if (y != (int16_t)y) y = y < 0 ? -32768 : 32767;
            s2 = s1;
            s1 = y;
            o[i] = y;
        }
        d->s1 = s1; d->s2 = s2; d->nib = nib;
        v->pos += (uint32_t)m;
        o += m;
        n -= m;
    }
}

static float zone_s(const sf_zone *z)        /* o sustain como o knob o mostra: 60 dB de curso */
{
    return z->sus >= 600 ? 0.0f : 1.0f - z->sus / 600.0f;
}

/* o contorno da onda para a tela: n picos de 0 a 255 */
void sf_peaks(const sf_bank *b, int smp, uint8_t *out, int n)
{
    const sf_smp *s = &b->smp[smp];
    erk_dec d;
    uint32_t i, k = 0, lim;
    int pk = 0;
    erk_dec_start(&d, b->data + s->off, 0, 0);
    lim = s->len / (uint32_t)n + 1u;
    for (i = 0; i < s->len && k < (uint32_t)n; i++) {
        int v = erk_dec_next(&d);
        if (v < 0) v = -v;
        if (v > pk) pk = v;
        if ((i + 1u) % lim == 0) { out[k++] = (uint8_t)(pk >> 7 > 255 ? 255 : pk >> 7); pk = 0; }
    }
    if (k < (uint32_t)n) out[k++] = (uint8_t)(pk >> 7 > 255 ? 255 : pk >> 7);
    while (k < (uint32_t)n) out[k++] = 0;
}
/* a zona que toca esta nota (a mais proxima, se nenhuma) */
const sf_zone *sf_zone_of(const sf_bank *b, int preset, int note)
{
    const sf_preset *p = &b->pre[preset];
    const sf_zone *z = &b->zone[p->z0], *best = z;
    int i, bd = 999;
    for (i = 0; i < p->nz; i++, z++) {
        int d = note < z->klo ? z->klo - note : note > z->khi ? note - z->khi : 0;
        if (d < bd) { bd = d; best = z; }
    }
    return best;
}
void sf_base(const sf_zone *z, float *a, float *d, float *s, float *r, float *cut, float *res, float *env, float *lfo)
{
    *a = sf_ms2x(z->att);
    *d = sf_ms2x(z->dec * 0.1f);
    *s = zone_s(z);
    *r = sf_ms2x(z->rel * 0.1f);
    *cut = clf(((z->cut >= 13500 ? 13500.0f : z->cut) - 1541.0f) / 11959.0f, 0, 1);
    *res = clf(z->q / 300.0f, 0, 1);
    *env = clf(z->menv / 6000.0f, 0, 1);
    *lfo = clf(z->vib / 100.0f, 0, 1);
}

/* tudo que os knobs mexem: no inicio da nota e, com ela tocando, sempre que um ajuste muda */
static void voice_params(voice *v)
{
    const sf_zone *z = v->z;
    const sf_edit *e = &v->e;
    float a = (float)z->att, d = (float)z->dec, r = (float)z->rel, s, q, blk = SF_BLK * 1000.0f / SF_FS;
    int was = v->filt;
    if (e->a) a = sf_x2ms(sf_ms2x(a) + e->a * 0.01f);
    if (e->d) d = 10.0f * sf_x2ms(sf_ms2x(d * 0.1f) + e->d * 0.01f);
    if (e->r) r = 10.0f * sf_x2ms(sf_ms2x(r * 0.1f) + e->r * 0.01f);
    s = clf(zone_s(z) + e->s * 0.01f, 0, 1);
    v->att = a <= 2.0f ? 1.0f : blk / a;
    v->dmul = db2(-100.0f * blk / clf(d, 10.0f, 650000.0f));
    v->rmul = db2(-100.0f * blk / clf(r, 10.0f, 650000.0f));
    v->sus_l = s <= 0.004f ? 0.0f : db2(-60.0f * (1.0f - s));
    /* filtro: o curso do knob e 20 Hz * 1000^x */
    v->cut0 = (z->cut >= 13500 ? 13500.0f : (float)z->cut) - z->v2f * (1.0f - v->vel / 127.0f) + e->cut * 119.59f;
    v->menv = (float)z->menv + e->env * 60.0f;
    q = z->q / 10.0f + e->res * 0.3f;        /* dB */
    v->k = 1.0f / (0.7071f * db2(clf(q, 0, 30)));
    v->matt = z->matt < 3 ? 1.0f : blk / z->matt;
    v->mdec = blk / (z->mdec < 5 ? (e->env ? 600.0f : 5.0f) : (float)z->mdec);
    v->msus = z->menv ? z->msus * 0.01f : 0.0f;
    v->filt = v->cut0 < 13400.0f || v->menv < -1.0f || q > 0.5f;
    if (v->filt && !was) v->g = -1.0f;
    v->vib = clf((float)z->vib + e->lfo, 0, 200);
    v->vinc = (z->vrate && z->vib ? z->vrate * 0.1f : 5.5f) * SF_BLK / SF_FS;
}

static void voice_start(int p, const sf_zone *z, int note, int vel)
{
    const sf_bank *b = part[p].b;
    voice *v = 0, *w = 0;
    int i, n = 0;
    float best = 1e9f, cents, amp, x, pan;
    for (i = 0; i < SF_NV; i++) {
        float sc;
        if (!vc[i].st) { v = &vc[i]; continue; }
        if (vc[i].kill) continue;
        n++;
        sc = vc[i].gl + vc[i].gr + (vc[i].st == 3 ? 0.0f : vc[i].sus ? 10.0f : 20.0f) - (float)(clock_ - vc[i].age > 65535u ? 65535u : clock_ - vc[i].age) * 1e-5f;
        if (vc[i].age == clock_) sc += 40.0f;        /* a outra camada desta mesma nota: por ultimo */
        if (sc < best) { best = sc; w = &vc[i]; }
    }
    if (n >= SF_POLY && w) w->kill = 1;      /* cheio: a menos ouvida some em 0,7 ms, sem estalo */
    if (!v) v = w;
    if (!v) v = &vc[0];
    memset(v, 0, sizeof *v);
    v->part = (uint8_t)p;
    v->note = (uint8_t)note;
    v->vel = (uint8_t)vel;
    v->b = b;
    v->pre = (int16_t)part[p].pre;
    v->ver = part[p].ver;
    v->e = part[p].e;
    v->z = z;
    v->s = &b->smp[z->smp];
    v->excl = z->excl;
    v->oneshot = z->flags & SFZ_ONESHOT;
    v->age = clock_;
    cents = (float)((note - 60) * (int)z->scale + 6000 - z->tune);
    x = (float)v->s->rate * (1.0f / 16.0f / SF_FS) * sf_pow2(cents * (1.0f / 1200.0f));
    v->inc0 = (uint32_t)(clf(x, 0.002f, 7.5f) * 65536.0f);
    erk_dec_start(&v->dec, b->data + v->s->off, 0, 0);
    amp = (vel / 127.0f) * (vel / 127.0f) * (z->gain / 4096.0f) * part[p].lvl;
    pan = z->pan / 63.0f;
    v->pl = amp * (pan > 0 ? 1.0f - pan : 1.0f);
    v->pr = amp * (pan < 0 ? 1.0f + pan : 1.0f);
    voice_params(v);
    v->hold = (int)(z->hold * (SF_FS / 1000.0f / SF_BLK));
    v->env = v->att >= 1.0f ? 1.0f : 0.0f;
    v->st = 1;
    v->held = 1;
    v->mst = 1;
    v->g = -1.0f;
    dec_run(v, v->h + 1, 3);
    v->gl = v->env * v->pl;                  /* sem rampa no inicio: o ataque do sample e o proprio ataque */
    v->gr = v->env * v->pr;
}

void sf_note_on(int p, int note, int vel)
{
    const sf_preset *pr;
    const sf_zone *z;
    int i, j;
    if (p < 0 || p >= SF_PARTS || !part[p].b || !part[p].b->h || note < 0 || note > 127) return;
    if (vel <= 0) { sf_note_off(p, note); return; }
    if (vel > 127) vel = 127;
    clock_++;
    pr = &part[p].b->pre[part[p].pre];
    z = &part[p].b->zone[pr->z0];
    for (j = 0; j < SF_NV; j++)              /* a mesma nota de novo: a anterior solta */
        if (vc[j].st && vc[j].st != 3 && vc[j].part == p && vc[j].note == note) { vc[j].held = vc[j].sus = 0; vc[j].st = 3; }
    for (i = 0; i < pr->nz; i++, z++) {
        if (note < z->klo || note > z->khi || vel < z->vlo || vel > z->vhi) continue;
        if (z->excl)
            for (j = 0; j < SF_NV; j++)
                if (vc[j].st && vc[j].part == p && vc[j].excl == z->excl && vc[j].age != clock_) vc[j].kill = 1;
        voice_start(p, z, note, vel);
    }
}
static void let_go(voice *v) { if (!v->oneshot) v->st = 3; }
void sf_note_off(int p, int note)
{
    int i;
    for (i = 0; i < SF_NV; i++)
        if (vc[i].st && vc[i].held && vc[i].part == p && vc[i].note == note) {
            vc[i].held = 0;
            if (sus_) vc[i].sus = 1;
            else let_go(&vc[i]);
        }
}
void sf_sustain(int on)
{
    int i;
    if (sus_ && !on)
        for (i = 0; i < SF_NV; i++)
            if (vc[i].st && vc[i].sus) { vc[i].sus = 0; let_go(&vc[i]); }
    sus_ = on;
}
void sf_bend(float r) { bend_ = r; }
void sf_mod(int v) { modw = v; }
void sf_all_off(void)
{
    int i;
    for (i = 0; i < SF_NV; i++) if (vc[i].st) { vc[i].held = vc[i].sus = 0; vc[i].st = 3; }
}
void sf_drop_bank(const sf_bank *b)
{
    int i;
    for (i = 0; i < SF_NV; i++) if (vc[i].b == b) vc[i].st = 0;
    for (i = 0; i < SF_PARTS; i++) if (part[i].b == b) part[i].b = 0;
}
int sf_active(void)
{
    int i, n = 0;
    for (i = 0; i < SF_NV; i++) n += vc[i].st != 0;
    return n;
}
void sf_shed(void)
{
    int i, k, n;
    for (n = 0; n < 2; n++) {
        float best = 1e9f;
        for (k = -1, i = 0; i < SF_NV; i++)
            if (vc[i].st && !vc[i].kill && vc[i].gl + vc[i].gr + (vc[i].st == 3 ? 0 : 5.0f) < best) { best = vc[i].gl + vc[i].gr + (vc[i].st == 3 ? 0 : 5.0f); k = i; }
        if (k >= 0) vc[k].kill = 1;
    }
}
int sf_heads(int16_t *out, int max, const sf_bank *b, int preset)
{
    int i, n = 0;
    (void)preset;
    for (i = 0; i < SF_NV && n < max; i++)
        if (vc[i].st && vc[i].part == 0 && vc[i].b == b && vc[i].env > 0.01f) out[n++] = (int16_t)(vc[i].pos * 1000.0f / vc[i].s->len);
    return n;
}
int sf_level(void) { int p = peak_; peak_ = 0; return p; }
int sf_gr(void) { return gr_; }

void sf_part(int p, const sf_bank *b, int preset, const sf_edit *e, int lvl)
{
    if (p < 0 || p >= SF_PARTS) return;
    part[p].b = b && b->h && preset >= 0 && preset < b->h->npre ? b : 0;
    part[p].pre = preset;
    if (e) part[p].e = *e;
    part[p].ver++;
    part[p].lvl = lvl * 0.01f * lvl * 0.01f;
}

/* um bloco de 32 quadros de uma voz */
static void voice_run(voice *v, float *L, float *R)
{
    if (v->ver != part[v->part].ver) {
        v->ver = part[v->part].ver;
        if (part[v->part].b == v->b && part[v->part].pre == v->pre) { v->e = part[v->part].e; voice_params(v); }
    }
    {
    float tgt_l, tgt_r, dl, dr, gl = v->gl, gr = v->gr, e = v->env, buf[SF_BLK];
    uint32_t inc, fr = v->frac;
    int i;
    if (v->st == 1) {
        if (e < 1.0f) { e += v->att; if (e >= 1.0f) e = 1.0f; }
        else if (v->hold-- <= 0) v->st = 2;
    }
    if (v->st == 2) {
        if (e > v->sus_l) { e *= v->dmul; if (e < v->sus_l) e = v->sus_l; }
        else if (e < v->sus_l) e = v->sus_l;
        if (v->sus_l <= 0.0f && e < 2e-5f) v->kill = 1;
    } else if (v->st == 3) e *= v->rmul;
    if (v->kill) e = 0.0f;
    v->env = e;
    tgt_l = e * v->pl;
    tgt_r = e * v->pr;
    dl = (tgt_l - gl) * (1.0f / SF_BLK);
    dr = (tgt_r - gr) * (1.0f / SF_BLK);
    {
        float vib = v->vib + modw * (50.0f / 127.0f), r = bend_;
        if (vib > 0.5f) {
            v->ph += v->vinc;
            if (v->ph >= 1.0f) v->ph -= 1.0f;
            r *= 1.0f + sinq(v->ph) * vib * 0.00057779f;
        }
        inc = (uint32_t)((float)v->inc0 * r);
        if (inc > 8u << 16) inc = 8u << 16;
    }
    {
        int32_t w[SF_BLK * 8 + 8], *p = w;   /* as amostras do bloco de uma vez; inc no maximo 8 */
        int n = (int)((fr + inc * SF_BLK) >> 16);
        w[0] = v->h[0]; w[1] = v->h[1]; w[2] = v->h[2]; w[3] = v->h[3];
        dec_run(v, w + 4, n);
        for (i = 0; i < SF_BLK; i++) {
            int32_t a = p[0], b = p[1], c = p[2], d = p[3], t = (int32_t)(fr >> 2), c3, y;
            /* Catmull-Rom, t em Q14; os produtos cabem em 32 bits: coeficientes divididos por 8 */
            c3 = 3 * (b - c) + d - a;
            y = 2 * a - 5 * b + 4 * c - d + (((c3 >> 3) * t) >> 11);
            y = c - a + (((y >> 3) * t) >> 11);
            buf[i] = (float)(b + (((y >> 3) * t) >> 12));
            fr += inc;
            p += fr >> 16;
            fr &= 0xFFFFu;
        }
        v->h[0] = w[n]; v->h[1] = w[n + 1]; v->h[2] = w[n + 2]; v->h[3] = w[n + 3];
    }
    v->frac = fr;
    if (v->filt) {
        float ct, g, gm, a1, a2, s1 = v->s1, s2 = v->s2, k = v->k;
        if (v->mst == 1) { v->me += v->matt; if (v->me >= 1.0f) { v->me = 1.0f; v->mst = 2; } }
        else if (v->me > v->msus) { v->me -= v->mdec; if (v->me < v->msus) v->me = v->msus; }
        ct = clf(v->cut0 + v->menv * v->me, 1500.0f, 13500.0f);
        g = tanf_(clf(8.1758f * sf_pow2(ct * (1.0f / 1200.0f)) * (3.14159265f / SF_FS), 0.001f, 1.38f));
        if (v->g < 0) { v->g = g; s1 = 0; s2 = buf[0]; }   /* o filtro entra ja assentado */
        gm = v->g + (g - v->g) * 0.5f;       /* meio caminho por bloco: o corte anda sem degraus */
        a1 = 1.0f / (1.0f + gm * (gm + k));
        a2 = gm * a1;
        for (i = 0; i < SF_BLK; i++) {       /* SVF trapezoidal, estavel com o corte em movimento */
            float v3 = buf[i] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + gm * v1;
            s1 = 2.0f * v1 - s1;
            s2 = 2.0f * v2 - s2;
            buf[i] = v2;
        }
        v->g = gm;
        if (s1 < 1e-12f && s1 > -1e-12f) s1 = 0;
        if (s2 < 1e-12f && s2 > -1e-12f) s2 = 0;
        v->s1 = s1;
        v->s2 = s2;
    }
    for (i = 0; i < SF_BLK; i++) {
        gl += dl;
        gr += dr;
        L[i] += buf[i] * gl;
        R[i] += buf[i] * gr;
    }
    v->gl = tgt_l;
    v->gr = tgt_r;
    if (v->kill || v->fade || (v->st == 3 && e < 2e-5f)) v->st = 0;
    }
}

#include "sf_fx.h"

void sf_init(void)
{
    memset(vc, 0, sizeof vc);
    memset(part, 0, sizeof part);
    sus_ = modw = 0;
    bend_ = 1.0f;
    fx_init();
}
void sf_panic(void)
{
    int i;
    for (i = 0; i < SF_NV; i++) vc[i].st = 0;
    sus_ = 0;
    fx_clear();
}
void sf_render(int32_t *lr, int frames, int32_t mq)
{
    int f, i;
    for (f = 0; f < frames; f += SF_BLK) {
        float L[SF_BLK], R[SF_BLK];
        for (i = 0; i < SF_BLK; i++) L[i] = R[i] = 0.0f;
        for (i = 0; i < SF_NV; i++)
            if (vc[i].st) voice_run(&vc[i], L, R);
        fx_run(L, R, lr + 2 * f, mq);
    }
}
