/* HUD unificado 4:3 CRT + cena placeholder (primitivas gsKit).
 *
 * Referencia visual vigente (correcao do Rhuan, 2026-12-19): a imagem
 * Figure-8 Circuit (image.png) -- Item Box topo esquerdo, "LAP 1/3" topo
 * direito, "TIME 0:37:861" a direita acima do minimapa, posicao grande
 * ("2nd") inferior esquerdo e minimapa VERTICAL inferior direito com
 * tracado, START e icones dos corredores. A imagem anterior (Delfino
 * Square) era so conceito e nao manda mais no layout.
 *
 * Area segura de CRT (overscan): todo o HUD fica dentro de
 * x=[32,608], y=[22,426] em 640x448 (margem ~5%). Nada encosta na borda.
 *
 * Fonte: FontM do gsKit tem celula de 26 px e avanco = 26*Spacing*scale.
 * Com o Spacing padrao (1.0) as letras ficam espalhadas (visto no teste
 * real do Rhuan no PCSX2, 2026-12-19); main.c ajusta Spacing=0.58 e as
 * larguras aqui usam a mesma conta. Z do HUD fica em 65200+ (acima do
 * iz maximo do 3D, 65000, com ZTST=GEQUAL).
 */
#include <gsKit.h>
#include <gsFontM.h>
#include <stdio.h>
#include <string.h>
#include "mkds_ps2.h"
#include "menu.h" /* menu_draw_loading_bg: fundo xadrez original */
#ifndef MKDS_HOST_TEST
#include "mkds_font.h"
#endif
#ifndef MKDS_HOST_TEST
#include "ui_assets.h"
static UiBundle hud_ui; static int hud_ui_tried;
static UiBundle *hud_bundle(void){ if(!hud_ui_tried){hud_ui_tried=1; ui_assets_load_alloc(&hud_ui,"ui/hud.mk2u",1024*1024);} return ui_assets_valid(&hud_ui)?&hud_ui:NULL; }
void hud_ui_preupload(GSGLOBAL *gs){ UiBundle *b=hud_bundle(); if(b){ ui_assets_preupload(gs,b,"item"); ui_assets_preupload(gs,b,"pos"); ui_assets_preupload(gs,b,"lap"); } }
void hud_ui_invalidate(void){ if(hud_ui_tried) ui_assets_invalidate(&hud_ui); }
#else
void hud_ui_preupload(GSGLOBAL *gs){(void)gs;}
void hud_ui_invalidate(void){}
#endif

#define COL(r, g, b, a) GS_SETREG_RGBAQ((r), (g), (b), (a), 0x00)
#define Z_HUD  65200
#define Z_MAP  65300

/* Avanco por caractere da FontM com Spacing=0.58 (ver main.c). */
#define CHAR_W(scale) (26.0f * 0.58f * (scale)) /* avanco real da FontM */
#define CHAR_H(scale) (26.0f * (scale))

static void rect(GSGLOBAL *gs, float x1, float y1, float x2, float y2, int z, u64 c)
{
    gsKit_prim_sprite(gs, x1, y1, x2, y2, z, c);
}
static void frame(GSGLOBAL *gs, float x1, float y1, float x2, float y2, int z, u64 c)
{
    rect(gs, x1, y1, x2, y1 + 3, z, c); rect(gs, x1, y2 - 3, x2, y2, z, c);
    rect(gs, x1, y1, x1 + 3, y2, z, c); rect(gs, x2 - 3, y1, x2, y2, z, c);
}

