/* diag_overlay.h - overlay de diagnostico na tela (pedido do
 * ADRIANO 2026-12-22 15:50): RAM, VRAM, processamento e FPS
 * no cantinho. Frente 11: desligado por padrao, L3+R3 alterna
 * (frente 26: era L2+R2, que colidia com encher balao no L2
 * e drift no R2 -- alternava o diag no meio da batalha)
 * (ver DiagToggle abaixo); o desenho fica no main.c.
 *
 * Modulo puro (sem gsKit/PS2SDK): recebe as metricas ja
 * medidas pelo main.c e formata 2 linhas curtas. Quem mede:
 *  - FPS/CPU: perf.c (janela de frames renderizados, EMA de
 *    update/render medidos com o timer do EE);
 *  - RAM: asset_stream (bytes residentes rastreados: bundles,
 *    buffers, cache, audio, fonte) sobre os 32 MB do EE.
 *    Nao inclui ELF/BSS/stack/DMA (reserva de 10 MB do
 *    asset_stream) -- e' o residente rastreado, nao o heap
 *    inteiro; ver LEIA-ME-DIAGNOSTICO.md;
 *  - VRAM: g_gs->CurrentPointer do gsKit (ponteiro de alocacao
 *    da VRAM: framebuffers + z + texturas alocadas) sobre
 *    os 4 MB do GS.
 * CPU% = (update+render) / orcamento do frame renderizado
 * (33,367 ms = 2 VSyncs NTSC); a letra final diz o gargalo:
 * U = logica, R = desenho, V = sobra esperando VSync. */
#ifndef MKDS_DIAG_OVERLAY_H
#define MKDS_DIAG_OVERLAY_H

#define DIAG_RAM_TOTAL_BYTES  (32u * 1024u * 1024u)
#define DIAG_VRAM_TOTAL_BYTES (4u * 1024u * 1024u)
#define DIAG_FRAME_BUDGET_US  33367u

typedef struct {
    int fps_x10;          /* FPS of drawing x10 (300 = 30,0) */
    unsigned ram_bytes;   /* resident rastreado (asset_stream) */
    unsigned vram_bytes;  /* CurrentPointer do gsKit */
    unsigned update_us;   /* CPU logic (2 ticks) by frame */
    unsigned render_us;   /* CPU drawing by frame */
    unsigned frame_us;    /* frame time medio of the window */
} DiagMetrics;

/* % whole (0..999) of parte/total; total 0 -> 0. */
int diag_pct(unsigned part, unsigned total);
/* CPU% do budget of 33,367 ms (update+render). */
int diag_cpu_pct(const DiagMetrics *m);
/* 'U' logic, 'R' drawing, 'V' wait of VSync (sobra). */
char diag_bottleneck(const DiagMetrics *m);

/* Frente 11 (2026-12-22): diagnostico DESLIGADO por padrao
 * (pedido do usuario: "remove those text screens"). Apertar
 * L3+R3 juntos (clicar os dois analogicos) alterna
 * ligado/desligado (borda da combinacao; segurar nao repete).
 * Frente 26: era L2+R2, mas L2 enche balao e R2 e' drift --
 * a combinacao disparava jogando. L3/R3 nao tem outra funcao
 * (R3 sozinho olha p/ tras; junto com L3 e' o diag).
 * Valores = PAD_L3/PAD_R3 do libpad, sem depender de
 * <libpad.h>. Quem desenha (main.c) so mostra
 * overlay/linhas/marcadores com diag_toggle_on() != 0. */
#define DIAG_BTN_L3 0x0002
#define DIAG_BTN_R3 0x0004
typedef struct {
    int on;         /* 0 = produto final clean (default) */
    int combo_was;  /* L3+R3 estavam juntos no tick previous */
} DiagToggle;
void diag_toggle_init(DiagToggle *d); /* off */
/* buttons = buttons SEGURADOS (mask DIAG_BTN_*). Returns o
 * state after o tick. */
int diag_toggle_update(DiagToggle *d, unsigned buttons);
int diag_toggle_on(const DiagToggle *d);

/* Linha 1: "FPS 29.9  RAM 7.2/32MB 23%"
 * Linha 2: "VRAM 1.8/4MB 45%  CPU 62%R U4.2 R16.5ms"
 * Retorna bytes escritos (snprintf) ou -1 em erro. */
int diag_overlay_lines(const DiagMetrics *m,
                       char *line1, int cap1,
                       char *line2, int cap2);

#endif
