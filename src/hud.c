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
#include <math.h> /* sqrtf: segment grosso do tracado */
#include "mkds_ps2.h"
#include "minimap.h" /* front 15: two vistas no SELECT */
#include "menu.h" /* menu_draw_loading_bg: background xadrez original */
#ifndef MKDS_HOST_TEST
#include "mkds_font.h"
#endif
#ifndef MKDS_HOST_TEST
#include "ui_assets.h"
#include "asset_stream.h"
static UiBundle hud_ui; static int hud_ui_tried; static int hud_ui_id = -1;
static UiBundle *hud_bundle(void){
    if (hud_ui_id < 0) hud_ui_id = as_register("ui/hud.mk2u", AS_CAT_UI);
    if (!hud_ui_tried) {
        hud_ui_tried = 1;
        as_mark_loading(hud_ui_id);
        if (ui_assets_load_alloc(&hud_ui, "ui/hud.mk2u",
                                 1024 * 1024) == 0)
            as_mark_resident(hud_ui_id, hud_ui.size);
        else
            as_mark_failed(hud_ui_id);
    }
    if (ui_assets_valid(&hud_ui)) as_touch(hud_ui_id);
    return ui_assets_valid(&hud_ui) ? &hud_ui : NULL;
}
/* Frente 15 (cabecinhas do minimapa): as cabecas originais ja
 * existem nos assets -- player_m00..12 (32x32, player_character_M
 * do Main2D) dentro do ui/char.mk2u, o bundle da selecao de
 * personagem. O hud.mk2u da corrida NAO tem cabeca por personagem
 * (race_s00..07 sao celulas sem a copia por personagem do DS).
 * Entao o char.mk2u entra no bloco da corrida junto do hud:
 * +343 KB de RAM (corrida usa ~10-13 dos 32 MB) e VRAM so das
 * 13 cabecinhas pre-carregadas (13 x 576 B = 7,5 KB, upload lazy
 * do resto nunca acontece). Filtro linear so neste bundle: a
 * cabeca de 32 px desenhada a ~14 px sem bilinear vira serrilha
 * ilegivel no CRT; o hud (caixa/LAP/posicao) segue nearest.
 * Sem o arquivo, draw_minimap cai p/ marcador colorido. */
static UiBundle head_ui; static int head_ui_tried; static int head_ui_id = -1;
static UiBundle *head_bundle(void){
    if (head_ui_id < 0) head_ui_id = as_register("ui/char.mk2u", AS_CAT_UI);
    if (!head_ui_tried) {
        head_ui_tried = 1;
        as_mark_loading(head_ui_id);
        if (ui_assets_load_alloc(&head_ui, "ui/char.mk2u",
                                 512 * 1024) == 0) {
            ui_assets_set_filter(&head_ui, 1);
            as_mark_resident(head_ui_id, head_ui.size);
        } else
            as_mark_failed(head_ui_id);
    }
    if (ui_assets_valid(&head_ui)) as_touch(head_ui_id);
    return ui_assets_valid(&head_ui) ? &head_ui : NULL;
}
void hud_ui_preupload(GSGLOBAL *gs){
    UiBundle *b = hud_bundle();
    if (b) {
        ui_assets_preupload(gs, b, "item");
        ui_assets_preupload(gs, b, "pos");
        ui_assets_preupload(gs, b, "lap");
    }
    /* Cabecinhas sobem no load da corrida (tela de carregamento),
     * nao no primeiro frame: SELECT nao engasga e a vista inicial
     * ja nasce com as cabecas. */
    UiBundle *h = head_bundle();
    if (h) ui_assets_preupload(gs, h, "player_m");
}
void hud_ui_invalidate(void){
    if (hud_ui_tried) ui_assets_invalidate(&hud_ui);
    if (head_ui_tried) ui_assets_invalidate(&head_ui);
}
/* Streaming: HUD so existe na corrida; na volta ao menu libera os
 * ~620 KB p/ os bundles de selecao (recarrega na proxima corrida). */
