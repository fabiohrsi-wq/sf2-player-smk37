/* SPDX-License-Identifier: MPL-2.0 */
/* O banco do usuario: 160 KB da flash (plat_data), recebido pela USB em SysEx e conferido antes de valer.
 *   F0 7D 53 46 cmd ... F7, numeros em 5 x 7 bits, menos significativo primeiro. Cada quadro recebe uma resposta
 *   F0 7D 53 46 cmd|40 status [valor] F7; o computador so manda o proximo depois dela.
 *   01            quem e: status 0, valor = capacidade em bytes
 *   02 tam        comeca: o banco atual sai do ar
 *   03 pos dados  ate 448 bytes em 8 x 7 bits; pos em ordem, sem pular nada
 *   04            termina: confere tudo e so entao grava o cabecalho que torna o banco valido
 *   05            apaga o banco do usuario
 * Status: 0 certo, 1 quadro errado, 2 fora da area, 3 erro de gravacao, 4 nao confere, 5 sem comeco. */
#define UCAP (PLAT_DATA_HI - PLAT_DATA_LO)
static struct {
    int on;
    uint32_t size, next, erased, at;
    uint32_t head[4];
    int redraw;
} up;

static void user_open(void) { if (sf_open(&bank[1], plat_data(PLAT_DATA_LO), UCAP)) bank[1].h = 0; }
static void edits_check(void)
{
    uint32_t c = bank[1].h ? bank[1].h->crc : 0;
    if (c && c != ed.user_crc) { memset(ed.e[1], 0, sizeof ed.e[1]); ed.user_crc = c; ed_dirty = 1; changed_at = plat_ms(); }
    /* valores fora do curso (memoria estragada) voltam a zero */
    {
        int8_t *p = (int8_t *)ed.e;
        uint32_t i;
        for (i = 0; i < sizeof ed.e; i++) if (p[i] > 100 || p[i] < -100) p[i] = 0;
    }
}
static void user_drop(void)                  /* ninguem le o banco enquanto ele muda */
{
    uint32_t f = plat_lock();
    sf_drop_bank(&bank[1]);
    bank[1].h = 0;
    if (set.snd & USER) set.snd = 0;
    if (set.snd2 & USER) set.snd2 = 0;
    plat_unlock(f);
    parts_apply();
}
static void user_back(void)
{
    sf_bank b;
    uint32_t f;
    if (sf_open(&b, plat_data(PLAT_DATA_LO), UCAP)) b.h = 0;   /* (o CRC fora da trava: leva alguns ms) */
    f = plat_lock();
    bank[1] = b;
    plat_unlock(f);
    edits_check();
    parts_apply();
    up.redraw = 1;
}
/* pagina a pagina (256 bytes), como a flash grava */
static int user_write(uint32_t off, const uint8_t *p, uint32_t n)
{
    while (n) {
        uint32_t k = 256u - (off & 255u);
        if (k > n) k = n;
        if (plat_data_write(PLAT_DATA_LO + off, p, k)) return -1;
        off += k;
        p += k;
        n -= k;
    }
    return 0;
}
static uint32_t num(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 7 | (uint32_t)p[2] << 14 | (uint32_t)p[3] << 21 | (uint32_t)(p[4] & 15u) << 28; }
static void answer(uint32_t cmd, uint32_t st, uint32_t v)
{
    uint8_t f[13] = {0xF0, 0x7D, 0x53, 0x46};
    int i;
    f[4] = (uint8_t)(cmd | 0x40u);
    f[5] = (uint8_t)st;
    for (i = 0; i < 5; i++) f[6 + i] = (uint8_t)(v >> (7 * i) & 127u);
    f[11] = 0xF7;
    plat_sysex_send(f, 12);
#ifdef PLAT_HOST
    { extern int sf_host_answer; sf_host_answer = (int)st; }
#endif
}
int app_sysex(const uint8_t *p, uint32_t n)
{
    static uint8_t raw[452] __attribute__((aligned(4)));
    uint32_t cmd, off, i, k, m;
    if (n < 4u || p[0] != 0x7D || p[1] != 0x53 || p[2] != 0x46) return 0;
    cmd = p[3];
    if (cmd == 1u) answer(1, 0, UCAP);
    else if (cmd == 2u) {
        uint32_t size = n >= 9u ? num(p + 4) : 0;
        if (size < 64u || size > UCAP || (size & 3u)) { answer(2, 2, UCAP); return 1; }
        user_drop();
        /* o cabecalho velho morre primeiro: se a energia cair no meio, nao ha banco, em vez de um banco partido */
        if (plat_data_erase(PLAT_DATA_LO)) { up.on = 0; answer(2, 3, 0); return 1; }
        up.on = 1;
        up.size = size;
        up.next = 0;
        up.erased = 0x1000u;
        up.at = plat_ms();
        up.redraw = 1;
        answer(2, 0, 0);
    } else if (cmd == 3u) {
        if (!up.on) { answer(3, 5, 0); return 1; }
        if (n < 10u) { answer(3, 1, up.next); return 1; }
        off = num(p + 4);
        for (i = 9, m = 0; i < n; i += 8u)                   /* 1 byte de bits altos, ate 7 de dados */
            for (k = 1; k < 8u && i + k < n; k++) {
                if (m >= 448u) { answer(3, 1, up.next); return 1; }
                raw[m++] = (uint8_t)(p[i + k] | (p[i] >> (k - 1u) & 1u) << 7);
            }
        if (off < up.next && off + m <= up.next) { answer(3, 0, up.next); return 1; }   /* repetido: a resposta se perdeu */
        if (off != up.next || !m || m > up.size - off) { answer(3, 2, up.next); return 1; }
        if (off == 0) {
            if (m < 64u) { answer(3, 1, 0); return 1; }
            memcpy(up.head, raw, 16);
            memset(raw, 0xFF, 16);
        }
        while (up.erased < off + m) {
            if (plat_data_erase(PLAT_DATA_LO + up.erased)) { up.on = 0; answer(3, 3, 0); return 1; }
            up.erased += 0x1000u;
        }
        if (user_write(off, raw, m)) { up.on = 0; answer(3, 3, 0); return 1; }
        up.next = off + m;
        up.at = plat_ms();
        up.redraw = 1;
        answer(3, 0, up.next);
    } else if (cmd == 4u) {
        uint32_t c;
        if (!up.on || up.next != up.size) { answer(4, 5, up.next); return 1; }
        up.on = 0;
        c = sf_crc((const uint8_t *)&up.head[3], 4, 0);
        c = sf_crc(plat_data(PLAT_DATA_LO + 16u), up.size - 16u, c);
        if (up.head[0] != SF_MAGIC || up.head[1] != up.size || c != up.head[2]) { up.redraw = 1; answer(4, 4, 0); return 1; }
        memcpy(raw, up.head, 16);
        if (user_write(0, raw, 16)) { answer(4, 3, 0); return 1; }
        user_back();
        answer(4, bank[1].h ? 0 : 4, (uint32_t)nsnd(1));
        if (bank[1].h) { set.snd = USER; parts_apply(); touched(); app_say("BANCO RECEBIDO", ""); }
    } else if (cmd == 5u) {
        user_drop();
        up.on = 0;
        k = (uint32_t)plat_data_erase(PLAT_DATA_LO);
        up.redraw = 1;
        answer(5, k ? 3 : 0, 0);
    } else answer(cmd & 63u, 1, 0);
    return 1;
}
