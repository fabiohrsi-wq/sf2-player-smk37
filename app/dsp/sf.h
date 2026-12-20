/* SPDX-License-Identifier: MPL-2.0 */
/* O motor do SF2 Player: vozes, envelopes, filtro, vibrato e a cadeia de efeitos. Tudo que termina em "irq" roda na
 * interrupcao de audio; os ajustes sao escritos pelo laco principal como valores simples e lidos uma vez por bloco. */
#ifndef SF_H
#define SF_H
#include "sf_bank.h"
#define SF_POLY 24                       /* notas que soam */
#define SF_NV 28                         /* e as que estao sumindo */
#define SF_BLK 32                        /* quadros por passo de envelope */
#define SF_FS 44100.0f
#define SF_PARTS 2

/* os ajustes do timbre: somados ao valor do SF2, em centesimos do curso do knob (-100..100) */
typedef struct {
    int8_t a, d, s, r, cut, res, env, lfo;
} sf_edit;

typedef struct {                         /* efeitos, cada um 0..100 */
    uint8_t rev, type, size, pre, bri, lo, mi, hi, cmp, cho, del, dtime;
} sf_fx;

int sf_open(sf_bank *b, const void *img, uint32_t max);   /* 0 = um banco inteiro e valido */
uint32_t sf_crc(const uint8_t *p, uint32_t n, uint32_t c);
void sf_init(void);
void sf_part(int part, const sf_bank *b, int preset, const sf_edit *e, int level_pct);   /* com a interrupcao travada */
void sf_fx_set(const sf_fx *f);
void sf_note_on(int part, int note, int vel);
void sf_note_off(int part, int note);
void sf_sustain(int on);
void sf_bend(float ratio);
void sf_mod(int v);                      /* roda de modulacao, 0..127 */
void sf_all_off(void);
void sf_panic(void);
void sf_shed(void);                      /* sobrecarga: some com as vozes menos ouvidas */
void sf_drop_bank(const sf_bank *b);     /* cala na hora tudo que le este banco (vai ser apagado) */
void sf_render(int32_t *lr, int frames, int32_t master_q12);
int sf_active(void);
int sf_heads(int16_t *out, int max, const sf_bank *b, int preset);   /* posicoes tocando, em milesimos do sample; -1 outro */
int sf_level(void);                      /* pico de saida desde a ultima chamada, 0..32767 */
int sf_gr(void);                         /* reducao do compressor, dB * 10 */
/* conversoes do curso de um knob (0..1) e a volta, iguais nas telas e no motor */
float sf_x2ms(float x);
float sf_ms2x(float ms);
float sf_pow2(float x);
float sf_log2(float x);
void sf_peaks(const sf_bank *b, int smp, uint8_t *out, int n);
const sf_zone *sf_zone_of(const sf_bank *b, int preset, int note);
void sf_base(const sf_zone *z, float *a, float *d, float *s, float *r, float *cut, float *res, float *env, float *lfo);
#endif