void hud_ui_release(void){
    if (ui_assets_valid(&hud_ui)) {
        ui_assets_unload(&hud_ui);
        hud_ui_tried = 0;
        if (hud_ui_id >= 0) as_mark_evicted(hud_ui_id);
    }
    if (ui_assets_valid(&head_ui)) {
        ui_assets_unload(&head_ui);
        head_ui_tried = 0;
        if (head_ui_id >= 0) as_mark_evicted(head_ui_id);
    }
}
u32 hud_ui_resident_bytes(void){
    return (ui_assets_valid(&hud_ui) ? hud_ui.size : 0) +
           (ui_assets_valid(&head_ui) ? head_ui.size : 0);
}
/* Frente 1 (itens visuais na pista): icone REAL do item (o mesmo
 * da roleta, item_* 32x32 do ui/hud.mk2u) centrado em (cx,cy) com
 * meia-largura/altura em px de tela, p/ o billboard projetado do
 * main.c desenhar banana/casco/bomba/etc. reconheciveis em vez de
 * quadrado colorido liso. Reusa o bundle ja residente na corrida
 * e os icones ja pre-carregados por hud_ui_preupload("item"):
 * ZERO VRAM/RAM nova (upload lazy so aconteceria se a roleta
 * ainda nao tivesse subido aquele icone -- mesma textura).
 * Retorna 1 se desenhou; 0 = sem bundle/icone (fallback do
 * chamador). item_id = ITEM_* de items.h (0..17). */
int hud_draw_item_icon(GSGLOBAL *gs, int item_id, float cx, float cy,
                       float half_w, float half_h, int z){
    UiBundle *b = hud_bundle();
    const char *name = ui_item_icon_name(item_id);
    int w, h, ox, oy;
    float sx, sy;
    if (!b || !name || half_w <= 0.0f || half_h <= 0.0f) return 0;
    if (ui_assets_image_info(b, name, &w, &h, &ox, &oy) != 0 ||
        w <= 0 || h <= 0)
        return 0;
    sx = 2.0f * half_w / (float)w;
    sy = 2.0f * half_h / (float)h;
    /* ui_draw_image_xy: canto = ancora + origem*escala; ancora
     * escolhida p/ o canto cair em (cx-half_w, cy-half_h) seja
     * qual for a origem guardada no MK2U (icones: -16,-16). */
    return ui_draw_image_xy(gs, b, name,
                            cx - half_w - (float)ox * sx,
                            cy - half_h - (float)oy * sy,
                            sx, sy, z);
}
#else
void hud_ui_preupload(GSGLOBAL *gs){(void)gs;}
void hud_ui_invalidate(void){}
void hud_ui_release(void){}
u32 hud_ui_resident_bytes(void){ return 0; }
int hud_draw_item_icon(GSGLOBAL *gs, int item_id, float cx, float cy,
                       float half_w, float half_h, int z){
    (void)gs; (void)item_id; (void)cx; (void)cy;
    (void)half_w; (void)half_h; (void)z;
    return 0;
}
#endif

#define COL(r, g, b, a) GS_SETREG_RGBAQ((r), (g), (b), (a), 0x00)
#define Z_HUD  65200
#define Z_MAP  65300

/* Avanco by character of the FontM with Spacing=0.58 (see main.c). */
#define CHAR_W(scale) (26.0f * 0.58f * (scale)) /* avanco real of the FontM */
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

/* Text with shadow (legibilidade about a track, without sprite still). */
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
        /* Font NFTR not uploaded (VRAM): FontM in time of nada. */
    }
