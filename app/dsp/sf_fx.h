/* SPDX-License-Identifier: MPL-2.0 */
/* Os efeitos do SF2 Player (parte de sf.c): chorus, delay e reverb por envio (o reverb e o delay a 22,05 kHz), depois
 * equalizador de 3 bandas, compressor e limitador. Escala: 32768 = fundo de escala. */
#define RN 8
#define RLEN 2048u                           /* por linha, a 22,05 kHz: 93 ms */
#define DLEN 16384u                          /* delay: 743 ms */
#define PLEN 4096u                           /* pre-atraso: 185 ms */
#define CLEN 2048u
static int16_t rl[RN][RLEN] POOL, dl_[DLEN] POOL, pd_[PLEN] POOL, cl_[CLEN] POOL, ap1[512] POOL, ap2[512] POOL;
static const uint16_t RBASE[RN] = {1021, 1163, 1303, 1423, 1553, 1667, 1801, 1951};
static struct {
    volatile int dirty, flush;
    sf_fx want;
    /* em uso */
    float rev, cho, del, cmp_t, cmp_s, mk, in_lp, revt;
    int n[RN], pre, dt, plate;
    float gn[RN], lpk, lp[RN], apg;
    uint32_t w;                              /* quadros a 22,05 kHz */
    uint32_t cw;
    float cph, pa, pb, dlp, acc, lastl, lastr, dll, env, gain, lim, dfb;
    int tail;
    struct { float b0, b1, b2, a1, a2; } eq[3];
    float z[3][4];
    int eq_on;
} fx;

static void shelf(int i, float hz, float db, int kind)   /* 0 grave, 1 pico, 2 agudo (RBJ) */
{
    float A = db2(db * 0.5f), w = hz / SF_FS, sn = sinq(w), cs = sinq(w + 0.25f), al = sn * (kind == 1 ? 0.5f / 0.8f : 0.7071f), ia, b0, b1, b2, a0, a1, a2, sa;
    if (kind == 1) { b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = b1; a2 = 1 - al / A; }
    else {
        float s = kind ? -1.0f : 1.0f;
        sa = 2.0f * db2(db * 0.25f) * al;
        b0 = A * ((A + 1) - s * (A - 1) * cs + sa); b1 = s * 2 * A * ((A - 1) - s * (A + 1) * cs); b2 = A * ((A + 1) - s * (A - 1) * cs - sa);
        a0 = (A + 1) + s * (A - 1) * cs + sa; a1 = -s * 2 * ((A - 1) + s * (A + 1) * cs); a2 = (A + 1) + s * (A - 1) * cs - sa;
    }
    ia = 1.0f / a0;
    fx.eq[i].b0 = b0 * ia; fx.eq[i].b1 = b1 * ia; fx.eq[i].b2 = b2 * ia; fx.eq[i].a1 = a1 * ia; fx.eq[i].a2 = a2 * ia;
}

static void fx_apply(void)                   /* na interrupcao, uma vez por mudanca */
{
    /* Room, Stage, Hall, Plate: escala das linhas, tempo de queda (s) no minimo e no maximo, brilho */
    static const float SC[4] = {0.40f, 0.66f, 1.0f, 0.52f}, T0[4] = {0.25f, 0.6f, 1.1f, 0.8f}, T1[4] = {1.1f, 2.2f, 5.0f, 3.6f}, BR[4] = {0.75f, 0.9f, 0.85f, 1.25f};
    const sf_fx w = fx.want;
    float sz = w.size * 0.01f, t, sc;
    int i, ty = w.type & 3;
    sc = SC[ty] * (0.75f + 0.25f * sz);
    t = T0[ty] * sf_pow2(sf_log2(T1[ty] / T0[ty]) * sz);
    for (i = 0; i < RN; i++) {
        int n = (int)(RBASE[i] * sc) | 1;
        fx.n[i] = n > (int)RLEN - 8 ? (int)RLEN - 8 : n;
        fx.gn[i] = db2(-60.0f * fx.n[i] / (t * 22050.0f)) * 0.35355339f;
    }
    fx.revt = t;
    fx.lpk = clf((0.12f + 0.78f * w.bri * 0.01f) * BR[ty], 0.08f, 0.96f);
    fx.apg = ty == 3 ? 0.7f : 0.55f;
    fx.pre = 1 + (int)(w.pre * 0.01f * 120.0f * 22.05f) + (ty == 1 ? 180 : 0);
    fx.rev = w.rev * w.rev * 0.0001f * (ty == 0 ? 1.5f : ty == 3 ? 1.1f : 1.2f);
    fx.cho = w.cho * 0.01f;
    fx.del = w.del * w.del * 0.0001f;
    fx.dt = 1100 + (int)((DLEN - 1200u) * w.dtime * 0.01f);
    fx.dfb = 0.25f + 0.4f * w.del * 0.01f;
    shelf(0, 180.0f, (w.lo - 50) * 0.24f, 0);
    shelf(1, 1100.0f, (w.mi - 50) * 0.24f, 1);
    shelf(2, 4800.0f, (w.hi - 50) * 0.24f, 2);
    fx.eq_on = w.lo != 50 || w.mi != 50 || w.hi != 50;
    fx.cmp_t = -6.0f - 24.0f * w.cmp * 0.01f;    /* limiar, dB */
    fx.cmp_s = 0.75f * (w.cmp ? 1.0f : 0.0f);    /* 4:1 */
    fx.mk = db2(-fx.cmp_t * 0.42f * (w.cmp ? w.cmp * 0.01f + 0.15f : 0.0f) );
}
void sf_fx_set(const sf_fx *f)
{
    fx.dirty = 0;
    fx.want = *f;
    __asm__ volatile("" ::: "memory");
    fx.dirty = 1;
}
static void fx_wipe(void)
{
    memset(rl, 0, sizeof rl); memset(dl_, 0, sizeof dl_); memset(pd_, 0, sizeof pd_); memset(cl_, 0, sizeof cl_);
    memset(ap1, 0, sizeof ap1); memset(ap2, 0, sizeof ap2); memset(fx.lp, 0, sizeof fx.lp); memset(fx.z, 0, sizeof fx.z);
    fx.dlp = fx.acc = fx.lastl = fx.lastr = fx.dll = fx.env = fx.in_lp = 0;
    fx.gain = fx.lim = 1.0f;
    fx.pa = fx.pb = 500.0f;
}
static void fx_init(void)
{
    memset(&fx, 0, sizeof fx);
    fx.want.lo = fx.want.mi = fx.want.hi = 50;
    fx_wipe();
    fx_apply();
}
static void fx_clear(void) { fx_wipe(); }

