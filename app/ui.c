/* (textos em Latin-1, com escapes octais: \343 = a com til) */
/* SPDX-License-Identifier: MPL-2.0 */
/* As telas e os controles. Uma pagina fica; mexer num knob ou fader mostra a pagina dele por um instante e volta. */
enum { PG_PLAY, PG_ENV, PG_FILT, PG_REV, PG_EQ, PG_MIX, PG_LIB, PG_LAYER, PG_BANK, PG_SETUP, NPAGES };
#define OVER_MS 1600u
#define HOLD_MS 900u
static struct {
    int page, over, hot, drawn, full;
    uint32_t over_until, btn, sbtn, at[NB], done;
    uint32_t pads_down, pads_done, pad_at[16];
    int fad[4], fad_seen[4];                 /* ultimo valor; -1 ainda nao lido */
    uint8_t caught[4];
    uint32_t quiet_at, wave_at, live_at;
    uint32_t k_head, k_wave, k_keys, k_cells, k_graph;
    uint8_t peaks[58];
    int pk_snd, pk_smp;
    char msg[2][24];
    uint32_t msg_until;
    int split_key;                           /* CHORD segurado: a proxima tecla e o ponto de corte */
    uint32_t split_notes;
    int drawn_msg, booted;
    uint32_t boot_t0;
} ui;

/* ------------------------------------------------------------ valores em texto */
static char *put(char *t, const char *s) { while (*s) *t++ = *s++; *t = 0; return t; }
static char *puti(char *t, int v)
{
    char b[12];
    int n = 0;
    if (v < 0) { *t++ = '-'; v = -v; }
    do b[n++] = (char)('0' + v % 10); while ((v /= 10) && n < 11);
    while (n) *t++ = b[--n];
    *t = 0;
    return t;
}
static void put1(char *t, float v, const char *u)        /* uma casa, com virgula */
{
    int k = (int)(v * 10.0f + 0.5f);
    t = puti(t, k / 10);
    if (k % 10 && k < 1000) { *t++ = ','; *t++ = (char)('0' + k % 10); }
    put(t, u);
}
static void t_pct(char *t, float x) { put(puti(t, (int)(x * 100.0f + 0.5f)), "%"); }
static void t_ms(char *t, float ms) { if (ms < 999.5f) put(puti(t, (int)(ms + 0.5f)), " ms"); else put1(t, ms * 0.001f, " s"); }
static void t_hz(char *t, float x) { float h = 20.0f * sf_pow2(9.96578428f * x); if (h < 999.5f) put(puti(t, (int)(h + 0.5f)), " Hz"); else put1(t, h * 0.001f, "k"); }
static void t_db(char *t, int v) { int d = (int)((v - 50) * 0.24f + (v > 50 ? 0.5f : -0.5f)); if (d > 0) *t++ = '+'; put(puti(t, d), " dB"); }

/* ------------------------------------------------------------ os parametros */
enum { P_A, P_D, P_S, P_R, P_CUT, P_RES, P_ENV, P_LFO,                                  /* do timbre */
       P_REV, P_TYPE, P_SIZE, P_PRE, P_BRI, P_LO, P_MI, P_HI, P_CMP, P_CHO, P_DEL, P_DTIME,   /* efeitos, ordem de sf_fx */
       P_LVA, P_LVB, P_OCTA, P_OCTB, P_CURVE, P_LIGHT, P_TUNE, P_JACK, P_SRC, P_NONE };
static const uint8_t CELLS[NPAGES][4] = {
    {P_CUT, P_RES, P_ENV, P_REV}, {P_A, P_D, P_S, P_R}, {P_CUT, P_RES, P_ENV, P_LFO}, {P_SIZE, P_PRE, P_BRI, P_REV}, {P_LO, P_MI, P_HI, P_CMP},
    {P_CHO, P_DEL, P_DTIME, P_CMP}, {P_NONE, P_NONE, P_NONE, P_NONE}, {P_LVA, P_LVB, P_OCTA, P_OCTB}, {P_NONE, P_NONE, P_NONE, P_NONE}, {P_CURVE, P_LIGHT, P_TUNE, P_JACK}};
static const uint8_t FADERS[2][4] = {{P_A, P_D, P_S, P_R}, {P_CHO, P_DEL, P_REV, P_CMP}};
static const char *const CURVES[4] = {"Leve", "Normal", "Firme", "Fixo"}, *const JACKS[3] = {"Auto", "Aberto", "Fechado"};

