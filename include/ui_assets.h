/* ui_assets.h - graficos ORIGINAIS de menu/HUD (fase 5, frente A).
 *
 * Assets externos gerados da ROM do usuario pelo conversor
 * (tools/extractor/ui_assets.py -> assets/ui/NAME.mk2u, formato MK2U v1
 * documentado la e em docs/FIDELIDADE-UI.md). Nada Nintendo no ELF:
 * sem o .mk2u, toda funcao de desenho retorna 0 e quem chama desenha
 * o fallback de primitivas/FontM da fase 4 (fallback limpo).
 *
 * Bundles (um por tela/grupo, carregar sob demanda):
 *   ui/title.mk2u    titulo (arte+logo, botoes SINGLE/MULTI/WFC)
 *   ui/menu.mk2u     fundo geral, SELECT GAME, botoes de modo
 *   ui/engine.mk2u   SELECT CLASS 50/100/150/Mirror
 *   ui/char.mk2u     SELECT CHARACTER, nomes, icones de personagem
 *   ui/kart.mk2u     selecao de kart + icones dos 36 karts
 *   ui/cup.mk2u      SELECT CUP, nomes/marcas/trofeus, pictures
 *   ui/select2.mk2u  batalha/missao/time trials (selecao)
 *   ui/hud.mk2u      corrida: caixa de item + icones, posicao, LAP,
 *                    goal_mr00..07 (nota de missao race_goal_mr_m,
 *                    celula 7-grade, fase 13)
 *   ui/record.mk2u   recordes    ui/option.mk2u  opcoes
 *   ui/emblem.mk2u   editor de emblema
 *   ui/result.mk2u   resultados GP + goal_mr00..07 e new_record00
 *                    (cabecalho NEW RECORD do TT, fase 13; copia
 *                    p/ o menu nao carregar o hud inteiro)
 *
 * VRAM: upload LAZY (so sobe a imagem quando desenha/pre-carrega).
 * O alocador do gsKit e' bump sem free individual: a troca de tela
 * continua sendo gsKit_vram_clear + re-upload da fonte (vram_reset
 * do main.c) e depois ui_assets_invalidate() em cada bundle vivo -
 * o proximo desenho re-sobe da RAM, sem reler o arquivo. Menu tem
 * ~1,3 MB livres de VRAM; uma tela de menu desenhada usa tipico
 * 100-400 KB. Na corrida, pre-carregar os icones de item no load
 * (ui_assets_preupload "item") p/ a roleta nao engasgar: sao ~20
 * texturas 32x32 PSMT8, ~40 KB com CLUTs.
 *
 * Coordenadas: imagens guardam origem em pixels DS (256x192).
 * Frente 32: arte de titulo/fundo pode vir com upscale limpo 2x
 * (u32 reserved do registro = log2 do fator); w/h/origem fisicos
 * dobram no arquivo, mas toda API aqui devolve/desenha em pixels
 * logicos DS - chamador nao muda. Asset 2x exige este runtime.
 * ui_draw_image_ds() mapeia a tela DS inteira p/ a area segura CRT
 * (escala uniforme, centralizado); ui_draw_image() desenha em pixels
 * de tela 640x448 com escala propria (HUD nos cantos, ex. caixa de
 * item no topo esquerdo igual a referencia Figure-8).
 *
 * Exemplo (menu de modo, integracao posterior em menu.c/main.c):
 *   static UiBundle ui_menu; static u8 ui_buf[512*1024];
 *   ui_assets_load(&ui_menu, "ui/menu.mk2u", ui_buf, sizeof(ui_buf));
 *   // por frame, antes do texto/cursor:
 *   ui_draw_image_ds(gs, &ui_menu, "back_s", 0, 0, 100);
 *   ui_draw_image_ds(gs, &ui_menu,
 *                    sel==0 ? "btn_gp_on" : "btn_gp_off", 56, 22, 200);
 *   // ou a composicao original inteira (BNCL, estados repetidos):
 *   ui_draw_layout(gs, &ui_menu, "mode_s", 0, 5, 200);
 *
 * Exemplo (caixa de item fiel + roleta, integracao em hud.c):
 *   static UiBundle ui_hud;
 *   ui_assets_load_alloc(&ui_hud, "ui/hud.mk2u", 1024*1024);
 *   ui_assets_preupload(gs, &ui_hud, "item");   // sem lag na roleta
 *   ItemRouletteHud rh; items_roulette_hud(&items, 0, &rh);
 *   ui_draw_item_roulette(gs, &ui_hud, MKDS_SAFE_LEFT, MKDS_SAFE_TOP,
 *                         2.0f, 65200, rh.upper, rh.lower,
 *                         rh.scroll_y_px, rh.running);
 *   // parado: ui_draw_item_box(gs,&ui_hud,x,y,2.0f,z, held_item_id);
 *   // posicao/LAP: ui_draw_image(gs,&ui_hud,"pos2",x,y,2.0f,z);
 *   //              ui_draw_image(gs,&ui_hud,"lap_label",x,y,2.0f,z);
 */
