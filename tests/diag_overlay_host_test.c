/* diag_overlay_host_test.c - formatacao/contabilidade do
 * overlay de diagnostico (modulo puro).
 * gcc -Wall -Wextra -Iinclude tests/diag_overlay_host_test.c \
 *     src/diag_overlay.c -o /tmp/diag_overlay_host_test && \
 *     /tmp/diag_overlay_host_test */
#include <stdio.h>
#include <string.h>
#include "diag_overlay.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHA %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void)
{
    /* Menu tipico (auditoria blocos-memoria: ~7,4 MiB) */
    DiagMetrics m = { 299, 7u * 1024u * 1024u + 400u * 1024u,
                      1800u * 1024u, 4200, 16500, 33367 };
    char l1[64], l2[64];
    CHECK(diag_overlay_lines(&m, l1, sizeof(l1), l2, sizeof(l2)) > 0);
    printf("%s\n%s\n", l1, l2);
    CHECK(strstr(l1, "FPS 29.9") && strstr(l1, "RAM 7.3/32MB"));
    CHECK(strstr(l2, "VRAM 1.7/4MB") && strstr(l2, "CPU 62%"));
    CHECK(diag_bottleneck(&m) == 'R'); /* desenho domina */
    /* Corrida pesada: logica domina, CPU perto do teto */
    m.update_us = 20000; m.render_us = 10000;
    CHECK(diag_bottleneck(&m) == 'U');
    CHECK(diag_cpu_pct(&m) == 89);
    /* Leve: sobra esperando VSync */
    m.update_us = 1000; m.render_us = 2000;
    CHECK(diag_bottleneck(&m) == 'V');
    CHECK(diag_cpu_pct(&m) == 8);
    /* Tetos e zeros nao quebram nem passam de 999% */
    CHECK(diag_pct(64u * 1024u * 1024u, DIAG_RAM_TOTAL_BYTES) == 200);
    CHECK(diag_pct(1, 0) == 0);
    DiagMetrics z = { 0, 0, 0, 0, 0, 0 };
    CHECK(diag_overlay_lines(&z, l1, sizeof(l1), l2, sizeof(l2)) > 0);
    CHECK(strstr(l1, "FPS 0.0") && strstr(l1, "RAM 0.0/32MB 0%"));
    CHECK(diag_overlay_lines(NULL, l1, 8, l2, 8) == -1);
    printf(fails ? "diag_overlay_host_test: %d falhas\n"
                 : "diag_overlay_host_test OK\n", fails);
    return fails ? 1 : 0;
}