static inline int16_t s16(float x) { return (int16_t)(x > 32767.0f ? 32767.0f : x < -32767.0f ? -32767.0f : x); }

/* um quadro a 22,05 kHz: entrada mono, saida estereo */
static inline __attribute__((always_inline)) void rev_tick(float in, float *ol, float *or)
{
    float x[RN], sl = 0, sr = 0, u, v;
    uint32_t w = fx.w;
    int i;
    pd_[w & (PLEN - 1u)] = s16(in);
    u = pd_[(w - (uint32_t)fx.pre) & (PLEN - 1u)];
    v = ap1[(w - 313u) & 511u]; u -= v * fx.apg; ap1[w & 511u] = s16(u); u = v + u * fx.apg;
    v = ap2[(w - 471u) & 511u]; u -= v * fx.apg; ap2[w & 511u] = s16(u); u = v + u * fx.apg;
    for (i = 0; i < RN; i++) {
        float y = rl[i][(w - (uint32_t)fx.n[i]) & (RLEN - 1u)];
        fx.lp[i] += fx.lpk * (y - fx.lp[i]);
        x[i] = fx.lp[i] * fx.gn[i];
        if (i & 1) sr += (i & 2 ? -y : y); else sl += (i & 2 ? -y : y);
    }
    /* Hadamard 8x8 (o 1/raiz(8) ja esta em gn) */
#define BF(a, b) { float p_ = x[a], q_ = x[b]; x[a] = p_ + q_; x[b] = p_ - q_; }
    BF(0, 1) BF(2, 3) BF(4, 5) BF(6, 7) BF(0, 2) BF(1, 3) BF(4, 6) BF(5, 7) BF(0, 4) BF(1, 5) BF(2, 6) BF(3, 7)
#undef BF
    for (i = 0; i < RN; i++) rl[i][w & (RLEN - 1u)] = s16(x[i] + (i & 1 ? -u : u) * 0.35f);
    *ol = sl * 0.5f;
    *or = sr * 0.5f;
}

