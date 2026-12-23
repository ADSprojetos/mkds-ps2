/* perf_host_test.c - pacing/FPS/frame-time (modulo puro).
 * gcc -Wall -Wextra -Iinclude tests/perf_host_test.c src/perf.c \
 *     -o /tmp/perf_host_test && /tmp/perf_host_test */
#include <stdio.h>
#include <string.h>
#include "perf.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHA %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void)
{
    PerfStats p; perf_init(&p);
    CHECK(perf_should_render(0) == 1);
    CHECK(perf_should_render(1) == 0);
    CHECK(perf_should_render(2) == 1);
    CHECK(perf_fps_avg_x10(&p) == 0);
    /* 60 frames perfeitos de 2 VSyncs NTSC */
    for (int i = 0; i < 60; i++) perf_present(&p, 33367, 4000, 18000);
    CHECK(perf_fps_avg_x10(&p) >= 299 && perf_fps_avg_x10(&p) <= 300);
    CHECK(perf_fps_min_x10(&p) >= 299);
    CHECK(perf_frame_avg_us(&p) == 33367);
    CHECK(perf_frame_peak_us(&p) == 33367);
    /* um frame de 50 ms entra e derruba o minimo p/ 20,0 */
    perf_present(&p, 50000, 4000, 30000);
    CHECK(perf_fps_min_x10(&p) == 200);
    CHECK(perf_frame_peak_us(&p) == 50000);
    /* gap de loading nao envenena a janela */
    unsigned gaps = p.gaps;
    perf_present(&p, 3000000, 4000, 18000);
    CHECK(p.gaps == gaps + 1);
    CHECK(perf_frame_peak_us(&p) == 50000);
    char line[96];
    perf_diag_line(&p, line, sizeof(line));
    printf("%s\n", line);
    CHECK(strstr(line, "fps") && strstr(line, "ft"));
    printf(fails ? "perf_host_test: %d falhas\n" : "perf_host_test OK\n", fails);
    return fails ? 1 : 0;
}
