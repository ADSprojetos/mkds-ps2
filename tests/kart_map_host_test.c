/* kart_map_host_test.c - tabela personagem->karts no host.
 * gcc -Wall -Wextra -DMKDS_HOST_TEST -Itests/shim -Iinclude \
 *     tests/kart_map_host_test.c src/menu.c src/save_mc.c src/font.c \
 *     -o /tmp/kart_map_host_test && /tmp/kart_map_host_test
 * (stubs gsKit iguais aos do menu_host_test.c)
 *
 * Tabela esperada = ROM europeia: gKartNames[kartIndex] (modelo)
 * + kart_select.bmg via gKartMessageIndexTable (nome), com
 * kartIndex = personagem_enum*3+variante. Slot do menu:
 * 0=Standard, 1=tematico, 2=desbloqueavel. Regressao que este
 * teste trava: nome "Rambi Rider" desenhando o modelo Wildlife
 * (b/c trocados p/ 6 personagens) e Standard dos nao-Mario
 * mostrando o modelo b. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "kart_map.h"
#include "mkds_font.h"

void gsKit_prim_sprite(GSGLOBAL *gs, float x1, float y1, float x2,
                       float y2, int z, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)x2; (void)y2; (void)z; (void)color; }
void gsKit_prim_triangle_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                            float x2, float y2, int z2,
                            float x3, float y3, int z3, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)z1; (void)x2; (void)y2; (void)z2;
  (void)x3; (void)y3; (void)z3; (void)color; }
void gsKit_prim_line_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                        float x2, float y2, int z2, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)z1; (void)x2; (void)y2; (void)z2;
  (void)color; }
void gsKit_fontm_print_scaled(GSGLOBAL *gs, GSFONTM *font, float x,
                              float y, int z, float scale, u64 color,
                              const char *string)
{ (void)gs; (void)font; (void)x; (void)y; (void)z; (void)scale;
  (void)color; (void)string; }

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; \
    printf("FALHOU: "); printf(__VA_ARGS__); printf("\n"); } \
    else { printf("ok: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* esperado[menu_char][slot] = { nome no menu, kartIndex DS, arquivo } */
static const struct { const char *name; int ds; int file; }
expected[12][3] = {
    { {"Standard MR", 0, 0}, {"B Dasher", 2, 2},
      {"Shooting Star", 1, 1} },                                  /* Mario */
    { {"Standard LG", 21, 27}, {"Poltergust 4000", 22, 15},
      {"Streamliner", 23, 16} },                                  /* Luigi */
    { {"Standard PC", 12, 28}, {"Royale", 14, 10},
      {"Light Tripper", 13, 9} },                                 /* Peach */
    { {"Standard YS", 18, 29}, {"Egg 1", 19, 13},
      {"Cucumber", 20, 14} },                                     /* Yoshi */
    { {"Standard TD", 6, 30}, {"Mushmellow", 7, 5},
      {"4-Wheel Cradle", 8, 6} },                                 /* Toad */
    { {"Standard DK", 3, 31}, {"Rambi Rider", 5, 4},
      {"Wildlife", 4, 3} },                                       /* DK */
    { {"Standard WR", 15, 32}, {"Brute", 16, 11},
      {"Dragonfly", 17, 12} },                                    /* Wario */
    { {"Standard BW", 9, 33}, {"Tyrant", 11, 8},
      {"Hurricane", 10, 7} },                                     /* Bowser */
    { {"Standard DS", 27, 34}, {"Power Flower", 29, 20},
      {"Light Dancer", 28, 19} },                                 /* Daisy */
    { {"Standard DB", 24, 35}, {"Banisher", 26, 18},
      {"Dry Bomber", 25, 17} },                                   /* Dry Bones */
    { {"Standard WL", 30, 36}, {"Gold Mantis", 31, 21},
      {"Zipper", 32, 22} },                                       /* Waluigi */
    { {"Standard RB", 33, 37}, {"ROB-BLS", 34, 23},
      {"ROB-LGS", 35, 24} }                                       /* R.O.B. */
};

