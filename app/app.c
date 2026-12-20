/* SPDX-License-Identifier: MPL-2.0 */
/* SF2 Player para a SMK-37. Teclas, rodas, pedal e MIDI sao lidos na interrupcao de audio (app_render); botoes, knobs,
 * faders, pads e telas no laco principal (app_frame). O motor esta em dsp/sf.c.
 * Parte do arquivo unico do fm1-base (gfx.c, announce.c ja incluidos). */
#include "dsp/sf.h"
#include "sf_bank_data.h"
#include "draw.c"

/* ------------------------------------------------------------ ajustes guardados */
#define SET_MAGIC 0x31504653u                /* "SFP1" */
#define USER 64u                             /* som = indice | USER para o banco do usuario */
enum { MODE_ONE, MODE_SPLIT, MODE_LAYER, NMODE };
typedef struct {
    uint32_t magic;
    uint8_t snd, snd2, mode, split, lva, lvb;
    int8_t octa, octb, octave, tune;
    uint8_t curve, light, jack, fbank, rsv0, rsv1;
    sf_fx fx;
    uint8_t fav[16];
} settings_t;
static settings_t set;
static struct {
    uint32_t magic, user_crc, rsv;           /* os ajustes do banco do usuario valem so para aquele banco */
    sf_edit e[2][SF_MAXPRE];
} ed;
static uint8_t set_dirty, ed_dirty;
static uint32_t changed_at;
static sf_bank bank[2];                      /* 0 de fabrica, 1 do usuario */

static int nsnd(int b) { return bank[b].h ? bank[b].h->npre : 0; }
static int snd_ok(uint32_t s) { return (int)(s & 63u) < nsnd(s >> 6 & 1u) && s < 128u; }
static const sf_preset *pre_of(uint32_t s) { return snd_ok(s) ? &bank[s >> 6].pre[s & 63u] : &bank[0].pre[0]; }
static sf_edit *edit_of(uint32_t s) { return &ed.e[s >> 6 & 1u][s & 63u]; }

static void settings_defaults(void)
{
    int i;
    memset(&set, 0, sizeof set);
    set.magic = SET_MAGIC;
    set.snd2 = (uint8_t)(nsnd(0) > 14 ? 14 : 0);   /* Baixo Dedilhado */
    set.split = 60;
    set.lva = 80;
    set.lvb = 100;
    set.octa = -1;
    set.curve = 1;
    set.light = 2;
    set.fx = (sf_fx){28, 2, 60, 25, 50, 50, 50, 50, 20, 0, 0, 55};
    for (i = 0; i < 16; i++) set.fav[i] = (uint8_t)(i < nsnd(0) ? i : 0);
}
static int settings_ok(void)
{
    const uint8_t *f = (const uint8_t *)&set.fx;
    uint32_t i;
    for (i = 0; i < sizeof set.fx; i++) if (f[i] > 100) return 0;
    return set.magic == SET_MAGIC && set.mode < NMODE && set.split >= 24 && set.split <= 108 && set.lva <= 100 && set.lvb <= 100 && set.octa >= -2 && set.octa <= 2 &&
           set.octb >= -2 && set.octb <= 2 && set.octave >= -3 && set.octave <= 3 && set.tune >= -50 && set.tune <= 50 && set.curve < 4 && set.light < 4 && set.jack < 3 &&
           set.fbank < 2 && set.fx.type < 4;
}
static void touched(void) { set_dirty = 1; changed_at = plat_ms(); }

/* ------------------------------------------------------------ do laco principal para a interrupcao */
static void parts_apply(void)                /* os dois timbres, com seus ajustes */
{
    uint32_t f = plat_lock();
    sf_part(0, &bank[set.snd >> 6 & 1], set.snd & 63, edit_of(set.snd), set.mode == MODE_ONE ? 100 : set.lvb);
    sf_part(1, &bank[set.snd2 >> 6 & 1], set.snd2 & 63, edit_of(set.snd2), set.lva);
    plat_unlock(f);
}
static void fx_apply_all(void) { sf_fx_set(&set.fx); }