static void bases(float *b)
{
    const sf_zone *z = sf_zone_of(&bank[set.snd >> 6], set.snd & 63, 60);
    sf_base(z, b, b + 1, b + 2, b + 3, b + 4, b + 5, b + 6, b + 7);
}
static float val(int p)                      /* 0..1, como o knob mostra */
{
    float b[8];
    if (p <= P_LFO) {
        float x;
        bases(b);
        x = b[p] + ((const int8_t *)edit_of(set.snd))[p] * 0.01f;
        return x < 0 ? 0 : x > 1 ? 1 : x;
    }
    if (p == P_TYPE) return set.fx.type / 3.0f;
    if (p <= P_DTIME) return ((const uint8_t *)&set.fx)[p - P_REV] * 0.01f;
    switch (p) {
    case P_LVA: return set.lva * 0.01f;
    case P_LVB: return set.lvb * 0.01f;
    case P_OCTA: return (set.octa + 2) * 0.25f;
    case P_OCTB: return (set.octb + 2) * 0.25f;
    case P_CURVE: return set.curve / 3.0f;
    case P_LIGHT: return set.light / 3.0f;
    case P_TUNE: return (set.tune + 50) * 0.01f;
    case P_JACK: return set.jack * 0.5f;
    }
    return 0;
}
static const char *label(int p)
{
    static const char *const L[] = {"Attack", "Decay", "Sustain", "Release", "Corte", "Resson.", "Env filtro", "Vibrato", "Reverb", "Tipo", "Tamanho", "Pr\351", "Brilho", "Grave",
        "M\351dio", "Agudo", "Compres.", "Chorus", "Delay", "Tempo", "N\355vel A", "N\355vel B", "Oitava A", "Oitava B", "Toque", "Luz pads", "Afina\347\343o", "Pedal"};
    return p < P_SRC ? L[p] : "";
}
static void value(int p, char *t)
{
    float x = val(p);
    t[0] = 0;
    switch (p) {
    case P_A: case P_D: case P_R: t_ms(t, sf_x2ms(x)); break;
    case P_CUT: t_hz(t, x); break;
    case P_LO: case P_MI: case P_HI: t_db(t, ((const uint8_t *)&set.fx)[p - P_REV]); break;
    case P_PRE: t_ms(t, x * 120.0f); break;
    case P_DTIME: t_ms(t, (1100 + (16384 - 1200) * x) / 22.05f); break;
    case P_OCTA: case P_OCTB: { int o = p == P_OCTA ? set.octa : set.octb; if (o > 0) *t++ = '+'; puti(t, o); break; }
    case P_CURVE: put(t, CURVES[set.curve]); break;
    case P_LIGHT: put(puti(t, 25 * (set.light + 1)), "%"); break;
    case P_TUNE: if (set.tune > 0) *t++ = '+'; puti(t, set.tune); break;
    case P_JACK: put(t, JACKS[set.jack]); break;
    default: t_pct(t, x);
    }
}
static int8_t step8(int v, int d, int lo, int hi) { return (int8_t)clamp(v + d, lo, hi); }
/* muda p para x (0..1); usado por knobs (passo), faders e MIDI */
static void set_val(int p, float x)
{
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    if (p <= P_LFO) {
        float b[8], d;
        int8_t *e = (int8_t *)edit_of(set.snd);
        int v;
        bases(b);
        d = (x - b[p]) * 100.0f;
        v = (int)(d < 0 ? d - 0.5f : d + 0.5f);
        v = clamp(v, -100, 100);
        if (v == e[p]) return;
        e[p] = (int8_t)v;
        ed_dirty = 1;
        changed_at = plat_ms();
        parts_apply();
        return;
    }
    if (p <= P_DTIME) {
        uint8_t *f = (uint8_t *)&set.fx + (p - P_REV), v = p == P_TYPE ? (uint8_t)(x * 3.0f + 0.5f) : (uint8_t)(x * 100.0f + 0.5f);
        if (v == *f) return;
        *f = v;
        fx_apply_all();
    } else if (p == P_LVA) { set.lva = (uint8_t)(x * 100.0f + 0.5f); parts_apply(); }
    else if (p == P_LVB) { set.lvb = (uint8_t)(x * 100.0f + 0.5f); parts_apply(); }
    touched();
}
static void turn(int p, int d)               /* um knob, em cliques */
{
    int ad = d < 0 ? -d : d, f = ad >= 4 ? 4 : ad >= 2 ? 2 : 1;
    switch (p) {
    case P_NONE: return;
    case P_OCTA: set.octa = step8(set.octa, d > 0 ? 1 : -1, -2, 2); break;
    case P_OCTB: set.octb = step8(set.octb, d > 0 ? 1 : -1, -2, 2); break;
    case P_CURVE: set.curve = (uint8_t)step8(set.curve, d > 0 ? 1 : -1, 0, 3); touch_build(); break;
    case P_LIGHT: set.light = (uint8_t)step8(set.light, d > 0 ? 1 : -1, 0, 3); break;
    case P_TUNE: set.tune = step8(set.tune, d, -50, 50); break;
    case P_JACK: set.jack = (uint8_t)step8(set.jack, d > 0 ? 1 : -1, 0, 2); au.jack_init = au.jack_n = 0; break;
    case P_TYPE: set_val(p, (set.fx.type + (d > 0 ? 1 : -1)) / 3.0f); break;
    default: set_val(p, val(p) + d * f * 0.01f); break;
    }
    touched();
}
static int page_of(int p, int *hot)          /* a pagina que mostra p */
{
    static const uint8_t ORDER[] = {PG_ENV, PG_FILT, PG_REV, PG_MIX, PG_EQ, PG_LAYER, PG_SETUP};
    uint32_t i;
    int k;
    for (i = 0; i < sizeof ORDER; i++)
        for (k = 0; k < 4; k++) if (CELLS[ORDER[i]][k] == p) { *hot = k; return ORDER[i]; }
    *hot = -1;
    return p == P_TYPE ? PG_REV : PG_PLAY;
}

/* ------------------------------------------------------------ timbres */
static void show(int pg, int hot) { ui.over = pg; ui.hot = hot; ui.over_until = plat_ms() + OVER_MS; }
static int flat(uint32_t s) { return s & USER ? nsnd(0) + (int)(s & 63u) : (int)(s & 63u); }
static uint8_t unflat(int i) { return (uint8_t)(i < nsnd(0) ? (uint32_t)i : USER | (uint32_t)(i - nsnd(0))); }
static void pick(uint32_t s)
{
    if (!snd_ok(s) || s == set.snd) return;
    set.snd = (uint8_t)s;
    memset(ui.caught, 0, sizeof ui.caught);  /* os faders esperam passar pelo valor novo */
    parts_apply();
    touched();
}
static void pick_step(int d) { pick(unflat(clamp(flat(set.snd) + d, 0, nsnd(0) + nsnd(1) - 1))); }
static void pick_family(int d)
{
    int f = pre_of(set.snd)->fam, n = nsnd(0) + nsnd(1), k, i;
    for (k = f + d; k >= 0 && k < 8; k += d)
        for (i = 0; i < n; i++) if (pre_of(unflat(i))->fam == k) { pick(unflat(i)); return; }
}
static void full_name(uint32_t s, char *t) { const sf_preset *p = pre_of(s); t = put(t, p->l1); if (p->l2[0]) { *t++ = ' '; put(t, p->l2); } }

void app_say(const char *a, const char *b)
{
    int i;
    for (i = 0; i < 23 && a && a[i]; i++) ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23 && b && b[i]; i++) ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1400u;
}

