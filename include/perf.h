/* perf.h - frame pacing 30 FPS + diagnostico de performance.
 *
 * Modelo (fps30, 2026-12-22): a logica do port e' fixa em 60 Hz
 * (race_step = 1/60 s, fisica fx32 por frame, countdown 180 =
 * 3 s, timers de item/drift em frames de 1/60 -- ver race.h).
 * Trocar p/ 30 updates/s com passo dobrado mudaria a fisica e
 * os timers. Entao: 2 ticks de logica de 1/60 por frame
 * renderizado, render a cada 2 VSyncs do GS (NTSC 59,94 Hz ->
 * ~29,97 FPS, frame time ~33,37 ms). O tick sem render espera
 * o VSync sem flip (main.c: wait_vsync_gs), entao input, audio,
 * streaming fatiado (32 KB/tick) e debounce seguem a 60 Hz em
 * tempo real; so o desenho roda a 30.
 *
 * Este modulo e' puro (sem gsKit/timer de hardware): recebe os
 * tempos medidos pelo main.c (GetTimerSystemTime, bus clock
 * 147,456 MHz) em microssegundos e mantem a janela recente de
 * frames renderizados p/ FPS atual/medio/minimo e frame time
 * medio/pico. Testavel no host (tests/perf_host_test.c). */
#ifndef MKDS_PERF_H
#define MKDS_PERF_H

/* Window of frames renderizados p/ media/minimo (~2 s a 30 FPS). */
#define PERF_WINDOW 60
/* Amostra acima disso e' transicao (loading bloqueante, troca
 * de tela): nao entra na janela, conta como "gap". */
#define PERF_GAP_US 250000u
/* Budget do frame renderizado: 2 VSyncs NTSC. */
#define PERF_FRAME_BUDGET_US 33367u

typedef struct {
    unsigned frame_us[PERF_WINDOW]; /* ring: time between presents */
    int head;        /* next position do ring */
    int count;       /* samples validas in the window (<= PERF_WINDOW) */
    unsigned last_frame_us;
    unsigned update_us_avg; /* EMA do CPU of logic (2 ticks) */
    unsigned render_us_avg; /* EMA do CPU of drawing (1 render) */
    unsigned gaps;          /* transicoes descartadas of the window */
    unsigned presents;      /* frames renderizados since o init */
} PerfStats;

void perf_init(PerfStats *p);

/* 1 se este tick de logica (60 Hz) deve renderizar: ticks pares.
 * Com o flip sincronizado no VSync e a espera de VSync no tick
 * impar, o present cai a cada 2 VSyncs (~29,97 FPS). */
int perf_should_render(unsigned tick);

/* Registra um frame renderizado: frame_us = tempo desde o
 * present anterior, update_us/render_us = CPU medido dos 2
 * ticks de logica e do desenho. frame_us == 0 (primeiro frame)
 * ou > PERF_GAP_US (loading) nao entra na janela. */
void perf_present(PerfStats *p, unsigned frame_us,
                  unsigned update_us, unsigned render_us);

/* FPS x10 (ex.: 300 = 30,0). Atual = ultimo frame; medio =
 * janela; minimo = pior frame da janela. 0 sem amostra. */
int perf_fps_now_x10(const PerfStats *p);
int perf_fps_avg_x10(const PerfStats *p);
int perf_fps_min_x10(const PerfStats *p);
/* Frame time medio/pico of the window, in microssegundos. */
unsigned perf_frame_avg_us(const PerfStats *p);
unsigned perf_frame_peak_us(const PerfStats *p);

/* Linha curta de diagnostico, sem float printf (EE):
 * "30.0fps med29.9 min24.9 ft33.3/50.0ms upd4.2 ren18.5"
 * ft = medio/pico; upd/ren = CPU medio em ms (1 casa). */
int perf_diag_line(const PerfStats *p, char *out, int cap);

#endif
