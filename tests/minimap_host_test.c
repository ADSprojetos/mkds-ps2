/* minimap_host_test.c - frente 15: duas vistas do minimapa.
 * Alternancia do SELECT, vista inicial da opcao salva (com
 * migracao do legado zoom/oculto), mapeamento mundo->mapa,
 * caixa ancorada no canto e transicao com stagger.
 * gcc -Wall -Wextra -Iinclude tests/minimap_host_test.c -lm \
 *     -o /tmp/minimap_host_test */
#include <stdio.h>
#include <math.h>
#include "minimap.h"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; \
    printf("FALHOU: "); printf(__VA_ARGS__); printf("\n"); } \
    else { printf("ok: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int near(float a, float b) { return fabsf(a - b) < 0.001f; }

int main(void)
{
    /* SELECT alterna as duas vistas e volta; nunca oculta. */
    int v = MINIMAP_VIEW_HEADS;
    v = minimap_toggle(v);
    CHECK(v == MINIMAP_VIEW_TRACK, "SELECT: cabecinhas -> tracado");
    v = minimap_toggle(v);
    CHECK(v == MINIMAP_VIEW_HEADS, "SELECT: tracado -> cabecinhas");
    CHECK(minimap_toggle(2) == MINIMAP_VIEW_HEADS &&
          minimap_toggle(-1) == MINIMAP_VIEW_HEADS,
          "vista invalida volta p/ cabecinhas (mapa nao some)");

    /* Vista inicial: opcao nova e migracao do save antigo. */
    CHECK(minimap_view_from_option(0) == MINIMAP_VIEW_HEADS,
          "opcao 0 = cabecinhas");
    CHECK(minimap_view_from_option(1) == MINIMAP_VIEW_TRACK,
          "opcao 1 = tracado (legado zoom idem)");
    CHECK(minimap_view_from_option(2) == MINIMAP_VIEW_HEADS,
          "legado 2 (oculto) = cabecinhas, mapa visivel");
    CHECK(minimap_view_from_option(99) == MINIMAP_VIEW_HEADS,
          "opcao fora da faixa = cabecinhas");

    /* Mundo -> u/v: cantos, centro e fora dos bounds. */
    float u = -1, w = -1;
    CHECK(minimap_world_to_uv(-100, 50, -100, 300, 50, 250, &u, &w) &&
          near(u, 0) && near(w, 0), "canto min -> (0,0)");
    CHECK(minimap_world_to_uv(300, 250, -100, 300, 50, 250, &u, &w) &&
          near(u, 1) && near(w, 1), "canto max -> (1,1)");
    CHECK(minimap_world_to_uv(100, 150, -100, 300, 50, 250, &u, &w) &&
          near(u, 0.5f) && near(w, 0.5f), "centro -> (0.5,0.5)");
    CHECK(minimap_world_to_uv(500, -50, -100, 300, 50, 250, &u, &w) &&
          u > 1 && w < 0, "fora dos bounds nao clamp no mapeamento");
    u = 7; w = 7;
    CHECK(!minimap_world_to_uv(0, 0, 10, 10, 0, 5, &u, &w) &&
          u == 7 && w == 7, "bounds degenerados: recusa sem escrever");
    CHECK(near(minimap_clamp_uv(1.5f), 1.03f) &&
          near(minimap_clamp_uv(-1.5f), -0.03f) &&
          near(minimap_clamp_uv(0.5f), 0.5f),
          "clamp de desenho +-3%% alem da caixa");

    /* Caixa: ancora inferior direita, aspecto + PAR, teto. */
    float x1, y1, bw, bh;
    minimap_box(0.55f, 80, 108, 594, 420, &x1, &y1, &bw, &bh);
    CHECK(near(x1 + bw, 594) && near(y1 + bh, 420),
          "ancora (594,420) canto inferior direito");
    CHECK(bh <= 108.001f && bw <= 80.001f, "dentro do teto 80x108");
    CHECK(near(bw / bh, 0.55f * 1.0714286f),
          "aspecto preservado com PAR 4:3 (%.3f)", bw / bh);
    minimap_box(2.0f, 80, 108, 594, 420, &x1, &y1, &bw, &bh);
    CHECK(near(bw, 80) && bh < 40, "pista larga usa a largura toda");
    minimap_box(0, 80, 108, 594, 420, &x1, &y1, &bw, &bh);
    CHECK(bw >= 24 && bh >= 24, "aspecto invalido: caixa minima");

    /* Transicao: 16 frames de logica, sem passar do alvo. */
    float mix = 1.0f;
    mix = minimap_mix_step(mix, MINIMAP_VIEW_TRACK, 8);
    CHECK(near(mix, 0.5f), "meio da transicao em 8 frames");
    mix = minimap_mix_step(mix, MINIMAP_VIEW_TRACK, 100);
    CHECK(near(mix, 0.0f), "assenta no tracado limpo sem passar");
    mix = minimap_mix_step(mix, MINIMAP_VIEW_HEADS, 2);
    CHECK(near(mix, 0.125f), "render 30fps: delta 2 avanca 2/16");
    mix = minimap_mix_step(0.5f, MINIMAP_VIEW_HEADS, -5);
    CHECK(near(mix, 0.5f), "delta negativo nao anda");

    /* Stagger: lider entra primeiro/sai por ultimo. */
    CHECK(minimap_marker_scale(0, 1) == 0 &&
          minimap_marker_scale(0, 8) == 0, "mix 0: ninguem");
    CHECK(minimap_marker_scale(1, 1) == 1 &&
          minimap_marker_scale(1, 8) == 1, "mix 1: todos inteiros");
    CHECK(minimap_marker_scale(0.5f, 1) >
          minimap_marker_scale(0.5f, 8),
          "lider a frente do ultimo no stagger");
    CHECK(minimap_marker_scale(0.5f, 99) ==
          minimap_marker_scale(0.5f, 8), "rank clampado 1..8");
    float prev = -1; int mono = 1;
    for (int i = 0; i <= 20; i++) {
        float s = minimap_marker_scale(i / 20.0f, 4);
        if (s < prev) mono = 0;
        prev = s;
    }
    CHECK(mono, "escala monotonica com o mix");

    printf(fails ? "RESULTADO: %d FALHAS\n" : "RESULTADO: TUDO OK\n",
           fails);
    return fails ? 1 : 0;
}
