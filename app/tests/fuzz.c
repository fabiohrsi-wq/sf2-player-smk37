/* SPDX-License-Identifier: MPL-2.0 */
/* Bancos corrompidos: com o CRC refeito (o pior caso), o motor nunca pode ler fora do banco. cc -fsanitize=address,undefined */
#include "../dsp/sf.c"
#include <stdio.h>
#include <stdlib.h>
int main(int ac, char **av)
{
    FILE *f = fopen(av[1], "rb");
    static int32_t o[2048];
    uint8_t *a, *b;
    long n;
    int i, k, okn = 0, t = ac > 2 ? atoi(av[2]) : 3000;
    sf_fx fx = {60, 2, 60, 20, 60, 40, 60, 50, 50, 50, 50, 50};
    fseek(f, 0, SEEK_END); n = ftell(f); rewind(f);
    a = malloc(n); if (fread(a, 1, n, f) != (size_t)n) return 1;
    srand(1);
    for (i = 0; i < t; i++) {
        sf_bank bk;
        uint32_t size = n, top = ((sf_hdr *)a)->o_data, c;
        b = malloc(n); memcpy(b, a, n);
        for (k = 0; k < 1 + rand() % 6; k++) b[rand() % 8 ? 12 + rand() % (top - 12) : rand() % 12] = rand();
        if (rand() % 10 == 0) size = 48 + (rand() % (n - 48) & ~3);
        c = sf_crc(b + 12, size - 12, 0); ((sf_hdr *)b)->crc = c; if (rand() % 4) { ((sf_hdr *)b)->size = size; ((sf_hdr *)b)->magic = SF_MAGIC; }
        b = realloc(b, size);
        sf_init(); sf_fx_set(&fx);
        if (sf_open(&bk, b, size) == 0) {
            uint8_t pk[58]; int p;
            okn++;
            for (p = 0; p < bk.h->npre; p++) {
                float q[8]; const sf_zone *z = sf_zone_of(&bk, p, rand() % 128);
                sf_peaks(&bk, z->smp, pk, 58); sf_base(z, q, q + 1, q + 2, q + 3, q + 4, q + 5, q + 6, q + 7);
                sf_part(0, &bk, p, 0, 100);
                for (k = 0; k < 6; k++) sf_note_on(0, rand() % 128, 1 + rand() % 127);
                sf_render(o, 1024, 4096); sf_all_off(); sf_render(o, 1024, 4096);
            }
        }
        sf_drop_bank(&bk); sf_render(o, 64, 4096);
        free(b);
    }
    printf("fuzz: %d bancos estragados, %d ainda aceitos e tocados, nenhum acesso fora\n", t, okn);
    return 0;
}