#ifndef MKDS_UI_ASSETS_H
#define MKDS_UI_ASSETS_H

#include "mkds_ps2.h"

#define UI_MAX_NAME 24

typedef struct {
    const u8 *data;      /* MK2U in RAM (do chamador or malloc own) */
    u32 size;
    void *owned;         /* != NULL if ui_assets_load_alloc alocou */
    int num_images;
    int num_layouts;
    GSTEXTURE *textures; /* malloc: num_images, upload lazy */
    u8 *uploaded;        /* malloc: flag by image */
    u32 vram_uploaded;   /* bytes alocados in the VRAM in this residencia */
    int filter_linear;   /* 1 = bilinear, 0 = nearest (default, DS) */
    char bundle_name[28];
} UiBundle;

/* Contrato dos load_*: bundle zerado (static/memset) ou ja carregado
 * (recarregar libera o anterior; fase 19). Nunca lixo de pilha.
 * Carrega via assets_load_file p/ buf do chamador (buf precisa viver
 * enquanto o bundle for usado). Retorna 0 ok, <0 erro/ausente. */
int ui_assets_load(UiBundle *b, const char *name, void *buf, u32 buf_size);
/* Equal, but allocates a RAM (malloc max_bytes) e frees no unload. */
int ui_assets_load_alloc(UiBundle *b, const char *name, u32 max_bytes);
/* Valid a MK2U already in RAM (host test / buffer own). */
int ui_assets_load_mem(UiBundle *b, const void *buf, u32 size);
void ui_assets_unload(UiBundle *b);
int ui_assets_valid(const UiBundle *b);

/* After gsKit_vram_clear (+ font): marca tudo p/ re-upload lazy. */
void ui_assets_invalidate(UiBundle *b);
void ui_assets_set_filter(UiBundle *b, int linear);

/* Index of the image by the name, -1 if not existe. */
int ui_assets_find(const UiBundle *b, const char *name);
/* Dimensoes/origem (pixels DS) by name; 0 ok, <0 not achou. */
int ui_assets_image_info(const UiBundle *b, const char *name,
                         int *w, int *h, int *origin_x, int *origin_y);
/* Sobe p/ VRAM as imagens com o prefixo (NULL = todas) ainda nao
 * residentes. Retorna bytes de VRAM alocados nesta chamada. */
int ui_assets_preupload(GSGLOBAL *gs, UiBundle *b, const char *prefix);
/* Teto de uploads lazy por frame (bytes de VRAM): chamar no inicio
 * do desenho do menu. Imagem que nao couber no orcamento do frame
 * fica pendente (uploaded=0) e sobe no frame seguinte, em vez de
 * todas subirem num frame so quando o bundle fica pronto (relato
 * 2026-12-22: trava na selecao de personagem). Pelo menos 1 upload
 * por frame sempre acontece. bytes<=0 = sem teto. */
void ui_assets_upload_budget_reset(int bytes);

/* Desenha em pixels de tela: (x,y) e' a ancora; o canto da imagem
 * fica em (x + origin_x*scale, y + origin_y*scale). Retorna 1 se
 * desenhou, 0 se bundle/imagem ausente (fallback do chamador). */
int ui_draw_image(GSGLOBAL *gs, UiBundle *b, const char *name,
                  float x, float y, float scale, int z);