/* Texto com sombra (legibilidade sobre a pista, sem sprite ainda). */
static void text(GSGLOBAL *gs, GSFONTM *font, float x, float y, float scale,
                 u64 color, const char *s)
{
#ifndef MKDS_HOST_TEST
    if (font_available()) {
        /* LC_Font_m original (celula 15 px; FontM 1.0 ~= 26 px) */
        float fs = scale * 26.0f / 15.0f;
        font_draw(gs, FONT_LC_M, x + 2, y + 2, fs, Z_HUD + 1,
                  COL(0x00, 0x00, 0x00, 0x80), s);
        if (font_draw(gs, FONT_LC_M, x, y, fs, Z_HUD + 2,
                      color, s) > 0 || !s[0])
            return;
        /* Fonte NFTR nao subiu (VRAM): FontM em vez de nada. */
    }
#endif
    gsKit_fontm_print_scaled(gs, font, x + 2, y + 2, Z_HUD + 1, scale,
                             COL(0x00, 0x00, 0x00, 0x80), s);
    gsKit_fontm_print_scaled(gs, font, x, y, Z_HUD + 2, scale, color, s);
}
/* Texto alinhado a direita terminando em x_right (dentro da area segura). */
static void text_right(GSGLOBAL *gs, GSFONTM *font, float x_right, float y,
                       float scale, u64 color, const char *s)
{
    /* largura visual: (n-1) avancos + celula cheia do ultimo glifo */
    float n = (float)strlen(s);
    float w = n > 0 ? CHAR_W(scale) * (n - 1.0f) + 26.0f * scale : 0.0f;
#ifndef MKDS_HOST_TEST
    if (font_available())
        w = font_text_width(FONT_LC_M, s) * scale * 26.0f / 15.0f;
#endif
    text(gs, font, x_right - w, y, scale, color, s);
}

void scene_draw_placeholder(GSGLOBAL *gs, const MkdsRaceState *st)
{
    (void)st;
    /* So aparece sem assets externos: ceu e o clear, chao + pista simples.
     * Com assets da fase 1, quem desenha e o renderer 3D (mesh.c). */
    rect(gs, 0, 250, MKDS_SCREEN_W, MKDS_SCREEN_H, 10, COL(0x3E, 0x9E, 0x3E, 0x80));
    gsKit_prim_triangle_3d(gs, 250, 250, 10, 390, 250, 10,
                           560, MKDS_SCREEN_H, 10, COL(0x5A, 0x5A, 0x62, 0x80));
    gsKit_prim_triangle_3d(gs, 250, 250, 10, 560, MKDS_SCREEN_H, 10,
                           80, MKDS_SCREEN_H, 10, COL(0x50, 0x50, 0x58, 0x80));
    for (int i = 0; i < 5; i++) {
        float y = 265.0f + i * 38.0f, w = 3.0f + i * 3.0f;
        rect(gs, 320 - w, y, 320 + w, y + 14 + i * 4, 11,
             COL(0xFF, 0xFF, 0xFF, 0x80));
    }
}

/* Minimapa vertical (referencia Figure-8): tracado REAL da pista
 * (pontos EPOI/NKM normalizados) + 8 corredores se movendo. */
