/* font.h - fonte/rotulos/textos ORIGINAIS (fase 6 etapa B).
 * assets/font.mk2f gerado da ROM do usuario (font_assets.py):
 * NFTR marioFont/LC_Font_m/LC_Font_s (atlas PSMT8 + metricas
 * CWDH + CMAP), textos BMG *_us e rotulos BNLL (layout).
 * Sem o asset, tudo retorna 0/NULL e o chamador usa FontM. */
#ifndef MKDS_FONT_H
#define MKDS_FONT_H

#include "mkds_ps2.h"

enum { FONT_MARIO = 0, FONT_LC_M = 1, FONT_LC_S = 2, FONT_COUNT = 3 };

/* Loads font.mk2f sob demanda (1x). 1 if disponivel. */
int font_available(void);
/* Se a 1a tentativa foi antes da montagem USB (mass: ausente),
 * permite tentar de novo depois dela; sem isto a fonte original
 * ficava ausente a sessao inteira. No-op se ja carregou. */
void font_retry_reset(void);
/* Valid MK2F already in RAM (host test). */
int font_load_mem(const void *buf, u32 size);
void font_invalidate(void);   /* after gsKit_vram_clear: re-upload lazy */
/* Sobe o atlas da fonte do menu ja na tela de loading (fps30):
 * o upload de 128 KB nao cai no 1o frame da selecao. */
void font_preupload(GSGLOBAL *gs);

/* Glifo of a code Latin-1/Unicode: index or -1; metricas DS px. */
int font_glyph(int font, int code, int *left, int *width, int *advance);
int font_cell_h(int font);
/* Width do text in px DS (sum of the advances originais). */
float font_text_width(int font, const char *s);
/* Converte cor RGBAQ de framebuffer (RGB 0..255, alpha 0..128)
 * p/ o tint do sprite da fonte: a CLUT do atlas e branca 255 e o
 * GS modula textura*tint/128, entao tint RGB tem que ser cor/2
 * (255 -> 128 neutro). Sem isso toda cor >127 saturava x2 e o
 * texto colorido saia lavado (ex.: 255,232,96 virava 255,255,191).
 * Alpha passa intacto (128 = opaco). Pura, p/ host test. */
u64 font_tint_gs(u64 color);
/* Alpha da CLUT p/ indice do atlas NFTR (0..15, fase 15E): o
 * conversor grava nivel*15/max (marioFont 2bpp -> indices
 * 0/5/10/15; LC 1bpp -> 0/15). A CLUT antiga fazia
 * alpha=indice*128/255 (max 5/128 = 4% opaco): TODO texto
 * dinamico saia fantasma (video fase 15: stats/nomes/rodape
 * invisiveis). Correto: indice/15 -> alpha 0..128. Pura. */
int font_clut_alpha(int index);
/* Entrada CLUT (RGBA LE, alpha 0..128) p/ indice do atlas, por
 * fonte (frente 20): marioFont nivel 1 (indice 5) = preenchimento
 * branco opaco, nivel 2 (indice 10) = contorno preto opaco --
 * como a paleta colorBase+nivel do NNS G2d original; LC nivel 1
 * (indice 15) = branco opaco. Pura, p/ host test. */
u32 font_clut_entry(int font, int index);
/* Desenha (x,y = topo) com escala; cor GS RGBAQ. Retorna largura
 * desenhada em px de tela, 0 se sem asset (fallback do chamador). */
float font_draw(GSGLOBAL *gs, int font, float x, float y, float scale,
                int z, u64 color, const char *s);
/* Texto BMG original por fonte/indice (ex.: "common", 44 =
 * "FIGURE-8 CIRCUIT"); NULL se ausente. Escape BMG vira \x01<tipo>. */
const char *font_bmg_string(const char *src, int idx);
int font_bmg_count(const char *src);
/* Rotulo BNLL por arquivo/indice: posicao DS + texto (placeholder
 * japones na maioria; o layout e' o dado fiel). 0 ok, <0 ausente. */
int font_label(const char *file, int idx, int *x, int *y,
               const char **text_utf16);
/* BNLL completo (fase 7 frente B): x/y em px DS (256x192, s12 ja
 * com sinal), flags dos nibbles altos e campos crus f3/f4 do
 * arquivo (semantica parcial: cor/fonte/alinhamento nao
 * confirmados na decompilacao - nao inventar). text_utf16 aponta
 * p/ dentro do font.mk2f (placeholder, nao desenhar). */
typedef struct {
    int x, y;
    int xflags, yflags;
    int f3, f4;
    const char *text_utf16;
} FontLabelInfo;
int font_label_ex(const char *file, int idx, FontLabelInfo *out);
/* Quantos labels BNLL o file has no font.mk2f (0 = absent). */
int font_label_count(const char *file);

#endif