static void fx_run(float *L, float *R, int32_t *out, int32_t mq)
{
    int i, b;
    float pk = 0, m = (float)mq * (256.0f / 4096.0f);
    if (fx.dirty) { fx.dirty = 0; fx_apply(); }
    for (i = 0; i < SF_BLK; i++) { float a = L[i] < 0 ? -L[i] : L[i]; if (a > pk) pk = a; a = R[i] < 0 ? -R[i] : R[i]; if (a > pk) pk = a; }
    if (pk > 1.0f) fx.tail = (int)(SF_FS / SF_BLK * (fx.revt + 10.0f)); else if (fx.tail > 0) fx.tail--;
    if (fx.tail > 0) {
        /* chorus: duas leituras em sentidos opostos, 8 a 15 ms */
        float ca, cb;
        fx.cph += 0.7f * SF_BLK / SF_FS;
        if (fx.cph >= 1.0f) fx.cph -= 1.0f;
        ca = 500.0f + 150.0f * sinq(fx.cph);
        {
            float da, db, pa = fx.pa, pb = fx.pb, cg = fx.cho * 0.6f;
            cb = 500.0f - 150.0f * sinq(fx.cph);
            da = (ca - pa) * (1.0f / SF_BLK); db = (cb - pb) * (1.0f / SF_BLK);
            for (i = 0; i < SF_BLK; i++) {
                float mono = (L[i] + R[i]) * 0.5f, ta, tb, fa, fb;
                int na, nb;
                uint32_t w = fx.cw++;
                cl_[w & (CLEN - 1u)] = s16(mono);
                pa += da; pb += db;
                na = (int)pa; nb = (int)pb; fa = pa - na; fb = pb - nb;
                ta = cl_[(w - na) & (CLEN - 1u)] * (1 - fa) + cl_[(w - na - 1u) & (CLEN - 1u)] * fa;
                tb = cl_[(w - nb) & (CLEN - 1u)] * (1 - fb) + cl_[(w - nb - 1u) & (CLEN - 1u)] * fb;
                L[i] += ta * cg;
                R[i] += tb * cg;
            }
            fx.pa = pa;
            fx.pb = pb;
        }
        for (i = 0; i < SF_BLK; i += 2) {    /* delay e reverb, um quadro sim, um nao; saida interpolada */
            float in = (L[i] + R[i] + L[i + 1] + R[i + 1]) * 0.25f, d, ol, or;
            uint32_t w = fx.w;
            fx.in_lp += 0.75f * (in - fx.in_lp);
            in = fx.in_lp;
            d = dl_[(w - (uint32_t)fx.dt) & (DLEN - 1u)];
            fx.dlp += 0.45f * (d - fx.dlp);
            dl_[w & (DLEN - 1u)] = s16(in + fx.dlp * fx.dfb);
            rev_tick(in + d * fx.del * 0.5f, &ol, &or);
            fx.w = w + 1u;
            ol = ol * fx.rev; or = or * fx.rev; d = d * fx.del;
            L[i] += (fx.lastl + ol) * 0.5f + (fx.dll + d) * 0.5f;
            R[i] += (fx.lastr + or) * 0.5f + (fx.dll + d) * 0.5f;
            L[i + 1] += ol + d;
            R[i + 1] += or + d;
            fx.lastl = ol; fx.lastr = or; fx.dll = d;
        }
    }
    if (fx.eq_on)
        for (b = 0; b < 3; b++) {
            float b0 = fx.eq[b].b0, b1 = fx.eq[b].b1, b2 = fx.eq[b].b2, a1 = fx.eq[b].a1, a2 = fx.eq[b].a2, *z = fx.z[b];
            for (i = 0; i < SF_BLK; i++) {
                float x = L[i], y = b0 * x + z[0];
                z[0] = b1 * x - a1 * y + z[1]; z[1] = b2 * x - a2 * y; L[i] = y;
                x = R[i]; y = b0 * x + z[2];
                z[2] = b1 * x - a1 * y + z[3]; z[3] = b2 * x - a2 * y; R[i] = y;
            }
            for (i = 0; i < 4; i++) if (z[i] < 1e-12f && z[i] > -1e-12f) z[i] = 0;
        }
    {
        float g0 = fx.gain, g1 = 1.0f, dg, e = 0;
        for (i = 0; i < SF_BLK; i++) e += L[i] * L[i] + R[i] * R[i];
        e *= 1.0f / (2 * SF_BLK) / (32768.0f * 32768.0f);
        fx.env += (e > fx.env ? 0.12f : 0.006f) * (e - fx.env);
        if (fx.cmp_s > 0) {
            float db = 3.0103f * sf_log2(fx.env * 2.0f + 1e-12f), over = db - fx.cmp_t, red = over > 0 ? over * fx.cmp_s : 0;
            g1 = db2(-red) * fx.mk;
            gr_ = (int)(red * 10.0f);
        } else gr_ = 0;
        dg = (g1 - g0) * (1.0f / SF_BLK);
        fx.gain = g1;
        pk = 0;
        for (i = 0; i < SF_BLK; i++) {
            float l, r, a;
            g0 += dg;
            l = L[i] * g0 * 1.9f; r = R[i] * g0 * 1.9f;
            a = l < 0 ? -l : l; if (r > a) a = r; if (-r > a) a = -r;
            fx.lim += (1.0f - fx.lim) * 0.00012f;        /* volta em ~190 ms */
            if (a * fx.lim > 30000.0f) fx.lim = 30000.0f / a;
            l *= fx.lim; r *= fx.lim;
            if (a * fx.lim > pk) pk = a * fx.lim;
            out[2 * i] = (int32_t)(l * m);               /* 24 bits */
            out[2 * i + 1] = (int32_t)(r * m);
        }
        if (pk > peak_) peak_ = (int)pk;
    }
}