static void draw_minimap(GSGLOBAL *gs, GSFONTM *font, const MkdsRaceState *st,
                         float *map_top_out)
{
    (void)font;
    if (st->minimap_mode == 2) {
        /* TIME continua no lugar de sempre (acima da area do mapa),
         * nao desce p/ cima da linha de diagnostico. */
        *map_top_out = MKDS_SAFE_BOT - 114.0f;
        return;
    }
    /* Single screen (referencia MKDSrust/Figure-8): so contorno +
     * cabecinhas, SEM fundo nem borda, aspecto do tracado
     * preservado, caixa max ~132x108 ancorada no canto inferior
     * direito, opacidade ~85% (alpha 0x6C de 0x80). */
    float scale = (st->minimap_mode == 1) ? 1.3f : 1.0f;
    float maxw = 132.0f * scale, maxh = 108.0f * scale;
    float aspect = st->map_aspect > 0.05f ? st->map_aspect : 0.55f;
    float w = maxw, h = w / aspect;
    if (h > maxh) { h = maxh; w = h * aspect; }
    if (w < 36.0f) w = 36.0f;
    if (h < 36.0f) h = 36.0f;
    /* margem p/ marcadores +-5px nao vazarem da area segura */
    float x2 = MKDS_SAFE_RIGHT - 6.0f, y2 = MKDS_SAFE_BOT - 6.0f;
    float x1 = x2 - w, y1 = y2 - h;
    *map_top_out = y1;
    if (st->map_pts && st->map_pt_count > 2) {
        /* Tracado grosso: linhas de 1 px somem no interlaced/CRT e
         * somiam de vez com a equacao de alpha invertida. Desenha a
         * linha em 3 passadas + um bloco em cada ponto EPOI. */
        for (int pass = -1; pass <= 1; pass++)
            for (int i = 0; i < st->map_pt_count; i++) {
                int j = (i + 1) % st->map_pt_count;
                gsKit_prim_line_3d(gs,
                    x1 + st->map_pts[i*2] * w + pass,
                    y1 + st->map_pts[i*2+1] * h, Z_MAP + 1,
                    x1 + st->map_pts[j*2] * w + pass,
                    y1 + st->map_pts[j*2+1] * h, Z_MAP + 1,
                    COL(0xE8, 0xF4, 0xFF, 0x6C));
            }
        for (int i = 0; i < st->map_pt_count; i++) {
            float mx = x1 + st->map_pts[i*2] * w;
            float my = y1 + st->map_pts[i*2+1] * h;
            rect(gs, mx - 2, my - 2, mx + 2, my + 2, Z_MAP + 2,
                 COL(0xFF, 0xFF, 0xFF, 0x80));
        }
        /* START: primeiro ponto EPOI, bloco amarelo maior. */
        float sx = x1 + st->map_pts[0] * w, sy = y1 + st->map_pts[1] * h;
        rect(gs, sx - 4, sy - 4, sx + 4, sy + 4, Z_MAP + 2,
             COL(0xFF, 0xE8, 0x40, 0x80));
    }
    for (int i = 7; i >= 1; i--) {
        float px = x1 + st->kart_x[i] * w, py = y1 + st->kart_y[i] * h;
        rect(gs, px - 3, py - 3, px + 3, py + 3, Z_MAP + 3,
             COL(0xFF, 0xB0, 0x30, 0x80));
    }
    float px = x1 + st->kart_x[0] * w, py = y1 + st->kart_y[0] * h;
    rect(gs, px - 5, py - 5, px + 5, py + 5, Z_MAP + 4,
         COL(0xFF, 0x30, 0x30, 0x80));
    frame(gs, px - 5, py - 5, px + 5, py + 5, Z_MAP + 5,
          COL(0xFF, 0xFF, 0xFF, 0x80));
}