/* ------------------------------------------------------------ desenho */
static uint32_t hash(uint32_t h, uint32_t v) { h ^= v; h *= 16777619u; return h ^ h >> 13; }
static void cells(int pg, int hot, uint16_t c)
{
    int i;
    char t[16];
    for (i = 0; i < 4; i++) {
        int p = CELLS[pg][i], x = 4 + 59 * i, on = i == hot;
        uint16_t bg = on ? c : K_PANEL, fg = on ? K_BLACK : K_TEXT;
        if (p == P_NONE) continue;
        fill(x, 189, 55, 47, bg);
        text(x + 4, 205, &F16, label(p), on ? K_BLACK : K_DIM, 'l', 51);
        value(p, t);
        text(x + 4, 228, tw(&F22, t) > 50 ? &F19 : &F22, t, fg, 'l', 51);
        fill(x, 233, (int)(val(p) * 55.0f + 0.5f), 3, on ? K_BLACK : c);
        {   /* o fader fora do lugar: um risco branco mostra onde ele esta */
            int k;
            for (k = 0; k < 4; k++)
                if (FADERS[set.fbank][k] == p && !ui.caught[k] && ui.fad[k] >= 0) fill(x + ui.fad[k] * 53 / 127, 230, 2, 6, on ? K_BLACK : K_WHITE);
        }
    }
}
static void head(const char *title, uint16_t c)
{
    char t[32];
    text(8, 23, &F22, title, K_TEXT, 'l', 0);
    full_name(set.snd, t);
    text(232, 22, &F16, t, c, 'r', 0);
}
#define WKW 10.5454545f
static const uint8_t BLK[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
static void keys_strip(int y, int h, int bh, uint16_t base, uint16_t ca, uint16_t cb, int split, int note0)
{
    int pass, k, w;
    for (pass = 0; pass < 2; pass++)
        for (k = 0, w = 0; k < 37; k++) {
            int note = note0 + k, lit = note >= 0 && note < 128 && (au.lit[note >> 5] >> (note & 31) & 1u), b = BLK[k % 12];
            uint16_t c = split >= 0 ? (note < split ? ca : cb) : lit ? cb : base;
            if (b) {
                if (pass) { int x = (int)(4 + w * WKW + 0.5f) - 3; fill(x, y, 7, bh, K_BLACK); if (lit) fill(x + 1, y, 5, bh - 1, split >= 0 ? K_WHITE : cb); }
            } else {
                if (!pass) { int x0 = (int)(4 + w * WKW + 0.5f), x1 = (int)(4 + (w + 1) * WKW + 0.5f); fill(x0, y, x1 - x0 - 1, h, lit && split >= 0 ? K_WHITE : c); }
                w++;
            }
        }
}
static void draw_play(int force)
{
    const sf_preset *p = pre_of(set.snd);
    const sf_bank *b = &bank[set.snd >> 6];
    uint16_t c = FAMC[p->fam];
    const sf_zone *z = sf_zone_of(b, set.snd & 63, clamp(au.last_note, 0, 127));
    int nv = sf_active(), msg = ui.msg_until && plat_ms() < ui.msg_until;
    uint32_t k;
    char t[24];
    k = hash(hash(hash(7, set.snd), (uint32_t)nv), (uint32_t)(msg ? ui.msg_until : set.mode));
    if (force || k != ui.k_head) {
        ui.k_head = k;
        fill(0, 0, SW, 25, K_BLACK);
        if (msg) { int x = text(8, 19, &F16, ui.msg[0], c, 'l', 0); text(x + 6, 19, &F16, ui.msg[1], K_TEXT, 'l', 0); }
        else {
            int x, w;
            t[0] = (char)('0' + ((set.snd & 63) + 1) / 10);
            puti(t + 1, ((set.snd & 63) + 1) % 10);
            x = text(8, 19, &F16, t, c, 'l', 0);
            text(x + 6, 19, &F16, set.mode == MODE_SPLIT ? "Divis\343o" : set.mode == MODE_LAYER ? "Camada" : FAMN[p->fam], c, 'l', 0);
            w = tw(&F16, set.snd & USER ? "USU" : "INT");
            rfill(232 - w - 10, 6, w + 10, 17, K_GRID, K_BLACK);
            text(227, 19, &F16, set.snd & USER ? "USU" : "INT", K_TEXT, 'r', 0);
            put(puti(t, nv), nv == 1 ? " voz" : " vozes");
            text(232 - w - 16, 19, &F16, t, K_DIM, 'r', 0);
        }
        dirty(0, 25);
    }
    if (force) {
        fill(0, 25, SW, 73, K_BLACK);
        text(7, 57, &F39, p->l1, K_TEXT, 'l', 232);
        text(7, 90, &F39, p->l2, K_TEXT, 'l', 232);
    }
    if (force || ui.pk_snd != set.snd || ui.pk_smp != z->smp) { sf_peaks(b, z->smp, ui.peaks, 58); ui.pk_snd = set.snd; ui.pk_smp = z->smp; ui.k_wave = 0; }
    {
        int16_t hd[8];
        int n = sf_heads(hd, 8, b, 0), i;
        k = hash(3, (uint32_t)n);
        for (i = 0; i < n; i++) k = hash(k, (uint32_t)(hd[i] * 228 / 1000));
        if (force || ui.k_wave == 0 || (k != ui.k_wave && plat_ms() - ui.wave_at >= 40u)) {
            const sf_smp *s = &b->smp[z->smp];
            ui.k_wave = k ? k : 1;
            ui.wave_at = plat_ms();
            fill(0, 100, SW, 58, K_BLACK);
            if (s->ll) { int x0 = 6 + (int)((float)s->ls * 228.0f / s->len), x1 = 234; fill(x0, 100, x1 - x0, 58, K_PANEL); }
            for (i = 0; i < 58; i++) { int h = ui.peaks[i] * 28 / 255; if (h < 1) h = 1; fill(5 + i * 4, 129 - h, 2, 2 * h, c); }
            for (i = 0; i < n; i++) fill(5 + hd[i] * 228 / 1000, 100, 2, 58, K_WHITE);
        }
    }
    k = hash(hash(hash(hash(hash(5, au.lit[0]), au.lit[1]), au.lit[2]), au.lit[3]), (uint32_t)(set.octave + 9));
    if (force || k != ui.k_keys) { ui.k_keys = k; fill(0, 163, SW, 22, K_BLACK); keys_strip(163, 22, 13, K_KEY, 0, c, -1, 48 + 12 * set.octave); }
}
static void draw_env(uint16_t c)
{
    curve_t k;
    int j;
    float o[8];
    fill(0, 32, SW, 152, K_BLACK);
    for (j = 1; j < 4; j++) fill(4 + 58 * j, 36, 1, 144, K_GRID);
    fill(4, 179, 232, 1, K_GRID);
    bases(o);
    for (j = 0; j < 2; j++) {                /* o original do SF2 pontilhado, o atual cheio */
        float a = j ? val(P_A) : o[0], d = j ? val(P_D) : o[1], s = j ? val(P_S) : o[2], r = j ? val(P_R) : o[3], ys = 179 - 138 * s, xa = 4 + 54 * a, xd = 62 + 54 * d, xr = 178 + 56 * r;
        k.n = 0;
        cv(&k, 4, 179); cv(&k, xa + 0.5f, 41); cv(&k, 62, 41);
        cv_ease(&k, xd, ys, 12);
        cv(&k, 178, ys);
        cv_ease(&k, xr + 1, 179, 12);
        if (!j) { const sf_edit *e = edit_of(set.snd); if (e->a || e->d || e->s || e->r) stroke_dots(&k, K_DIM); continue; }
        area(&k, 179, c, 8);
        stroke(&k, 1.6f, c);
        seg(xa + 0.5f, 41, xa + 0.5f, 41, 4.5f, K_WHITE); seg(xd, ys, xd, ys, 4.5f, K_WHITE); seg(149, ys, 149, ys, 4.5f, K_WHITE); seg(xr, 178, xr, 178, 4.5f, K_WHITE);
    }
}
static void draw_filter(uint16_t c)
{
    curve_t k;
    float X = 4 + 232 * val(P_CUT), pk = 88 - 48 * val(P_RES);
    int j, n0;
    fill(0, 32, SW, 152, K_BLACK);
    for (j = 1; j < 4; j++) fill(4 + 58 * j, 36, 1, 144, K_GRID);
    fill(4, 88, 232, 1, K_GRID); fill(4, 179, 232, 1, K_GRID);
    k.n = 0;
    cv(&k, 4, 88);
    if (X - 35 > 5) cv(&k, X - 35, 88);
    n0 = k.n;
    (void)n0;
    cv_ease(&k, X > 5 ? X : 5, pk, 10);
    for (j = 1; j <= 14; j++) { float t = j / 14.0f; cv(&k, X + 40 * t, pk + (179 - pk) * t * (0.35f + 0.65f * t)); }
    area(&k, 179, c, 8);
    stroke(&k, 1.6f, c);
    seg(X, pk, X, pk, 4.5f, K_WHITE);
}
static void draw_eq(uint16_t c)
{
    curve_t k;
    float a = 108 - (val(P_LO) - 0.5f) * 124, b = 108 - (val(P_MI) - 0.5f) * 124, h = 108 - (val(P_HI) - 0.5f) * 124;
    int j, g;
    fill(0, 32, SW, 152, K_BLACK);
    for (j = 1; j < 4; j++) fill(4 + 58 * j, 36, 1, 144, K_GRID);
    k.n = 0;
    cv(&k, 4, a); cv(&k, 35, a);
    cv_ease(&k, 120, b, 16);
    cv_ease(&k, 205, h, 16);
    cv(&k, 224, h);
    area(&k, 108, c, 8);
    hdots(4, 226, 108, K_DIM);
    stroke(&k, 1.6f, c);
    seg(33, a, 33, a, 4.5f, K_WHITE); seg(120, b, 120, b, 4.5f, K_WHITE); seg(207, h, 207, h, 4.5f, K_WHITE);
    g = clamp(sf_gr() * 144 / 200, 0, 144);  /* reducao do compressor, ate 20 dB */
    fill(230, 36, 6, 144, K_PANEL);
    fill(230, 36, 6, g, K_WHITE);
}
static void draw_reverb(uint16_t c)
{
    static const char *const T[4] = {"Room", "Stage", "Hall", "Plate"};
    static const float DEP[4] = {0.62f, 0.46f, 0.3f, 0.8f}, LEN[4] = {10, 20, 40, 24};
    int ty = set.fx.type, i, st = (int)(val(P_PRE) * 10.0f);
    float sz = val(P_SIZE), dep = DEP[ty] * (1.25f - sz * 0.5f), hw = 116 * dep, hh = 52 * dep, len = 6 + LEN[ty] * (0.5f + sz);
    fill(0, 0, SW, 188, K_BLACK);
    for (i = 0; i < 4; i++) { rfill(4 + 59 * i, 6, 55, 25, i == ty ? c : K_PANEL, K_BLACK); text(31 + 59 * i, 24, &F19, T[i], i == ty ? K_BLACK : K_TEXT, 'c', 0); }
    if (ty == 3) {
        for (i = 0; i < 4; i++) seg(i == 3 ? 20 : i == 1 ? 220 : 20, i == 2 ? 132 : 43, i == 3 ? 20 : 220, i == 0 ? 43 : 132, 0.8f, K_ROOM);
        for (i = 0; i < 5; i++) {
            float r = 10 + i * (10 + sz * 8), px0 = 0, py0 = 0;
            int j;
            for (j = 0; j <= 24; j++) {
                float a = j / 24.0f * 6.2831853f, a2 = a > 3.14159265f ? a - 6.2831853f : a, s, cs, q = a2 < 0 ? -a2 : a2, x, y;
                s = q * (3.14159265f - q) * 4.0f / (49.348022f - 4.0f * q * (3.14159265f - q)) * 4.0f * (a2 < 0 ? -1.0f : 1.0f);
                q = 1.5707963f - q;
                { float w = q < 0 ? -q : q; cs = w * (3.14159265f - w) * 16.0f / (49.348022f - 4.0f * w * (3.14159265f - w)) * (q < 0 ? -1.0f : 1.0f); }
                x = 120 + r * 1.1f * cs; y = 87.5f + (r * 0.62f > 42 ? 42 : r * 0.62f) * s;
                x = x < 22 ? 22 : x > 218 ? 218 : x;
                if (j) seg(px0, py0, x, y, 0.9f, c);
                px0 = x; py0 = y;
            }
        }
    } else {
        for (i = 0; i <= 5; i++) {
            float q = i == 0 ? 0 : i == 5 ? 1 : sf_pow2(0.6f * sf_log2(i / 5.0f)), w = 116 + (hw - 116) * q, h = 52 + (hh - 52) * q;
            uint16_t k = i == 0 || i == 5 ? K_ROOM : c;
            int x0 = (int)(120 - w), x1 = (int)(120 + w), y0 = (int)(91 - h), y1 = (int)(91 + h);
            fill(x0, y0, x1 - x0, 1, k); fill(x0, y1 - 1, x1 - x0, 1, k); fill(x0, y0, 1, y1 - y0, k); fill(x1 - 1, y0, 1, y1 - y0, k);
            if (i == 0) { seg(4, 39, 120 - hw, 91 - hh, 0.5f, K_ROOM); seg(236, 39, 120 + hw, 91 - hh, 0.5f, K_ROOM); seg(4, 143, 120 - hw, 91 + hh, 0.5f, K_ROOM); seg(236, 143, 120 + hw, 91 + hh, 0.5f, K_ROOM); }
        }
    }
    for (i = 0; i < 46; i++) {
        int h = i < st ? 1 : (int)(34.0f * (0.3f + val(P_REV) * 0.7f) * sf_pow2(-(i - st) / len * 2.885f) + 0.5f);
        fill(5 + i * 5, 184 - (h < 1 ? 1 : h), 3, h < 1 ? 1 : h, c);
    }
}
static void draw_mix(uint16_t c)
{
    int i;
    fill(0, 32, SW, 152, K_BLACK);
    for (i = 0; i < 4; i++) { int h = (int)(val(CELLS[PG_MIX][i]) * 145.0f); fill(4 + 59 * i, 37, 55, 145, K_PANEL); fill(4 + 59 * i, 182 - h, 55, h, c); }
}
static void draw_lib(uint16_t c)
{
    int n = nsnd(0) + nsnd(1), at = flat(set.snd), first = clamp(at - 2, 0, n > 5 ? n - 5 : 0), i;
    char t[32], k[12];
    const sf_preset *p = pre_of(set.snd);
    fill(0, 0, SW, SH, K_BLACK);
    text(8, 23, &F22, FAMN[p->fam], c, 'l', 0);
    text(232, 22, &F16, set.snd & USER ? "Banco do usu\341rio" : "Banco interno", K_DIM, 'r', 0);
    for (i = 0; i < 5 && first + i < n; i++) {
        uint32_t s = unflat(first + i);
        int y = 33 + 32 * i, on = first + i == at;
        const sf_preset *q = pre_of(s);
        if (on) fill(0, y, SW, 32, c);
        k[0] = (char)('0' + ((s & 63u) + 1u) / 10u);
        puti(k + 1, (int)(((s & 63u) + 1u) % 10u));
        text(8, y + 22, &F16, k, on ? K_BLACK : FAMC[q->fam], 'l', 0);
        full_name(s, t);
        text(38, y + 24, &F22, t, on ? K_BLACK : K_TEXT, 'l', 150);
        put(puti(k, q->kb), " KB");
        text(232, y + 22, &F16, k, on ? K_BLACK : K_DIM, 'r', 0);
    }
    for (i = 0; i < 8; i++) { int h = i == p->fam ? 24 : 10; fill(4 + 29 * i + i / 2, 234 - h, 26, h, FAMC[i]); }
}
static const char *const NOTE[12] = {"D\363", "D\363#", "R\351", "R\351#", "Mi", "F\341", "F\341#", "Sol", "Sol#", "L\341", "L\341#", "Si"};
static void draw_layer(void)
{
    const sf_preset *a = pre_of(set.snd2), *b = pre_of(set.snd);
    uint16_t ca = FAMC[a->fam], cb = FAMC[b->fam];
    char t[32], *q;
    int wa = set.mode == MODE_SPLIT ? 86 : 114, on = set.mode != MODE_ONE;
    fill(0, 0, SW, 188, K_BLACK);
    text(8, 23, &F22, set.mode == MODE_ONE ? "Um timbre" : set.mode == MODE_SPLIT ? "Divis\343o" : "Camada", K_TEXT, 'l', 0);
    if (ui.split_key) text(232, 22, &F16, "toque a tecla do corte", K_TEXT, 'r', 0);
    else if (set.mode == MODE_SPLIT) { q = put(t, "corte em "); q = put(q, NOTE[set.split % 12]); *q++ = ' '; puti(q, set.split / 12 - 1); text(232, 22, &F16, t, K_DIM, 'r', 0); }
    else text(232, 22, &F16, set.mode == MODE_ONE ? "K4 divide ou soma" : "os dois juntos", K_DIM, 'r', 0);
    fill(8, 37, wa, 62, on ? ca : K_PANEL);
    text(14, 56, &F19, a->l1, on ? K_BLACK : K_DIM, 'l', wa - 10);
    text(14, 74, &F19, a->l2, on ? K_BLACK : K_DIM, 'l', wa - 10);
    fill(12 + wa, 37, 220 - wa, 62, cb);
    text(18 + wa, 56, &F19, b->l1, K_BLACK, 'l', 210 - wa);
    text(18 + wa, 74, &F19, b->l2, K_BLACK, 'l', 210 - wa);
    text(14, 94, &F16, "K3", on ? K_BLACK : K_DIM, 'l', 0);
    text(18 + wa, 94, &F16, "K2", K_BLACK, 'l', 0);
    keys_strip(111, 70, 42, K_KEY, set.mode == MODE_SPLIT ? ca : cb, cb, set.mode == MODE_SPLIT ? set.split : 0, 48 + 12 * set.octave);
}
static void draw_bank(void)
{
    uint16_t c = FAMC[0];
    char t[40], *q;
    fill(0, 0, SW, SH, K_BLACK);
    text(8, 23, &F22, "Banco do usu\341rio", K_TEXT, 'l', 0);
    if (up.on) {
        int pc = (int)((float)up.next * 100.0f / up.size);
        put(puti(t, pc), "%");
        text(8, 90, &F39, "Recebendo", K_TEXT, 'l', 0);
        text(8, 124, &F39, t, c, 'l', 0);
        fill(8, 146, 224, 14, K_PANEL);
        fill(8, 146, 224 * pc / 100, 14, c);
        text(8, 190, &F16, "N\343o desligue nem tire o cabo.", K_DIM, 'l', 0);
    } else if (bank[1].h) {
        memcpy(t, bank[1].h->name, 12);
        t[12] = 0;
        text(8, 70, &F39, t, c, 'l', 226);
        q = puti(t, nsnd(1));
        q = put(q, nsnd(1) == 1 ? " timbre, " : " timbres, ");
        put(puti(q, (int)(bank[1].h->size >> 10)), " de 160 KB");
        text(8, 98, &F19, t, K_TEXT, 'l', 0);
        rfill(8, 122, 224, 34, set.snd & USER ? c : K_PANEL, K_BLACK);
        text(120, 145, &F19, set.snd & USER ? "K2 volta ao banco interno" : "K2 toca este banco", set.snd & USER ? K_BLACK : K_TEXT, 'c', 0);
        text(8, 190, &F16, "Para trocar, envie outro SF2 pela", K_DIM, 'l', 0);
        text(8, 208, &F16, "p\341gina do player, com o cabo USB.", K_DIM, 'l', 0);
    } else {
        text(8, 74, &F39, "Vazio", K_TEXT, 'l', 0);
        text(8, 112, &F19, "Cabem 160 KB de sons seus.", K_TEXT, 'l', 0);
        text(8, 150, &F16, "1. Ligue o teclado ao computador.", K_DIM, 'l', 0);
        text(8, 170, &F16, "2. Abra a p\341gina do player no Chrome.", K_DIM, 'l', 0);
        text(8, 190, &F16, "3. Escolha o SF2 e os timbres.", K_DIM, 'l', 0);
    }
}
static void draw_setup(void)
{
    static const char *const L[4] = {"Processador", "Vozes", "Falhas de \341udio", "Banco interno"};
    char t[24];
    int i;
    fill(0, 0, SW, 188, K_BLACK);
    text(8, 23, &F22, "Ajustes", K_TEXT, 'l', 0);
    put(put(t, "vers\343o "), APP_VERSION);
    text(232, 22, &F16, t, K_DIM, 'r', 0);
    for (i = 0; i < 4; i++) {
        int y = 58 + 26 * i;
        text(8, y, &F19, L[i], K_DIM, 'l', 0);
        if (i == 0) put(puti(t, (int)plat_cpu_pct()), "%");
        else if (i == 1) { char *q = puti(t, sf_active()); put(puti(put(q, " de "), SF_POLY), ""); }
        else if (i == 2) puti(t, (int)plat_xruns());
        else put(puti(t, nsnd(0)), " timbres");
        text(232, y, &F19, t, K_TEXT, 'r', 0);
    }
    text(8, 168, &F16, "Sons: FluidR3 GM, de Frank Wen (MIT)", K_DIM, 'l', 0);
}
static uint32_t page_key(int pg)             /* o que, mudando, redesenha a pagina */
{
    uint32_t h = 2166136261u, i;
    const uint8_t *p;
    h = hash(h, set.snd);
    if (pg == PG_PLAY) return h;
    for (p = (const uint8_t *)edit_of(set.snd), i = 0; i < 8; i++) h = hash(h, p[i]);
    for (p = (const uint8_t *)&set.fx, i = 0; i < sizeof set.fx; i++) h = hash(h, p[i]);
    if (pg == PG_LAYER) { h = hash(hash(hash(hash(h, set.snd2), set.mode), set.split), (uint32_t)ui.split_key); for (i = 0; i < 4; i++) h = hash(h, au.lit[i]); h = hash(h, (uint32_t)set.octave); }
    if (pg == PG_BANK) h = hash(hash(h, (uint32_t)up.on), up.on ? up.next * 100u / up.size : bank[1].h ? bank[1].h->crc : 0);
    if (pg == PG_SETUP) h = hash(hash(hash(h, plat_cpu_pct()), (uint32_t)sf_active()), plat_xruns());
    if (pg == PG_EQ) h = hash(h, (uint32_t)(sf_gr() / 5));
    return h;
}
static uint32_t cells_key(int pg, int hot)
{
    uint32_t h = hash(hash(hash(99, (uint32_t)pg), (uint32_t)hot + 1u), set.snd);
    int i;
    for (i = 0; i < 4; i++) {
        if (CELLS[pg][i] != P_NONE) h = hash(h, (uint32_t)(val(CELLS[pg][i]) * 1000.0f));
        h = hash(h, ui.caught[i] ? 999u : (uint32_t)ui.fad[i]);
    }
    return hash(h, set.fbank);
}
static void draw(void)
{
    uint32_t now = plat_ms(), k;
    int pg, hot, force;
    uint16_t c = FAMC[pre_of(set.snd)->fam];
    if (ui.over >= 0 && (int32_t)(now - ui.over_until) >= 0) { ui.over = -1; ui.hot = -1; }
    if (up.redraw) { up.redraw = 0; if (up.on) show(PG_BANK, -1); ui.k_graph = 0; }
    pg = ui.over >= 0 ? ui.over : ui.page;
    hot = ui.hot;
    if (ui.msg_until && (int32_t)(now - ui.msg_until) >= 0) ui.msg_until = 0;
    force = ui.full || ui.drawn != pg;
    if (force) { fill(0, 0, SW, SH, K_BLACK); ui.drawn = pg; ui.full = 0; ui.k_head = ui.k_wave = ui.k_keys = ui.k_cells = 0; }
    k = page_key(pg);
    if (pg == PG_PLAY) { draw_play(force || k != ui.k_graph); ui.k_graph = k; }
    else if (force || (k != ui.k_graph && now - ui.live_at >= (pg == PG_SETUP ? 400u : 30u))) {
        ui.k_graph = k;
        ui.live_at = now;
        if (pg == PG_ENV || pg == PG_FILT || pg == PG_EQ || pg == PG_MIX) { fill(0, 0, SW, 32, K_BLACK); head(pg == PG_ENV ? "Envelope" : pg == PG_FILT ? "Filtro" : pg == PG_EQ ? "Equalizador" : "Efeitos", c); }
        switch (pg) {
        case PG_ENV: draw_env(c); break;
        case PG_FILT: draw_filter(c); break;
        case PG_EQ: draw_eq(c); break;
        case PG_MIX: draw_mix(c); break;
        case PG_REV: draw_reverb(c); break;
        case PG_LIB: draw_lib(c); break;
        case PG_LAYER: draw_layer(); break;
        case PG_BANK: draw_bank(); break;
        case PG_SETUP: draw_setup(); break;
        }
    }
    k = cells_key(pg, hot);
    if (CELLS[pg][0] != P_NONE && (force || k != ui.k_cells)) { ui.k_cells = k; cells(pg, hot, c); }
    if (ui.msg_until && pg != PG_PLAY && !ui.drawn_msg) {       /* um aviso curto sobre as outras paginas */
        int w;
        char t[52], *q = put(t, ui.msg[0]);
        if (ui.msg[1][0]) { *q++ = ' '; put(q, ui.msg[1]); }
        w = tw(&F19, t) + 24;
        rfill(120 - w / 2, 98, w, 34, K_TEXT, K_BLACK);
        text(120, 121, &F19, t, K_BLACK, 'c', 0);
        ui.drawn_msg = 1;
    } else if (!ui.msg_until && ui.drawn_msg) { ui.drawn_msg = 0; ui.full = pg != PG_PLAY; }
    flush();
}

/* ------------------------------------------------------------ luzes */
static void lights(uint32_t held)
{
    static const uint8_t ON[4] = {90, 140, 200, 255}, DIM[4] = {10, 18, 30, 44};
    uint32_t b = 0;
    int i, pg = ui.page;
    for (i = 0; i < 16; i++) {
        int ok = snd_ok(set.fav[i]), l = (ok && set.fav[i] == set.snd) || (held >> i & 1u) ? ON[set.light] : DIM[set.light];
        const uint8_t *c = FAMRGB[pre_of(set.fav[i])->fam];
        if (!ok) l = 0;
        plat_pad_rgb(i, (uint8_t)(c[0] * l / 255), (uint8_t)(c[1] * l / 255), (uint8_t)(c[2] * l / 255));
    }
    if (pg == PG_LIB) b |= 1u << B_HOME;
    if (pg == PG_ENV || pg == PG_FILT) b |= 1u << B_EDIT;
    if (pg == PG_REV || pg == PG_EQ || pg == PG_MIX) b |= 1u << B_FX;
    if (pg == PG_LAYER || set.mode != MODE_ONE) b |= 1u << B_ENV;
    if (pg == PG_BANK) b |= 1u << B_SAVE;
    if (pg == PG_SETUP) b |= 1u << B_GLO;
    if (set.octave < 0) b |= 1u << B_OCTDN;
    if (set.octave > 0) b |= 1u << B_OCTUP;
    plat_smk_leds((set.fbank ? 1u << SB_FADER_BANK : 0u) | (pg == PG_EQ ? 1u << SB_KNOB_BANK : 0u));
    plat_lights(b, 0, 0, 0, 0);
}

/* ------------------------------------------------------------ controles */
static void page_to(int pg) { ui.page = pg; ui.over = -1; ui.hot = -1; }
static void cycle(const int8_t *l)           /* o botao passa pelas suas paginas e volta a tocar */
{
    int i;
    for (i = 0; l[i] >= 0; i++) if (l[i] == ui.page) { page_to(l[i + 1] >= 0 ? l[i + 1] : PG_PLAY); return; }
    page_to(l[0]);
}
static void faders_input(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        int v = plat_fader(i), p = FADERS[set.fbank][i], hot, pg, t;
        if (v < 0) continue;
        if (ui.fad[i] < 0) { ui.fad[i] = ui.fad_seen[i] = v; continue; }
        if (v - ui.fad[i] < 2 && ui.fad[i] - v < 2 && !((v == 0 || v == 127) && v != ui.fad[i])) continue;   /* tremor */
        t = (int)(val(p) * 127.0f + 0.5f);
        if (!ui.caught[i] && ((ui.fad[i] <= t && v >= t) || (ui.fad[i] >= t && v <= t) || (v - t < 4 && t - v < 4) || (ui.fad[i] - t < 4 && t - ui.fad[i] < 4))) ui.caught[i] = 1;
        ui.fad[i] = v;
        if (ui.caught[i]) set_val(p, v / 127.0f);
        pg = page_of(p, &hot);
        if (ui.page != pg) show(pg, hot); else { ui.hot = hot; ui.over = pg; ui.over_until = plat_ms() + OVER_MS; }
    }
}
static void midi_controls(void)              /* CC e troca de timbre que a interrupcao separou */
{
    while (cc_r != cc_w) {
        uint32_t e = ccq[cc_r % CCQ], cc = e >> 8, v = e & 127u;
        static const int8_t MAP[6] = {P_S, P_RES, P_R, P_A, P_CUT, P_D};   /* CC 70..75 */
        cc_r = cc_r + 1u;
        if (cc == 128u) pick(unflat(clamp((int)v, 0, nsnd(0) + nsnd(1) - 1)));
        else { int p = cc >= 70u && cc <= 75u ? MAP[cc - 70u] : cc == 91u ? P_REV : cc == 93u ? P_CHO : P_DEL, i; set_val(p, v / 127.0f); for (i = 0; i < 4; i++) if (FADERS[set.fbank][i] == p) ui.caught[i] = 0; }
    }
}
static void pads_input(uint32_t now)
{
    uint32_t hits = plat_pad_hits(), held = plat_pads_held();
    int p;
    for (p = 0; p < 16; p++) {
        uint32_t b = 1u << p;
        if ((hits & b) && !(ui.pads_down & b) && now - ui.pad_at[p] >= 120u) {
            ui.pads_down |= b; ui.pads_done &= ~b; ui.pad_at[p] = now;
        }
        if (!(ui.pads_down & b)) continue;
        if ((held & b) && !(ui.pads_done & b) && now - ui.pad_at[p] >= HOLD_MS) {
            char t[12];
            set.fav[p] = set.snd;
            ui.pads_done |= b;
            touched();
            puti(put(t, "PAD "), p + 1);
            app_say("SALVO NO", t);
        }
        if (!(held & b)) {                   /* o toque curto escolhe ao soltar; o longo guarda */
            if (!(ui.pads_done & b)) pick(set.fav[p]);
            ui.pads_down &= ~b;
        }
    }
    lights(held);
}
static void input(void)
{
    static const int8_t L_LIB[] = {PG_LIB, -1}, L_PARA[] = {PG_ENV, PG_FILT, -1}, L_FX[] = {PG_REV, PG_EQ, PG_MIX, -1}, L_LAY[] = {PG_LAYER, -1}, L_BANK[] = {PG_BANK, -1}, L_SET[] = {PG_SETUP, -1}, L_EQ[] = {PG_EQ, -1};
    uint32_t btn = plat_buttons(), sb = plat_smk_buttons(), down = btn & ~ui.btn, up_ = ui.btn & ~btn, sd = sb & ~ui.sbtn, now = plat_ms();
    int i, e, pg;
    for (i = 0; i < NB; i++) if (down >> i & 1u) { ui.at[i] = now; ui.done &= ~(1u << i); }
    if (down & 1u << B_HOME) cycle(L_LIB);
    if (down & 1u << B_FX) cycle(L_FX);
    if (down & 1u << B_SAVE) cycle(L_BANK);
    if (down & 1u << B_GLO) cycle(L_SET);
    if (down & 1u << B_OCTDN && set.octave > -3) { set.octave--; touched(); }
    if (down & 1u << B_OCTUP && set.octave < 3) { set.octave++; touched(); }
    if (down & 1u << B_REC) { au.panic = 1; app_say("SIL\312NCIO", ""); }
    /* PARA: toque curto troca de pagina ao soltar; segurado, o timbre volta ao original do SF2 */
    if ((btn & 1u << B_EDIT) && !(ui.done & 1u << B_EDIT) && now - ui.at[B_EDIT] >= HOLD_MS) {
        ui.done |= 1u << B_EDIT;
        memset(edit_of(set.snd), 0, sizeof(sf_edit));
        memset(ui.caught, 0, sizeof ui.caught);
        ed_dirty = 1;
        changed_at = now;
        parts_apply();
        app_say("TIMBRE ORIGINAL", "");
    }
    if ((up_ & 1u << B_EDIT) && !(ui.done & 1u << B_EDIT)) cycle(L_PARA);
    /* CHORD: toque curto abre a divisao; segurado, a proxima tecla e o ponto de corte */
    if ((btn & 1u << B_ENV) && !(ui.done & 1u << B_ENV) && now - ui.at[B_ENV] >= 400u) { ui.done |= 1u << B_ENV; page_to(PG_LAYER); ui.split_key = 1; ui.split_notes = au.notes; }
    if (ui.split_key && au.notes != ui.split_notes) { set.split = (uint8_t)clamp(au.last_note, 24, 108); set.mode = MODE_SPLIT; ui.split_key = 0; parts_apply(); touched(); }
    if (up_ & 1u << B_ENV) { if (!(ui.done & 1u << B_ENV)) cycle(L_LAY); ui.split_key = 0; }
    ui.btn = btn;
    if (sd & 1u << SB_LEFT) pick_step(-1);
    if (sd & 1u << SB_RIGHT) pick_step(1);
    if (sd & 1u << SB_KNOB_BANK) cycle(L_EQ);
    if (sd & 1u << SB_FADER_BANK) { set.fbank ^= 1; memset(ui.caught, 0, sizeof ui.caught); touched(); app_say("FADERS:", set.fbank ? "EFEITOS" : "ADSR"); }
    ui.sbtn = sb;
    /* K2 timbre, K3 familia, K4 tipo de reverb; na pagina Divisao: K2 e K3 os dois timbres, K4 o modo */
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (ui.page == PG_BANK && bank[1].h) { pick(e > 0 ? USER : 0); }
        else { pick_step(e); if (ui.page != PG_LAYER) show(PG_LIB, -1); }
    }
    if ((e = plat_enc(EN_ALGO)) != 0) {
        if (ui.page == PG_LAYER) { set.snd2 = unflat(clamp(flat(set.snd2) + e, 0, nsnd(0) + nsnd(1) - 1)); parts_apply(); touched(); }
        else { pick_family(e > 0 ? 1 : -1); show(PG_LIB, -1); }
    }
    if ((e = plat_enc(EN_PRESET)) != 0) {
        if (ui.page == PG_LAYER) { set.mode = (uint8_t)step8(set.mode, e > 0 ? 1 : -1, 0, NMODE - 1); parts_apply(); touched(); }
        else { turn(P_TYPE, e); if (ui.page != PG_REV) show(PG_REV, -1); }
    }
    for (i = 0; i < 4; i++)                  /* K5..K8: as quatro celulas da pagina */
        if ((e = plat_enc(EN_K1 + i)) != 0) {
            int p = CELLS[ui.page][i], hot;
            if (p == P_NONE) p = CELLS[PG_PLAY][i];
            turn(p, e);
            memset(ui.caught, 0, sizeof ui.caught);
            pg = page_of(p, &hot);
            for (hot = 0; hot < 4 && CELLS[ui.page][hot] != p; hot++) {}
            if (hot < 4 && ui.page != PG_PLAY) show(ui.page, hot);
            else { pg = page_of(p, &hot); show(pg, hot); }
        }
    faders_input();
    midi_controls();
    pads_input(now);
    /* guarda sozinho quando o som para (gravar cala o audio por um instante) */
    if (sf_active()) ui.quiet_at = now;
    if (!up.on && (set_dirty || ed_dirty) && now - changed_at > 2000u && now - ui.quiet_at > 1500u) {
        if (ed_dirty) { if (plat_store_save(OBJ_EDITS, &ed, sizeof ed) == 0) ed_dirty = 0; else changed_at = now; }
        else if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) set_dirty = 0;
        else changed_at = now;
    }
    if (up.on && now - up.at > 8000u) { up.on = 0; up.redraw = 1; app_say("ENVIO PAROU", ""); }
}
void app_input_only(void) { input(); }

