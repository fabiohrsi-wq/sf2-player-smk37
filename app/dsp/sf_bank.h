/* SPDX-License-Identifier: MPL-2.0 */
/* O banco de timbres "SFB1", escrito por ferramentas/sf2conv.js (little endian, alinhado em 4 bytes):
 *   sf_hdr | sf_preset[] | sf_zone[] | sf_smp[] | amostras (ADPCM, erk_codec.h) */
#ifndef SF_BANK_H
#define SF_BANK_H
#include <stdint.h>
#define SF_MAGIC 0x31424653u             /* "SFB1" */
#define SF_MAXPRE 64                     /* timbres por banco */
#define SF_MAXZONE 1024
#define SF_MAXSMP 512

typedef struct {
    uint32_t magic, size, crc;           /* crc32 dos bytes 12..size */
    uint16_t npre, nzone, nsmp, ver;
    uint32_t o_pre, o_zone, o_smp, o_data;
    char name[12];
} sf_hdr;
typedef struct {
    char l1[14], l2[14];                 /* o nome em duas linhas (Latin-1) */
    uint8_t fam, drums;
    uint16_t z0, nz, kb;
} sf_preset;
typedef struct {
    uint8_t klo, khi, vlo, vhi;
    uint16_t smp;
    int16_t tune;                        /* a nota em que o sample toca na sua altura, em cents */
    uint16_t gain;                       /* Q12 */
    int8_t pan;
    uint8_t scale;                       /* cents por semitom */
    uint16_t hold, att, dec, sus, rel;   /* ms (dec e rel: para cair 100 dB); sus em cB abaixo do pico */
    int16_t cut;                         /* cents absolutos (13500: sem filtro) */
    uint16_t q;                          /* cB */
    int16_t menv;                        /* envelope do filtro, cents no topo */
    uint16_t matt, mdec;
    uint8_t msus, excl, vib, vrate, flags;   /* msus %; vib cents; vrate 0,1 Hz */
    uint8_t pad;
    uint16_t v2f;                        /* quanto a velocity fraca fecha o filtro, cents */
} sf_zone;
#define SFZ_ONESHOT 1u
typedef struct {
    uint32_t off, len, ls, ll;           /* ll 0: sem laco; ls multiplo de 32 */
    int16_t h1, h2;                      /* historico do decodificador no inicio do laco */
    uint32_t rate;                       /* Hz * 16 */
} sf_smp;
typedef struct {
    const sf_hdr *h;
    const sf_preset *pre;
    const sf_zone *zone;
    const sf_smp *smp;
    const uint8_t *data;
} sf_bank;
typedef char sf_chk_h[sizeof(sf_hdr) == 48 ? 1 : -1];
typedef char sf_chk_p[sizeof(sf_preset) == 36 ? 1 : -1];
typedef char sf_chk_z[sizeof(sf_zone) == 40 ? 1 : -1];
typedef char sf_chk_s[sizeof(sf_smp) == 24 ? 1 : -1];
#endif