static struct {
    int8_t n[2][128][2];                     /* origem (teclas, MIDI) e nota tocada: o que cada parte recebeu; -1 nada */
    uint64_t held;
    uint8_t key_note[SMK_NKEYBED];
    int sus_jack, sus_midi, sus_now, jack_rest, jack_init, jack_cand, jack_n;
    int bend_w, bend_m, bend_sent, mod_w, mod_m, mod_sent, tune;
    volatile uint32_t last_vel, notes;
    volatile uint32_t lit[4];                /* notas soando, para o teclado da tela */
    volatile int32_t last_note;
    volatile uint8_t panic;
} au;
static uint8_t touch_tab[128];
#define CCQ 32u
static volatile uint16_t ccq[CCQ];           /* CC e troca de timbre pela MIDI: o laco principal atende */
static volatile uint32_t cc_w, cc_r;

static void touch_build(void)
{
    static const float E[3] = {0.6f, 1.0f, 1.6f};
    int v;
    for (v = 0; v < 128; v++) {
        int o = set.curve == 3 ? 100 : (int)(127.0f * sf_pow2(E[set.curve] * sf_log2((v < 1 ? 1 : v) / 127.0f)) + 0.5f);
        touch_tab[v] = (uint8_t)clamp(o, 1, 127);
    }
}
static void midi_out(uint32_t st, uint32_t d1, uint32_t d2) { plat_midi_send(st >> 4 | st << 8 | d1 << 16 | d2 << 24, TO_USB); }

static void play_off(int src, int note)
{
    int p;
    for (p = 0; p < 2; p++)
        if (au.n[src][note][p] >= 0) { sf_note_off(p, au.n[src][note][p]); au.n[src][note][p] = -1; }
    au.lit[note >> 5] &= ~(1u << (note & 31));
}
static void play_on(int src, int note, int vel)
{
    int a = set.mode == MODE_LAYER || (set.mode == MODE_SPLIT && note < set.split), b = set.mode != MODE_SPLIT || note >= set.split, n;
    play_off(src, note);
    if (b) { n = note + (set.mode != MODE_ONE ? 12 * set.octb : 0); if (n >= 0 && n < 128) { sf_note_on(0, n, vel); au.n[src][note][0] = (int8_t)n; } }
    if (a) { n = note + 12 * set.octa; if (n >= 0 && n < 128) { sf_note_on(1, n, vel); au.n[src][note][1] = (int8_t)n; } }
    au.lit[note >> 5] |= 1u << (note & 31);
    au.last_vel = (uint32_t)vel;
    au.last_note = note;
    au.notes++;
}
static void notes_clear(void) { memset(au.n, -1, sizeof au.n); au.lit[0] = au.lit[1] = au.lit[2] = au.lit[3] = 0; }