#endif
    gsKit_fontm_print_scaled(gs, font, x + 2, y + 2, Z_HUD + 1, scale,
                             COL(0x00, 0x00, 0x00, 0x80), s);
    gsKit_fontm_print_scaled(gs, font, x, y, Z_HUD + 2, scale, color, s);
}
/* Text alinhado a right finishing in x_right (inside of the area safe). */
static void text_right(GSGLOBAL *gs, GSFONTM *font, float x_right, float y,
                       float scale, u64 color, const char *s)
{
    /* width visual: (n-1) avancos + celula full do last glifo */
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

/* ---- Frente 15: minimapa de duas vistas (SELECT) ----
 * Vista cabecinhas: tracado da pista inteira + cabeca original
 * de cada corredor (player_m do char.mk2u) sobre ele, objetos de
 * item no mapa e badge do item na mao do oponente -- o DS mostra
 * o item na mao na lista de posicoes da tela de baixo; sem lista
 * na tela unica, o badge junto a cabeca e' o equivalente.
 * Vista tracado limpo: so tracado + xadrez de largada.
 * SELECT alterna (borda em main.c); a troca anima em ~0,27 s:
 * cabecinhas/itens encolhem ate sumir (stagger por posicao,
 * lider por ultimo) ou crescem de volta com ease-out. Sem painel
 * nem fundo nas duas vistas: so tracado com halo de contraste. */

/* Personagem do menu (0..11) -> celula player_mNN (ordem DS:
 * Mario, DK, Toad, Bowser, Peach, Wario, Yoshi, Luigi, Dry
 * Bones, Daisy, Waluigi, R.O.B.). Mesma tabela do
 * char_driver_index do main.c, conferida contra os icon_* do
 * char.mk2u (icon_mario=celula 0, icon_luigi=7, icon_peach=4...). */
#ifndef MKDS_HOST_TEST
static const int map_head_cell[12] = {
    0, 7, 4, 6, 2, 1, 5, 3, 9, 8, 10, 11
};
#endif
/* Cor de identidade por personagem (fallback sem char.mk2u e
 * anel do marcador): Mario, Luigi, Peach, Yoshi, Toad, DK,
 * Wario, Bowser, Daisy, Dry Bones, Waluigi, R.O.B. */
static const u8 map_char_col[12][3] = {
    {0xE8,0x28,0x28},{0x28,0xB8,0x38},{0xF8,0xA8,0xC8},
    {0x38,0xC8,0x48},{0xF0,0xF0,0xF0},{0xA8,0x68,0x38},
    {0xF8,0xD0,0x28},{0x48,0xA8,0x38},{0xF8,0x98,0x28},
    {0xC8,0xC8,0xC8},{0x78,0x38,0xB8},{0x98,0xA8,0xB8}
};
/* ITEM_* (items.h, 0..17) -> celula race_sNN do hud.mk2u: a arte
 * pequena original da lista de posicoes do DS (16x16, feita p/
 * ler em ~10 px; melhor que reduzir o icone 32x32 da roleta).
 * Conferido contra RACE_S_CELL_* da decompilacao. */
#ifndef MKDS_HOST_TEST
static const int map_item_cell[18] = {
    27, /* shell green */      20, /* shell red */
    34, /* banana */           23, /* fake box */
    17, /* mushroom */         19, /* mushroom x3 */
    31, /* bob-omb */          32, /* shell espinhoso/azul */
    33, /* radius */             28, /* shell green x3 */
    35, /* banana x3 */        21, /* shell red x3 */
    25, /* star */          24, /* mushroom golden */
    29, /* bullet bill */      26, /* blooper */
    30, /* boo */              22  /* box that skips (?) */
};
#endif
#define MAP_CELL_ROULETTE 22 /* "?" enquanto a roulette turns (DS) */

/* Retangulo of cantos cortados (background do marcador without virar
 * block square): 3 sprites. */
static void rounded_rect(GSGLOBAL *gs, float cx, float cy,
                         float hw, float hh, int z, u64 c)
{
    float cut = hw < hh ? hw * 0.45f : hh * 0.45f;
    if (cut > 3.0f) cut = 3.0f;
    rect(gs, cx - hw + cut, cy - hh, cx + hw - cut, cy + hh, z, c);
    rect(gs, cx - hw, cy - hh + cut, cx + hw, cy + hh - cut, z, c);
}
/* Frame fina (frame() has 3 px, grosso other p/ marcador). */
static void frame_thin(GSGLOBAL *gs, float cx, float cy,
                       float hw, float hh, float t, int z, u64 c)
{
    rect(gs, cx - hw, cy - hh, cx + hw, cy - hh + t, z, c);
    rect(gs, cx - hw, cy + hh - t, cx + hw, cy + hh, z, c);
    rect(gs, cx - hw, cy - hh, cx - hw + t, cy + hh, z, c);
    rect(gs, cx + hw - t, cy - hh, cx + hw, cy + hh, z, c);
}

/* Segmento grosso do tracado: quad (2 triangulos) de meia-
 * largura hw perpendicular ao segmento. Tres passadas (halo
 * escuro, contorno claro, nucleo) leem sobre qualquer pista:
 * asfalto claro, grama, neve ou ceu no canto da tela. */
static void thick_seg(GSGLOBAL *gs, float ax, float ay,
                      float bx, float by, float hw, int z, u64 c)
{
    float dx = bx - ax, dy = by - ay;
    float len = sqrtf(dx * dx + dy * dy);
    float px, py;
    if (len < 0.01f) return;
    px = -dy / len * hw; py = dx / len * hw;
    gsKit_prim_triangle_3d(gs, ax + px, ay + py, z,
                           ax - px, ay - py, z,
                           bx + px, by + py, z, c);
    gsKit_prim_triangle_3d(gs, bx + px, by + py, z,
                           ax - px, ay - py, z,
                           bx - px, by - py, z, c);
}

/* Icone pequeno de item (badge/objeto no mapa) centrado, altura
 * size px (largura com PAR 1,0714 p/ nao espremer). 1=desenhou. */
static int draw_map_item_icon(GSGLOBAL *gs, int item_id,
                              float cx, float cy, float size, int z)
{
#ifndef MKDS_HOST_TEST
    UiBundle *b = hud_bundle();
    char nm[12];
    if (!b || item_id < 0 || item_id >= 18 || size <= 0.0f)
        return 0;
    snprintf(nm, sizeof(nm), "race_s%02d", map_item_cell[item_id]);
    /* source (-8,-8): ancora no center draws centrado */
    if (ui_draw_image_xy(gs, b, nm, cx, cy,
                         size * 1.0714286f / 16.0f, size / 16.0f, z))
        return 1;
    return hud_draw_item_icon(gs, item_id, cx, cy,
                              size * 0.5357f, size * 0.5f, z);
#else
    (void)gs; (void)item_id; (void)cx; (void)cy; (void)size; (void)z;
    return 0;
#endif
}

/* Cabecinha de um corredor: fundo escuro translucido (separa a
 * cabeca do tracado/pista), sprite original, anel na cor do
 * personagem (jogador: anel branco grosso, cabeca maior).
 * size = altura em px; scale = 0..1 da transicao. */
static void draw_map_head(GSGLOBAL *gs, int character, int is_player,
                          float cx, float cy, float size, int z)
{
    int ch = character < 0 ? 0 : character > 11 ? 11 : character;
    float hw = size * 0.5357f + 1.5f; /* meia-largura c/ PAR */
    float hh = size * 0.5f + 1.5f;
    int drawn = 0;
    /* shadow deslocada + background: contraste in qualquer background */
    rounded_rect(gs, cx + 1.0f, cy + 1.5f, hw, hh, z,
                 COL(0x00, 0x00, 0x00, 0x38));
    rounded_rect(gs, cx, cy, hw, hh, z + 1,
                 COL(0x10, 0x16, 0x24, is_player ? 0x68 : 0x58));
#ifndef MKDS_HOST_TEST
    {
        UiBundle *b = head_bundle();
        if (b) {
            char nm[12];
            snprintf(nm, sizeof(nm), "player_m%02d",
                     map_head_cell[ch]);
            /* source (-16,-16): ancora no center */
            drawn = ui_draw_image_xy(gs, b, nm, cx, cy,
                                     size * 1.0714286f / 32.0f,
                                     size / 32.0f, z + 2);
        }
    }
#endif
    if (!drawn) {
        /* Fallback sem char.mk2u: marcador na cor do personagem
         * com faixa escura (nunca quadrado laranja generico). */
        float fw = size * 0.40f, fh = size * 0.40f;
        rect(gs, cx - fw, cy - fh, cx + fw, cy + fh, z + 2,
             COL(map_char_col[ch][0], map_char_col[ch][1],
                 map_char_col[ch][2], 0x80));
        rect(gs, cx - fw, cy - fh, cx + fw, cy - fh * 0.35f, z + 3,
             COL(0x18, 0x18, 0x20, 0x80));
    }
    if (is_player)
        frame_thin(gs, cx, cy, hw, hh, 2.0f, z + 4,
                   COL(0xFF, 0xFF, 0xFF, 0x80));
    else
        frame_thin(gs, cx, cy, hw, hh, 1.0f, z + 4,
                   COL(map_char_col[ch][0], map_char_col[ch][1],
                       map_char_col[ch][2], 0x70));
}

/* State of the transicao (only drawing; a vista mora in st). */
static float map_mix = 1.0f;
static int map_mix_frame = -1;

static void draw_minimap(GSGLOBAL *gs, GSFONTM *font, const MkdsRaceState *st,
                         float *map_top_out)
{
    (void)font;
    /* Caixa maxima 80x108 (era 72x100): cabecinha de 14 px le
     * sem o mapa virar painel -- 12,5% da largura, ancorado no
     * canto inferior direito (594,420), TIME acima. */
    float x1, y1, w, h;
    float x2 = MKDS_SAFE_RIGHT - 6.0f, y2 = MKDS_SAFE_BOT - 6.0f;
    minimap_box(st->map_aspect, 80.0f, 108.0f, x2, y2,
                &x1, &y1, &w, &h);
    *map_top_out = y1;

    /* Transicao: delta de frames de logica desde o ultimo
     * desenho; salto p/ tras/grande (nova corrida, pausa longa)
     * encaixa direto na vista, sem animar do nada. */
    {
        int delta = st->frame - map_mix_frame;
        if (map_mix_frame < 0 || delta < 0 || delta > 60)
            map_mix = st->minimap_mode == MINIMAP_VIEW_TRACK
                          ? 0.0f : 1.0f;
        else
            map_mix = minimap_mix_step(map_mix, st->minimap_mode,
                                       delta);
        map_mix_frame = st->frame;
    }

    if (st->map_pts && st->map_pt_count > 2) {
        /* Decimacao: ponto intermediario some se o segmento
         * projetado desde o ultimo desenhado for < 2 px; o
         * fechamento do loop sempre sai. Segmentos guardados
         * p/ as 3 passadas nao recomputarem projecao. */
        static float seg[256][4];
        int nseg = 0;
        int a = 0;
        for (int i = 1; i <= st->map_pt_count && nseg < 256; i++) {
            int b = (i == st->map_pt_count) ? 0 : i;
            float ax = x1 + st->map_pts[a*2] * w;
            float ay = y1 + st->map_pts[a*2+1] * h;
            float bx = x1 + st->map_pts[b*2] * w;
            float by = y1 + st->map_pts[b*2+1] * h;
            if (i < st->map_pt_count) {
                float dx = bx - ax, dy = by - ay;
                if (dx * dx + dy * dy < 9.0f) continue;
            } else if (a == 0) {
                break;
            }
            seg[nseg][0] = ax; seg[nseg][1] = ay;
            seg[nseg][2] = bx; seg[nseg][3] = by;
            nseg++;
            a = b;
        }
        /* Contraste em 3 passadas: halo escuro largo (separa de
         * fundo claro), contorno claro (separa de fundo escuro)
         * e nucleo cinza-azulado. Sem painel/fundo retangular. */
        for (int i = 0; i < nseg; i++)
            thick_seg(gs, seg[i][0], seg[i][1], seg[i][2], seg[i][3],
                      1.8f, Z_MAP + 2, COL(0xF2, 0xF6, 0xFF, 0x78));
        for (int i = 0; i < nseg; i++)
            thick_seg(gs, seg[i][0], seg[i][1], seg[i][2], seg[i][3],
                      1.1f, Z_MAP + 3, COL(0x7E, 0x92, 0xAC, 0x80));
        /* Largada: xadrez 2x2 de 3,5 px no primeiro ponto EPOI,
         * com contorno escuro p/ ler sobre o tracado. */
        float sx = x1 + st->map_pts[0] * w, sy = y1 + st->map_pts[1] * h;
        rect(gs, sx - 4.5f, sy - 4.5f, sx + 4.5f, sy + 4.5f,
             Z_MAP + 4, COL(0x10, 0x10, 0x14, 0x80));
        rect(gs, sx - 3.5f, sy - 3.5f, sx, sy, Z_MAP + 5,
             COL(0xFF, 0xFF, 0xFF, 0x80));
        rect(gs, sx, sy, sx + 3.5f, sy + 3.5f, Z_MAP + 5,
             COL(0xFF, 0xFF, 0xFF, 0x80));
    }

    if (!st->map_pts || st->map_pt_count <= 2) {
        /* Arena/missao sem EPOI: sem tracado p/ desenhar, um
         * contorno sutil da area (bounds) da contexto as
         * cabecinhas e nao deixa a vista limpa vazia. */
        frame_thin(gs, (x1 + x2) * 0.5f, (y1 + y2) * 0.5f,
                   w * 0.5f, h * 0.5f, 2.6f, Z_MAP + 1,
                   COL(0x08, 0x0E, 0x1C, 0x40));
        frame_thin(gs, (x1 + x2) * 0.5f, (y1 + y2) * 0.5f,
                   w * 0.5f, h * 0.5f, 1.4f, Z_MAP + 2,
                   COL(0xF2, 0xF6, 0xFF, 0x60));
    }

    if (map_mix <= 0.001f) return; /* tracado clean assentado */

    /* Objetos de item no mapa (embaixo das cabecas), como as
     * celulas de item da tela de baixo do DS. Ameaca ao jogador
     * (casco mirando/chegando) ganha anel pulsante discreto --
     * e' o aviso de "item coming from behind" do original. */
    {
        float iscale = minimap_marker_scale(map_mix, 1);
        int n = st->map_item_count;
        if (n > 16) n = 16;
        for (int i = 0; i < n; i++) {
            float px = x1 + minimap_clamp_uv(st->map_items[i].x) * w;
            float py = y1 + minimap_clamp_uv(st->map_items[i].y) * h;
            float size = (st->map_items[i].threat ? 12.0f : 10.0f) *
                         (0.35f + 0.65f * iscale);
            if (st->map_items[i].threat) {
                float ph = (float)(st->frame % 36) / 36.0f;
                float r = size * 0.62f + ph * 4.0f;
                int alpha = (int)(0x68 * (1.0f - ph));
                frame_thin(gs, px, py, r * 1.0714f, r, 1.5f,
                           Z_MAP + 6,
                           COL(0xFF, 0x40, 0x30, alpha));
            }
            rounded_rect(gs, px, py, size * 0.58f, size * 0.54f,
                         Z_MAP + 7, COL(0x10, 0x16, 0x24, 0x50));
            if (!draw_map_item_icon(gs, st->map_items[i].item_id,
                                    px, py, size, Z_MAP + 8)) {
                float fw = size * 0.32f;
                rect(gs, px - fw, py - fw, px + fw, py + fw,
                     Z_MAP + 8, COL(0xFF, 0xD0, 0x40, 0x80));
            }
        }
    }

    /* Cabecinhas: bots do ultimo p/ o lider (lider por cima dos
     * bots), jogador por ultimo e maior. So corredores ativos
     * (TT/missao nao mostram fantasma parado no grid). */
    {
        int active = st->active_karts;
        if (active < 1) active = 8; /* state old without o field */
        if (active > 8) active = 8;
        /* Ordem de desenho: ultimo colocado primeiro, lider por
         * cima dos bots (rank invalido/empate nao some ninguem). */
        int order[7], no = 0;
        for (int i = 1; i < active; i++) order[no++] = i;
        for (int i = 1; i < no; i++) {
            int v = order[i], j = i - 1;
            int rv = st->kart_rank[v] >= 1 && st->kart_rank[v] <= 8
                         ? st->kart_rank[v] : 0;
            while (j >= 0) {
                int rj = st->kart_rank[order[j]] >= 1 &&
                                 st->kart_rank[order[j]] <= 8
                             ? st->kart_rank[order[j]] : 0;
                if (rj >= rv) break;
                order[j + 1] = order[j]; j--;
            }
            order[j + 1] = v;
        }
        for (int oi = 0; oi < no; oi++) {
            int i = order[oi];
            int rank = st->kart_rank[i] >= 1 && st->kart_rank[i] <= 8
                           ? st->kart_rank[i] : 8;
            {
                float px, py, sc, size;
                sc = minimap_marker_scale(map_mix, rank);
                if (sc <= 0.01f) continue;
                px = x1 + minimap_clamp_uv(st->kart_x[i]) * w;
                py = y1 + minimap_clamp_uv(st->kart_y[i]) * h;
                if (px > MKDS_SAFE_RIGHT - 10.0f)
                    px = MKDS_SAFE_RIGHT - 10.0f;
                if (py > MKDS_SAFE_BOT - 10.0f)
                    py = MKDS_SAFE_BOT - 10.0f;
                size = 14.0f * (0.35f + 0.65f * sc);
                /* z abaixo do veu da pausa (65330); ordem de
                 * desenho decide entre bots (ZTST GEQUAL) */
                draw_map_head(gs, st->kart_char[i], 0, px, py, size,
                              Z_MAP + 12);
                /* Badge do item na mao/efeito ativo (ou "?" da
                 * roleta), canto inferior direito da cabeca. */
                if (st->kart_held[i] >= 0 || st->kart_held[i] == -2) {
                    float bx = px + size * 0.46f;
                    float by = py + size * 0.46f;
                    float bs = 9.5f * (0.35f + 0.65f * sc);
                    int z = Z_MAP + 18;
                    rounded_rect(gs, bx, by, bs * 0.58f, bs * 0.54f,
                                 z, COL(0x10, 0x16, 0x24, 0x70));
                    if (st->kart_held[i] == -2) {
#ifndef MKDS_HOST_TEST
                        UiBundle *b = hud_bundle();
                        char nm[12];
                        snprintf(nm, sizeof(nm), "race_s%02d",
                                 MAP_CELL_ROULETTE);
                        if (!b || !ui_draw_image_xy(
                                gs, b, nm, bx, by,
                                bs * 1.0714286f / 16.0f, bs / 16.0f,
                                z + 1))
#endif
                            rect(gs, bx - 1.5f, by - 1.5f,
                                 bx + 1.5f, by + 1.5f, z + 1,
                                 COL(0xFF, 0xFF, 0xFF, 0x80));
                    } else if (!draw_map_item_icon(
                                   gs, st->kart_held[i], bx, by, bs,
                                   z + 1)) {
                        rect(gs, bx - 2.0f, by - 2.0f,
                             bx + 2.0f, by + 2.0f, z + 1,
                             COL(0xFF, 0xD0, 0x40, 0x80));
                    }
                }
            }
        }
        /* Player: larger, anel white, always by cima. */
        {
            float sc = minimap_marker_scale(
                map_mix, st->kart_rank[0] >= 1 && st->kart_rank[0] <= 8
                             ? st->kart_rank[0] : 1);
            if (sc > 0.01f) {
                float px = x1 + minimap_clamp_uv(st->kart_x[0]) * w;
                float py = y1 + minimap_clamp_uv(st->kart_y[0]) * h;
                if (px > MKDS_SAFE_RIGHT - 11.0f)
                    px = MKDS_SAFE_RIGHT - 11.0f;
                if (py > MKDS_SAFE_BOT - 11.0f)
                    py = MKDS_SAFE_BOT - 11.0f;
                draw_map_head(gs, st->kart_char[0], 1, px, py,
                              16.5f * (0.35f + 0.65f * sc),
                              Z_MAP + 21);
            }
        }
    }
}

void hud_draw(GSGLOBAL *gs, GSFONTM *font, const MkdsRaceState *st)
{
    char buf[64];
    int total_ms = (int)((st->frame * 1000) / MKDS_FPS);

    /* Box of item ORIGINAL (frame+icon+roulette of the ROM). */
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
                    st->item_id /* 0=shell green, 19=none */);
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

    /* LAP: top direito (referencia Figure-8). */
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

    /* Minimap vertical inferior direito; TIME soon above dele. */
    float map_top;
    draw_minimap(gs, font, st, &map_top);
    snprintf(buf, sizeof(buf), "TIME %d:%02d:%03d",
             total_ms / 60000, (total_ms / 1000) % 60, total_ms % 1000);
    text_right(gs, font, MKDS_SAFE_RIGHT - 6.0f, map_top - 24.0f,
               0.66f,
               COL(0xFF, 0xFF, 0xFF, 0x80), buf);

    /* Position large: inferior esquerdo ("2nd" in the referencia). */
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
        /* Below of the box of item (ends y96), without sobrepor. */
        text(gs, font, MKDS_SAFE_LEFT, MKDS_SAFE_TOP + 80.0f, 0.62f,
             COL(0xFF, 0xFF, 0xFF, 0x80), st->extra);

    /* Diagnostico de audio (fase 3.2): so aparece se o audio NAO
     * estiver pronto, embaixo no centro, sem sobrepor a posicao.
     * st->status vem preenchido pelo main nesse caso. */
    if (st->status[0]) {
        /* Caixa propria no rodape central, texto truncado: nao
         * sobrepoe posicao (esq.) nem TIME/minimapa (dir.). */
        char diag[39]; /* truncado: never vira barra larga */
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
    /* Phase 19: to the side of the position large (x38..115, y343..420),
     * not about ela. */
    /* ADRIANO: without text MINI-TURBO/DRIFT in the screen; foguinho in the wheels basta. */
    if (st->countdown > 0) {
        snprintf(buf, sizeof(buf), "%d", (st->countdown + 59) / 60);
        text(gs, font, 300.0f, 190.0f, 2.6f, COL(0xFF, 0xE8, 0x60, 0x80), buf);
    } else if (st->finished) {
        text(gs, font, 190.0f, 180.0f, 1.6f, COL(0xFF, 0xE8, 0x60, 0x80),
             "FINISH!");
        snprintf(buf, sizeof(buf), "position %d  time %d:%02d:%03d",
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
         "MKDS-PS2: assets missing"); y += 32;
    char buf[96];
    snprintf(buf, sizeof(buf), "track %s  kart %s  race %s",
             have_track ? "OK" : "MISSING", have_kart ? "OK" : "MISSING",
             have_race ? "OK" : "MISSING");
    text(gs, font, 64, y, 0.55f, COL(0xFF, 0xFF, 0xFF, 0x80), buf);
    y += 24;
    text(gs, font, 64, y, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "Generate on PC (generate_assets.bat, from your ROM) and copy"); y += 20;
    text(gs, font, 64, y, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "the 5 files to MKDSPS2/assets/ at the HDD root."); y += 20;
    text(gs, font, 64, y, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "PCSX2: assets next to the ELF + Host filesystem."); y += 26;
    const char *p = report;
    for (int line = 0; line < 16 && p && *p && y < 408.0f; line++) {
        char lbuf[64];
        int n = 0;
        while (p[n] && p[n] != '\n' && n < 62) n++;
        memcpy(lbuf, p, n); lbuf[n] = 0;
        /* skips o resto of the line longa without draw outside of the box */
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
         "Left/Right: engine class");
    text(gs, font, 168, 292, 0.9f, COL(0xFF, 0xE8, 0x60, 0x80),
         "START or X: race");
    text(gs, font, 92, 352, 0.58f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "X accel.  Square brake  R1 drift  L1 item");
    text(gs, font, 150, 380, 0.58f, COL(0xFF, 0xFF, 0xFF, 0x80),
         "SELECT minimap  START pause");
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