void hud_draw(GSGLOBAL *gs, GSFONTM *font, const MkdsRaceState *st)
{
    char buf[64];
    int total_ms = (int)((st->frame * 1000) / MKDS_FPS);

    /* Caixa de item ORIGINAL (moldura+icone+roleta da ROM). */
    float ib = 60.0f;
    int item_drawn = 0;
#ifndef MKDS_HOST_TEST
    {
        UiBundle *b = hud_bundle();
        if (b) {
            if (st->roulette_running)
                item_drawn = ui_draw_item_roulette(
                    gs, b, MKDS_SAFE_LEFT + 6.0f,
                    MKDS_SAFE_TOP + 6.0f, 1.8f, Z_HUD,
                    st->roulette_upper, st->roulette_lower,
                    st->roulette_scroll, 1);
            else
                item_drawn = ui_draw_item_box(
                    gs, b, MKDS_SAFE_LEFT + 6.0f,
                    MKDS_SAFE_TOP + 6.0f, 1.8f, Z_HUD,
                    st->item_id ? st->item_id : 19);
        }
    }
#endif
    if (!item_drawn) {
        rect(gs, MKDS_SAFE_LEFT + 6.0f, MKDS_SAFE_TOP + 6.0f,
             MKDS_SAFE_LEFT + 6.0f + ib,
             MKDS_SAFE_TOP + 6.0f + ib, Z_HUD,
             COL(0x00, 0x00, 0x00, 0x80));
        frame(gs, MKDS_SAFE_LEFT + 6.0f, MKDS_SAFE_TOP + 6.0f,
              MKDS_SAFE_LEFT + 6.0f + ib,
              MKDS_SAFE_TOP + 6.0f + ib, Z_HUD,
              COL(0xC8, 0xE8, 0xFF, 0x80));
        if (st->item) {
            float sc = 1.7f;
            text(gs, font,
                 MKDS_SAFE_LEFT + 6.0f + (ib - CHAR_W(sc)) / 2.0f,
                 MKDS_SAFE_TOP + 6.0f + (ib - CHAR_H(sc)) / 2.0f,
                 sc, COL(0xFF, 0xD0, 0x40, 0x80),
                 st->item == 1 ? "M" : "S");
        }
    }

    /* LAP: topo direito (referencia Figure-8). */
    int lap_drawn = 0;
#ifndef MKDS_HOST_TEST
    {
        UiBundle *b = hud_bundle();
        if (b && st->laps_total > 0) {
            char nm[20];
            /* Fase 15F: as 3 imagens tem origem DS comum
             * (label -102, digito -37, slash -26; ui_draw_image
             * soma origem*escala). Ancora UNICA alinhada a
             * direita: grupo visual x 390..594, y 28..60.
             * Antes cada uma tinha ancora propria e o grupo
             * terminava em 568, desenquadrado/cortado. */
            float lap_x = MKDS_SAFE_RIGHT - 6.0f;
            float lap_y = MKDS_SAFE_TOP + 22.0f;
            lap_drawn = ui_draw_image(gs, b, "lap_label",
                                      lap_x, lap_y, 2.0f, Z_HUD);
            snprintf(nm, sizeof(nm), "lap_digit%d",
                     st->lap < 1 ? 1 : st->lap > 5 ? 5 : st->lap);
            lap_drawn &= ui_draw_image(gs, b, nm,
                                       lap_x, lap_y, 2.0f, Z_HUD);
            snprintf(nm, sizeof(nm), "lap_slash%d",
                     st->laps_total == 5 ? 5 : 3);
            lap_drawn &= ui_draw_image(gs, b, nm,
                                       lap_x, lap_y, 2.0f, Z_HUD);
        }
    }
#endif
    if (!lap_drawn) {
        snprintf(buf, sizeof(buf), "LAP %d/%d", st->lap,
                 st->laps_total > 0 ? st->laps_total : 3);
        text_right(gs, font, MKDS_SAFE_RIGHT - 6.0f,
                   MKDS_SAFE_TOP + 6.0f, 0.95f,
                   COL(0xFF, 0x70, 0x30, 0x80), buf);
    }

    /* Minimapa vertical inferior direito; TIME logo acima dele. */
    float map_top;
    draw_minimap(gs, font, st, &map_top);
    snprintf(buf, sizeof(buf), "TIME %d:%02d:%03d",
             total_ms / 60000, (total_ms / 1000) % 60, total_ms % 1000);
    text_right(gs, font, MKDS_SAFE_RIGHT - 6.0f, map_top - 24.0f,
               0.66f,
               COL(0xFF, 0xFF, 0xFF, 0x80), buf);

    /* Posicao grande: inferior esquerdo ("2nd" na referencia). */
    static const char *suffix[8] = {"1st","2nd","3rd","4th",
                                    "5th","6th","7th","8th"};
    int pos = st->position;
    if (pos < 1) pos = 1;
    if (pos > 8) pos = 8;
    static const u8 pos_col[8][3] = {
        {0xFF,0xD0,0x30},{0xE8,0xE8,0xF0},{0xE8,0x98,0x50},{0x60,0xE8,0x80},
        {0x50,0xC8,0xFF},{0xFF,0xA0,0xC8},{0xFF,0x80,0x50},{0xFF,0x40,0x40}};
    int pos_drawn = 0;
#ifndef MKDS_HOST_TEST
    {
        UiBundle *b = hud_bundle();
        if (b) {
            char nm[12];
            snprintf(nm, sizeof(nm), "pos%d", pos);
            /* origem (-16,-16), 32x32, escala 2,4 = 76,8px:
             * ancora p/ visual x 38..114,8, y 343,2..420
             * (antes vazava p/ x 29,6 e y 428,4: cortado) */
            pos_drawn = ui_draw_image(gs, b, nm,
                                      MKDS_SAFE_LEFT + 44.4f,
                                      MKDS_SAFE_BOT - 44.4f,
                                      2.4f, Z_HUD);
        }
    }
#endif
    if (!pos_drawn)
        text(gs, font, MKDS_SAFE_LEFT + 6.0f,
             MKDS_SAFE_BOT - 6.0f - CHAR_H(1.9f), 1.9f,
             COL(pos_col[pos-1][0], pos_col[pos-1][1],
                 pos_col[pos-1][2], 0x80), suffix[pos - 1]);
    if (st->extra[0])
        text(gs, font, MKDS_SAFE_LEFT, MKDS_SAFE_TOP + 72.0f, 0.62f,
             COL(0xFF, 0xFF, 0xFF, 0x80), st->extra);

    /* Diagnostico de audio (fase 3.2): so aparece se o audio NAO
     * estiver pronto, embaixo no centro, sem sobrepor a posicao.
     * st->status vem preenchido pelo main nesse caso. */
    if (st->status[0]) {
        /* Caixa propria no rodape central, texto truncado: nao
         * sobrepoe posicao (esq.) nem TIME/minimapa (dir.). */
        char diag[39]; /* truncado: nunca vira barra larga */
        snprintf(diag, sizeof(diag), "%.38s", st->status);
        float dw = CHAR_W(0.46f) * (float)strlen(diag) + 16.0f;
        float dx = 320.0f - dw / 2.0f;
        if (dx < 130.0f) dx = 130.0f;
        if (dx + dw > 455.0f) dx = 455.0f - dw;
        rect(gs, dx, MKDS_SAFE_BOT - 24.0f, dx + dw,
             MKDS_SAFE_BOT - 2.0f, Z_HUD, COL(0x08, 0x08, 0x10, 0x70));
        text(gs, font, dx + 8.0f, MKDS_SAFE_BOT - 21.0f, 0.46f,
             COL(0xFF, 0xC0, 0x80, 0x80), diag);
    }
    if (st->boosting)
        text(gs, font, MKDS_SAFE_LEFT, MKDS_SAFE_BOT - 78.0f, 0.7f,
             COL(0x40, 0xE8, 0xFF, 0x80), "MINI-TURBO!");
    else if (st->drifting)
        text(gs, font, MKDS_SAFE_LEFT, MKDS_SAFE_BOT - 78.0f, 0.7f,
             COL(0xFF, 0xFF, 0xFF, 0x80), "DRIFT");
    if (st->countdown > 0) {
        snprintf(buf, sizeof(buf), "%d", (st->countdown + 59) / 60);
        text(gs, font, 300.0f, 190.0f, 2.6f, COL(0xFF, 0xE8, 0x60, 0x80), buf);
    } else if (st->finished) {
        text(gs, font, 190.0f, 180.0f, 1.6f, COL(0xFF, 0xE8, 0x60, 0x80),
             "FINISH!");
        snprintf(buf, sizeof(buf), "posicao %d  tempo %d:%02d:%03d",
                 st->position, total_ms / 60000,
                 (total_ms / 1000) % 60, total_ms % 1000);
        text(gs, font, 150.0f, 235.0f, 0.8f, COL(0xFF, 0xFF, 0xFF, 0x80), buf);
    }
}

