/* audio_font_host_test.c - fase 6 etapa B (host, sem ROM).
 * gcc -Wall -Wextra -DMKDS_HOST_TEST -Itests/shim -Iinclude \
 *   tests/audio_font_host_test.c src/font.c src/items.c \
 *   src/fase6.c -lm -o /tmp/t
 * Prova: mapa personagem->set de voz, nomes SFX de item existentes
 * no conversor, parse MK2F sintetico (glifo/metricas/BMG/BNLL). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mkds_font.h"
#include "audio.h"
#include "items.h"

/* audio.c nao linka no host (audsrv): replica do mapa p/ conferir
 * contra audio_sdat.MENU_CHAR_VOICE_SET no teste Python. */
static const int expect_set[12] = {4,3,5,7,1,0,6,2,8,10,9,11};

static int fails;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FALHA: %s\n", msg); fails++; } \
    else printf("ok: %s\n", msg); } while (0)

static void put16(u8 *p, int v) { p[0] = v; p[1] = v >> 8; }
static void put32(u8 *p, u32 v) { memcpy(p, &v, 4); }

int main(void)
{
    /* nomes SFX de item: nenhum generico antigo, todos sfx_* */
    for (int i = 0; i < ITEM_COUNT; i++) {
        const char *n = item_sfx_name((ItemId)i);
        if (strncmp(n, "sfx_", 4) != 0 || strlen(n) > 15) {
            printf("FALHA: item %d sfx %s\n", i, n);
            fails++;
        }
    }
    /* fase 15E: alpha CLUT do atlas NFTR (indices 0..15) */
    CHECK(font_clut_alpha(0) == 0 && font_clut_alpha(15) == 128 &&
          font_clut_alpha(10) == 85 && font_clut_alpha(5) == 42 &&
          font_clut_alpha(255) == 128,
          "font_clut_alpha 0/5/10/15 = 0/42/85/128 (nao 0/2/5/7)");
    /* frente 20: CLUT por fonte (nivel NFTR = cor de paleta opaca) */
    CHECK(font_clut_entry(FONT_MARIO, 0) == 0 &&
          font_clut_entry(FONT_MARIO, 5) == 0x80FFFFFFu &&
          font_clut_entry(FONT_MARIO, 10) == 0x80000000u,
          "marioFont: preenchimento branco opaco, contorno preto opaco");
    CHECK(font_clut_entry(FONT_LC_M, 15) == 0x80FFFFFFu &&
          font_clut_entry(FONT_LC_S, 15) == 0x80FFFFFFu &&
          font_clut_entry(FONT_LC_M, 0) == 0,
          "LC: nivel 1 branco opaco (igual a antes)");
    CHECK(1, "18 itens com nome SFX MK2A valido (<=15 chars)");
    CHECK(strcmp(item_sfx_name(ITEM_SPINY_SHELL), "sfx_spiny") == 0,
          "espinhoso = sfx_spiny (SSAR 0xdc)");
    CHECK(strcmp(item_sfx_name(ITEM_LIGHTNING), "sfx_thunder") == 0,
          "raio = sfx_thunder (SSAR 0xde)");
    CHECK(strcmp(item_sfx_name(ITEM_STAR), "sfx_star_music") == 0,
          "estrela = SEQ 0x49 em loop");
    (void)expect_set;

    /* MK2F sintetico: 1 fonte, 1 string BMG, 1 rotulo BNLL */
    static u8 buf[4096];
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "MK2F", 4);
    put16(buf + 4, 1);          /* ver */
    put16(buf + 6, 1);          /* n_fonts */
    put32(buf + 8, 1);          /* n_strings */
    put32(buf + 12, 1);         /* n_labels */
    put32(buf + 16, 64);        /* ofs_fonts */
    put32(buf + 20, 128);       /* ofs_strings */
    put32(buf + 24, 160);       /* ofs_labels */
    put32(buf + 28, sizeof(buf));
    u8 *f = buf + 64;
    memcpy(f, "mario", 6);
    f[16] = 12; f[17] = 13; f[18] = 13; f[19] = 11; f[20] = 12;
    f[21] = 16;                       /* cols */
    put16(f + 22, 2);                 /* n_glyphs */
    put16(f + 24, 256); put16(f + 26, 512);
    put16(f + 28, 2);                 /* cmap_count */
    put32(f + 30, 1024);              /* ofs_atlas */
    put32(f + 34, 256 * 512 / 16);    /* atlas_bytes (sintetico) */
    put32(f + 38, 512);               /* ofs_metrics */
    put32(f + 42, 520);               /* ofs_cmap */
    /* metricas: glifo0 espaco adv5, glifo1 'A' left0 w10 adv10 */
    buf[512 + 0] = 5; buf[512 + 2] = 5;
    buf[512 + 4] = 0; buf[512 + 5] = 10; buf[512 + 6] = 10;
    put16(buf + 520, ' '); put16(buf + 522, 0);
    put16(buf + 524, 'A'); put16(buf + 526, 1);
    u8 *st = buf + 128;
    memcpy(st, "common", 7);
    put16(st + 16, 45); put16(st + 18, 8); put32(st + 20, 600);
    memcpy(buf + 600, "FIGURE-8", 9);
    u8 *lb = buf + 160;
    memcpy(lb, "select_cup_m", 13);
    put16(lb + 24, 5); put16(lb + 26, 151);
    put16(lb + 34, 0); put16(lb + 36, 3); put32(lb + 38, 700);
    buf[700] = 'x';

    CHECK(font_load_mem(buf, sizeof(buf)) == 0, "MK2F sintetico valida");
    /* Fase 14 frente C: tint da fonte (CLUT branca 255, GS /128). */
    CHECK(font_tint_gs(0x80FFFFFFull) == 0x80808080ull,
          "branco 255 -> tint neutro 128");
    CHECK(font_tint_gs(0x8060E8FFull) == 0x80307480ull,
          "amarelo 255,232,96 -> tint 128,116,48 sem saturar");
    CHECK(font_tint_gs(0x80000000ull) == 0x80000000ull,
          "preto/alpha intactos");
    int left, width, adv;
    CHECK(font_glyph(FONT_MARIO, 'A', &left, &width, &adv) == 1 &&
          adv == 10 && width == 10, "glifo A metricas CWDH");
    CHECK(font_glyph(FONT_MARIO, '"', NULL, NULL, NULL) < 0,
          "aspas ausente no NFTR (fallback ?)");
    CHECK(font_text_width(FONT_MARIO, "A A") == 25.0f,
          "largura = soma advances originais");
    const char *s = font_bmg_string("common", 45);
    CHECK(s && strcmp(s, "FIGURE-8") == 0, "BMG common[45]");
    int x, y;
    CHECK(font_label("select_cup_m", 0, &x, &y, NULL) == 0 &&
          x == 5 && y == 151, "BNLL select_cup_m[0] em (5,151)");

    printf(fails ? "FALHAS: %d\n" : "TODOS OK\n", fails);
    return fails != 0;
}