/* Desenha em coordenadas DS (256x192) mapeadas p/ a tela unica:
 * PAR 4:3 (sx/sy=1,0714, frente 23), tela DS centrada em x=320
 * dentro da area segura (x=40..600, y=28..420 em 640x448). */
int ui_draw_image_ds(GSGLOBAL *gs, UiBundle *b, const char *name,
                     float ds_x, float ds_y, int z);
/* Fase 15 frente E: escala anisotropica (sx != sy). O framebuffer
 * 640x448 e' exibido em 4:3 na CRT/PCSX2 (pixel nao-quadrado,
 * PAR 0,933): p/ a arte DS 256x192 (4:3, pixel quadrado) aparecer
 * SEM distorcao, sx/sy precisa ser 640/448 / (256/192) = 1,0714.
 * A escala uniforme antiga (2,104) deixava a arte espremida 6,6%
 * na horizontal e com moldura da cor de clear ao redor (foto do
 * Rhuan fase 14: borda azul solida). Ancora/origem como
 * ui_draw_image, mas origem escala por eixo. */
int ui_draw_image_xy(GSGLOBAL *gs, UiBundle *b, const char *name,
                     float x, float y, float sx, float sy, int z);
/* Fundo 256x192 sangrando ate as bordas do framebuffer inteiro
 * (640x448): na exibicao 4:3 e' exatamente a tela DS cheia, sem
 * moldura solida. P/ fundos (xadrez/back_s/title_sub_bg), nao p/
 * botoes/texto (esses ficam na area segura via ui_draw_image_ds). */
int ui_draw_image_full(GSGLOBAL *gs, UiBundle *b, const char *name,
                       int z);
/* Layout original (BNCL): desenha as entradas [first, first+count)
 * do grupo usando (x,y) do BNCL como ancora DS da imagem, na ordem
 * do arquivo. count<0 = ate o fim. Entradas repetidas sao estados
 * (normal/selecionado): quem integra escolhe a faixa. AVISO: o BNCL
 * parece ser layout de botao/toque, nao ancora exata do sprite em
 * todas as telas (ex. botoes de modo: BNCL x=56 p/ barra de 208 px
 * centrada em 24..232) - confira por tela e ajuste com
 * ui_layout_entry() + ui_draw_image_ds() se precisar. Retorna
 * quantas desenhou. */
int ui_draw_layout(GSGLOBAL *gs, UiBundle *b, const char *group,
                   int first, int count, int z);
int ui_layout_count(const UiBundle *b, const char *group);
/* Entrada crua do layout (indice global no grupo): nome da imagem e
 * posicao/flags BNCL. Retorna 0 ok, <0 fora do grupo. */
int ui_layout_entry(const UiBundle *b, const char *group, int index,
                    char *image_name, int name_cap,
                    int *x, int *y, int *flags);

/* Scale vertical/origem of the screen DS mapeada (640x448, PAR). */
float ui_ds_scale(void);
void ui_ds_origin(float *x, float *y); /* corner of the screen DS mapeada */

/* ---- Caixa de item / icones (hud.mk2u) ----
 * item_id usa os valores ITEM_* de items.h (0..17, ITEM_NONE=19),
 * sem depender do header: a tabela de nomes fica em ui_assets.c. */
const char *ui_item_icon_name(int item_id); /* NULL if without icon */
/* Moldura original (itembox_frame, 38x38 DS) + icone centrado.
 * (x,y) = canto superior esquerdo da moldura, scale em px de tela
 * por px DS (2.0 = moldura de 76 px). item_id=ITEM_NONE so moldura. */
int ui_draw_item_box(GSGLOBAL *gs, UiBundle *b, float x, float y,
                     float scale, int z, int item_id);
/* Roleta igual ao original: dois icones rolando dentro da moldura
 * (upper entrando, lower saindo, scroll_y_px 0..32 em px DS, como
 * ItemRouletteHud de items.h). running=0 desenha so o lower parado.
 * O recorte e' feito ajustando UV/quad (sem scissor do GS). */
int ui_draw_item_roulette(GSGLOBAL *gs, UiBundle *b, float x, float y,
                          float scale, int z, int upper_item,
                          int lower_item, int scroll_y_px, int running);

#endif