/* Tela sem assets: instrucao clara + cada caminho tentado (diagnostico
 * p/ o Rhuan fotografar). Sem acentos: FontM e' ASCII. */
void hud_draw_no_assets(GSGLOBAL *gs, GSFONTM *font, const char *report,
                        int have_track, int have_kart, int have_race)
{
    /* Area segura CRT reforcada (fotos do Rhuan na TV de tubo: o
     * texto cortava nas bordas): caixa x=[48,592], texto em x=64,
     * fonte menor. Linha de caminho: 62 chars * 6,0 px = 375 px. */
    rect(gs, 48, 24, 592, 424, Z_HUD, COL(0x08, 0x10, 0x20, 0x78));
    frame(gs, 48, 24, 592, 424, Z_HUD, COL(0xC8, 0xE8, 0xFF, 0x80));
    float y = 38.0f;
    text(gs, font, 64, y, 0.85f, COL(0xFF, 0xE8, 0x60, 0x80),
         "MKDS-PS2: faltam os assets"); y += 32;
    char buf[96];
    snprintf(buf, sizeof(buf), "track %s  kart %s  race %s",
             have_track ? "OK" : "FALTA", have_kart ? "OK" : "FALTA",
             have_race ? "OK" : "FALTA");
    text(gs, font, 64, y, 0.55f, COL(0xFF, 0xFF, 0xFF, 0x80), buf);
    y += 24;
    text(gs, font, 64, y, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "Gere no PC (gerar_assets.bat, da sua ROM) e copie"); y += 20;
    text(gs, font, 64, y, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "os 5 arquivos p/ MKDSPS2/assets/ na raiz do HD."); y += 20;
    text(gs, font, 64, y, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "PCSX2: assets ao lado do ELF + Host filesystem."); y += 26;
    const char *p = report;
    for (int line = 0; line < 16 && p && *p && y < 408.0f; line++) {
        char lbuf[64];
        int n = 0;
        while (p[n] && p[n] != '\n' && n < 62) n++;
        memcpy(lbuf, p, n); lbuf[n] = 0;
        /* pula o resto da linha longa sem desenhar fora da caixa */
        while (p[n] && p[n] != '\n') n++;
        text(gs, font, 64, y, 0.4f, COL(0xB8, 0xE8, 0xB8, 0x80), lbuf);
        y += 15;
        p += n + (p[n] == '\n' ? 1 : 0);
    }
}