int main(void)
{
    int seen_ds[36] = {0}, seen_file[KART_MAP_FILES] = {0};
    for (int c = 0; c < MENU_CHARS; c++) {
        for (int s = 0; s < MENU_KARTS_PER_CHAR; s++) {
            const MenuKartInfo *k = &menu_karts[c * 3 + s];
            int ds = kart_map_ds_kart_index(c, s);
            int file = kart_map_file_index(c, s);
            CHECK(k->name && k->name[0] &&
                  strcmp(k->name, expected[c][s].name) == 0,
                  "%s slot%d nome '%s'", menu_chars[c].name, s,
                  k->name ? k->name : "(null)");
            CHECK(k->owner == c,
                  "%s slot%d dono=%d", menu_chars[c].name, s, k->owner);
            CHECK(ds == expected[c][s].ds && file == expected[c][s].file,
                  "%s slot%d %s -> kartIndex DS %d, arquivo k%02d",
                  menu_chars[c].name, s, expected[c][s].name, ds, file);
            CHECK(ds >= 0 && ds < 36 && !seen_ds[ds],
                  "kartIndex DS %d unico", ds);
            if (ds >= 0 && ds < 36) seen_ds[ds] = 1;
            CHECK(file >= 0 && file < KART_MAP_FILES && !seen_file[file],
                  "arquivo k%02d unico (sem duplicado slot0=slot1)", file);
            if (file >= 0 && file < KART_MAP_FILES) seen_file[file] = 1;
            /* variante coerente com o kartIndex */
            CHECK(kart_map_variant[c][s] == ds % 3 &&
                  kart_map_ds_char[c] == ds / 3,
                  "%s slot%d variante %d do enum %d",
                  menu_chars[c].name, s, kart_map_variant[c][s],
                  kart_map_ds_char[c]);
        }
    }
    /* cobertura: 36 kartIndex DS, arquivos do menu 36 distintos;
     * k25/k26 (HH_b/c, fora do original) e k38 (Standard SG)
     * ficam fora do menu de proposito */
    int n_ds = 0, n_file = 0;
    for (int i = 0; i < 36; i++) n_ds += seen_ds[i];
    for (int i = 0; i < KART_MAP_FILES; i++) n_file += seen_file[i];
    CHECK(n_ds == 36, "36 kartIndex DS cobertos (%d)", n_ds);
    CHECK(n_file == 36 && !seen_file[25] && !seen_file[26] &&
          !seen_file[KART_MAP_SHYGUY_FILE],
          "36 arquivos no menu; HH_b/c e Standard SG fora (%d)", n_file);
    CHECK(KART_MAP_SHYGUY_DS_KART == 36 && KART_MAP_SHYGUY_FILE == 38,
          "Shy Guy: so' Standard, kartIndex 36, k38");
    /* offset do piloto: presente p/ todo kart (y > 0, sem afundar) */
    for (int ki = 0; ki < 37; ki++)
        CHECK(kart_map_driver_offset_fx12[ki][1] > 0,
              "offset kartIndex %d y=%d fx12 > 0", ki,
              kart_map_driver_offset_fx12[ki][1]);
    /* casos nomeados pelo usuario */
    CHECK(kart_map_file_index(5, 1) == 4,
          "DK Rambi Rider = k04 (kart_DK_c), nao o jipe Wildlife k03");
    CHECK(kart_map_file_index(7, 1) == 8,
          "Bowser Tyrant = k08 (kart_KP_c), nao Hurricane k07");
    CHECK(kart_map_file_index(5, 0) == 31 &&
          kart_map_file_index(7, 0) == 33,
          "Standard DK/BW = bundles proprios k31/k33, nao o modelo b");
    printf(fails ? "KART_MAP: %d FALHAS\n" : "KART_MAP: TUDO OK\n", fails);
    return fails != 0;
}