static void abertura(void)
{
    int i;
    fill(0, 0, SW, SH, K_BLACK);
    for (i = 0; i < 58; i++) {               /* a onda nas cores das familias */
        float x = i / 57.0f, e = sf_pow2(-3.2f * x) * (0.35f + 0.65f * ((i * 37) % 11) / 10.0f);
        int h = 2 + (int)(44.0f * e);
        fill(5 + i * 4, 84 - h, 2, 2 * h, FAMC[i * 8 / 58]);
    }
    text(120, 168, &F39, "SF2 Player", K_TEXT, 'c', 0);
    text(120, 194, &F19, "Music Place", FAMC[0], 'c', 0);
    put(put(ui.msg[0], "vers\343o "), APP_VERSION);
    text(120, 222, &F16, ui.msg[0], K_DIM, 'c', 0);
    flush();
}
void app_splash(void) { abertura(); }
void app_ui_init(void)
{
    int i;
    plat_smk_pads(SMK_PADS_OWN);
    plat_pad_lights(1);
    ui.drawn = -1;
    ui.over = ui.hot = -1;
    ui.full = 1;
    ui.pk_snd = -1;
    ui.msg_until = 0;
    for (i = 0; i < 4; i++) ui.fad[i] = -1;
    ui.boot_t0 = plat_ms();
    if (!ui.booted) abertura();
}
void app_frame(void)
{
    input();
    if (!ui.booted) {
        if (plat_ms() - ui.boot_t0 < 1200u && !ui.btn && !ui.sbtn && !au.notes) return;   /* a abertura; qualquer controle pula */
        ui.booted = 1;
        ui.full = 1;
    }
    draw();
}