/* Fundo xadrez azul original (fase 14 frente C): cores e passo
 * medidos no back_s do ui/menu.mk2u gerado da ROM (quadrados de
 * 16 px DS alternando (66,90,140)/(90,115,156)). Fase 15E: mesma
 * geometria full-bleed do asset (256x192 -> 640x448 inteiro,
 * quadrado na exibicao 4:3), sem moldura da cor de clear; o
 * back_s de verdade cobre o procedural quando o bundle existe. */
static void draw_loading_bg(GSGLOBAL *gs)
{
    const float sqx = 16.0f * MKDS_SCREEN_W / 256.0f;
    const float sqy = 16.0f * MKDS_SCREEN_H / 192.0f;
    for (int row = 0; row * sqy < MKDS_SCREEN_H; row++)
        for (int col = 0; col * sqx < MKDS_SCREEN_W; col++) {
            u64 c = ((row + col) & 1)
                ? COL(90, 115, 156, 0x80) : COL(66, 90, 140, 0x80);
            rect(gs, col * sqx, row * sqy,
                 (col + 1) * sqx, (row + 1) * sqy, Z_HUD - 10, c);
        }
    menu_draw_loading_bg(gs);
}

/* Menu inicial simples da fase 3 (fallback sem menu completo):
 * fundo xadrez original, sem faixa vermelha/titulo inventado
 * (fase 14 frente C). */
void hud_draw_menu(GSGLOBAL *gs, GSFONTM *font, int cc, int audio_state,
                   const char *audio_diag)
{
    draw_loading_bg(gs);
    char buf[64];
    snprintf(buf, sizeof(buf), "Figure-8 Circuit   <%dcc>", cc);
    text(gs, font, 150, 205, 1.0f, COL(0xFF, 0xFF, 0xFF, 0x80), buf);
    text(gs, font, 118, 252, 0.72f, COL(0xB8, 0xE8, 0xFF, 0x80),
         "Esquerda/Direita: cilindrada");
    text(gs, font, 168, 292, 0.9f, COL(0xFF, 0xE8, 0x60, 0x80),
         "START ou X: correr");
    text(gs, font, 92, 352, 0.58f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "X acelera  Quadrado freia  R1 drift  L1 item");
    text(gs, font, 150, 380, 0.58f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "SELECT minimapa  START reinicia");
    /* Diagnostico do audio (fase 3.2): a linha diz a etapa exata e
     * o codigo de retorno, p/ fotografar se ficar mudo. Verde =
     * pronto (um bip confirma no menu; a musica entra ao largar). */
    if (audio_diag && audio_diag[0])
        text(gs, font, 70, 410, 0.52f,
             audio_state == 2 ? COL(0x90, 0xE8, 0x90, 0x80)
                              : COL(0xFF, 0xC0, 0x80, 0x80),
             audio_diag);
}

/* Tela de carregamento (fase 14 frente C, foto do Rhuan na fase
 * 13): o DS nao tem tela de loading propria -- a transicao mantem
 * o fundo xadrez azul. Nada de faixa vermelha, titulo inventado ou
 * texto grande em pt-BR. So a etapa em fonte pequena no rodape
 * (diagnostico se uma carga travar: ele ve onde parou). */
void hud_draw_boot(GSGLOBAL *gs, GSFONTM *font, const char *etapa)
{
    draw_loading_bg(gs);
    if (etapa && etapa[0]) {
        float w = CHAR_W(0.42f) * (float)strlen(etapa);
        text(gs, font, (MKDS_SCREEN_W - w) * 0.5f, 404.0f, 0.42f,
             COL(0xFF, 0xFF, 0xFF, 0x80), etapa);
    }
}