/* o jack do pedal (do erik37): aprende o repouso quando a leitura fica firme perto de um dos extremos */
static void jack_poll(void)
{
    int raw = plat_pedal_raw(), d;
    if (raw < 0) { au.sus_jack = 0; return; }
    if (set.jack == 1) d = 1023 - raw;
    else if (set.jack == 2) d = raw;
    else if (!au.jack_init) {
        d = raw - au.jack_cand;
        if (d < -24 || d > 24) { au.jack_cand = raw; au.jack_n = 0; }
        else if (++au.jack_n >= 128 && (au.jack_cand < 200 || au.jack_cand > 823)) { au.jack_rest = au.jack_cand; au.jack_init = 1; }
        au.sus_jack = 0;
        return;
    } else { d = raw - au.jack_rest; d = d < 0 ? -d : d; }
    au.sus_jack = au.sus_jack ? d > 180 : d > 260;   /* com folga: o contato nao treme */
}
static void controls_update(void)
{
    int s = au.sus_jack || au.sus_midi, b = clamp(au.bend_w + au.bend_m, -8192, 8192), m = au.mod_w > au.mod_m ? au.mod_w : au.mod_m;
    static int lb = 99999, lt = 999, lm = -1;
    if (s != au.sus_now) { au.sus_now = s; sf_sustain(s); if (!au.sus_midi) midi_out(0xB0u, 64u, s ? 127u : 0u); }
    if (b != lb || set.tune != lt) { lb = b; lt = set.tune; sf_bend(sf_pow2(b * (2.0f / 12.0f / 8192.0f) + set.tune * (1.0f / 1200.0f))); }
    if (m != lm) { lm = m; sf_mod(m); }
}
static void keybed_poll(void)
{
    uint64_t hits = plat_keybed_hits(), now = plat_keybed(), off = au.held & ~now;
    uint32_t k;
    int32_t pw, mw;
    for (k = 0; (hits | off) && k < SMK_NKEYBED; k++) {
        uint64_t b = (uint64_t)1u << k;
        if ((off & b) || ((hits & b) && (au.held & b))) {
            play_off(0, au.key_note[k]);
            midi_out(0x80u, au.key_note[k], 0u);
        }
        if (hits & b) {
            int note = clamp(48 + (int)k + 12 * set.octave, 0, 127), v = touch_tab[clamp(plat_keybed_vel((int)k), 1, 127)];
            au.key_note[k] = (uint8_t)note;
            play_on(0, note, v);
            midi_out(0x90u, (uint32_t)note, (uint32_t)v);
            if (!(now & b)) { play_off(0, note); midi_out(0x80u, (uint32_t)note, 0u); }
        }
    }
    au.held = now;
    jack_poll();
    if (plat_wheels(&pw, &mw)) {
        int b = pw < -3 ? (int)(pw + 3) * 8192 / 124 : pw > 3 ? (int)(pw - 3) * 8192 / 124 : 0, m = mw <= 4 ? 0 : clamp((mw - 4) * 127 / 119, 0, 127);
        au.bend_w = b;
        au.mod_w = m;
        if ((b - au.bend_sent > 130 || au.bend_sent - b > 130) || (b == 0 && au.bend_sent)) { uint32_t v = (uint32_t)clamp(b + 8192, 0, 16383); au.bend_sent = b; midi_out(0xE0u, v & 127u, v >> 7); }
        if (m != au.mod_sent && (m - au.mod_sent > 1 || au.mod_sent - m > 1 || !m || m == 127)) { au.mod_sent = m; midi_out(0xB0u, 1u, (uint32_t)m); }
    }
}
static void cc_put(uint32_t cc, uint32_t v) { if (cc_w - cc_r < CCQ) { ccq[cc_w % CCQ] = (uint16_t)(cc << 8 | v); cc_w = cc_w + 1u; } }
static void midi_poll(void)
{
    uint32_t pkt;
    int port, guard = 64;
    while (guard-- && plat_midi_in(&pkt, &port)) {
        uint32_t st = pkt >> 8 & 0xF0u, d1 = pkt >> 16 & 127u, d2 = pkt >> 24 & 127u;
        if ((st == 0x90u || st == 0x80u) && au.n[0][d1][0] + au.n[0][d1][1] > -2) continue;   /* eco do computador de uma tecla nossa */
        if (st == 0x90u && d2) play_on(1, (int)d1, touch_tab[d2]);
        else if (st == 0x80u || st == 0x90u) play_off(1, (int)d1);
        else if (st == 0xE0u) au.bend_m = (int)(d1 | d2 << 7) - 8192;
        else if (st == 0xC0u) cc_put(128u, d1);
        else if (st == 0xB0u) {
            if (d1 == 64u) au.sus_midi = d2 >= 64u;
            else if (d1 == 1u) au.mod_m = (int)d2;
            else if (d1 == 120u || d1 == 123u) { sf_all_off(); notes_clear(); }
            else if (d1 == 121u) { au.sus_midi = au.mod_m = au.bend_m = 0; }
            else if ((d1 >= 70u && d1 <= 75u) || d1 == 91u || d1 == 93u || d1 == 94u) cc_put(d1, d2);
        }
    }
}
#define SUBBLK 64u
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t s;
    for (s = 0; s < n; s += SUBBLK) {        /* as teclas a cada 64 quadros: ~1,5 ms */
        if (au.panic) { au.panic = 0; sf_panic(); notes_clear(); }
        keybed_poll();
        midi_poll();
        controls_update();
        sf_render(lr + 2u * s, (int)SUBBLK, (int32_t)master_q12);
    }
}
void app_panic(void) { sf_panic(); notes_clear(); }
void app_overload(void) { sf_shed(); }

#include "bank.c"
#include "ui.c"

void app_init(void)
{
    int n;
    sf_open(&bank[0], SF_FACTORY, sizeof SF_FACTORY);
    user_open();
    memset(&set, 0, sizeof set);
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || !settings_ok()) settings_defaults();
    if (!snd_ok(set.snd)) set.snd = 0;
    if (!snd_ok(set.snd2)) set.snd2 = 0;
    n = plat_store_load(OBJ_EDITS, &ed, sizeof ed);
    if (n != (int)sizeof ed || ed.magic != SET_MAGIC) { memset(&ed, 0, sizeof ed); ed.magic = SET_MAGIC; }
    edits_check();
    memset(&au, 0, sizeof au);
    au.last_note = 60;
    notes_clear();
    touch_build();
    sf_init();
    parts_apply();
    fx_apply_all();
}
