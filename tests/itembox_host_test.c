/* itembox_host_test.c - spawn/contagem de caixas de item com
 * dados reais de pista (OBJI 101/201 -> rd.itembox).
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *     tests/itembox_host_test.c src/race.c src/items.c \
 *     src/fase6.c -lm -o /tmp/itembox_host_test
 * /tmp/itembox_host_test assets/tracks/t00.mk2r 15 */
#include <stdio.h>
#include <stdlib.h>
#include "race.h"
int main(int argc, char **argv)
{
    if (argc < 3) { printf("uso: %s pista.mk2r esperado\n", argv[0]); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("sem arquivo\n"); return 2; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    void *buf = malloc((size_t)n);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    RaceData rd;
    if (race_data_load(&rd, buf, (u32)n) != 0) {
        printf("race_data_load falhou\n"); return 1;
    }
    int esperado = atoi(argv[2]);
    printf("%s: itembox=%d esperado=%d obji=%d\n", argv[1],
           rd.itembox_count, esperado, rd.obji_count);
    int ok = rd.itembox_count == esperado && rd.itembox_count > 0;
    for (int i = 0; i < rd.itembox_count; i++)
        if (rd.itembox[i].radius <= 0) ok = 0;
    race_data_free(&rd); free(buf);
    printf(ok ? "itembox_host_test OK\n" : "itembox_host_test FALHA\n");
    return ok ? 0 : 1;
}