#ifdef PLAT_HOST
#include <stdio.h>
int sf_host_answer = -1;
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d)
{
    (void)b; (void)c; (void)d;
    if (!strcmp(cmd, "sysexfile")) {         /* quadros: u16 tamanho + bytes entre F0 e F7; para no primeiro erro */
        FILE *f = fopen(a, "rb");
        static uint8_t q[640];
        int n, lo, hi;
        sf_host_answer = -1;
        while (f && (lo = fgetc(f)) != EOF && (hi = fgetc(f)) != EOF) {
            n = lo | hi << 8;
            if (n > 638 || fread(q, 1, (size_t)n, f) != (size_t)n) break;
            app_sysex(q, (uint32_t)n);
            if (sf_host_answer) break;
        }
        if (f) fclose(f);
        return 1;
    }
    if (!strcmp(cmd, "benchvoices")) return 1;
    return 0;
}
int app_expect(const char *w, int *got)
{
    if (!strcmp(w, "page")) *got = ui.over >= 0 ? ui.over : ui.page;
    else if (!strcmp(w, "snd")) *got = set.snd;
    else if (!strcmp(w, "snd2")) *got = set.snd2;
    else if (!strcmp(w, "voices")) *got = sf_active();
    else if (!strcmp(w, "mode")) *got = set.mode;
    else if (!strcmp(w, "split")) *got = set.split;
    else if (!strcmp(w, "octave")) *got = set.octave;
    else if (!strcmp(w, "type")) *got = set.fx.type;
    else if (!strcmp(w, "fbank")) *got = set.fbank;
    else if (!strcmp(w, "sustain")) *got = au.sus_now;
    else if (!strcmp(w, "vel")) *got = (int)au.last_vel;
    else if (!strcmp(w, "dirty")) *got = set_dirty | ed_dirty;
    else if (!strcmp(w, "user")) *got = nsnd(1);
    else if (!strcmp(w, "answer")) *got = sf_host_answer;
    else if (!strncmp(w, "fav", 3)) *got = set.fav[clamp(atoi(w + 3) - 1, 0, 15)];
    else if (!strncmp(w, "val", 3)) *got = (int)(val(clamp(atoi(w + 3), 0, P_JACK)) * 100.0f + 0.5f);
    else if (!strncmp(w, "edit", 4)) *got = ((const int8_t *)edit_of(set.snd))[clamp(atoi(w + 4), 0, 7)];
    else return 0;
    return 1;
}
#endif
