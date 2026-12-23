/* pad_host_test.c - analogico neutro = direcao zero (fase 3.3)
 * + frente 26: mapeamento completo da corrida (pad_map.h),
 * mescla D-Pad x analogico e conflitos corrigidos (balao x
 * item, diag x balao/drift fica no pause_host_test).
 * Feedback do Rhuan: "o analogico desligado fica puxando pra
 * esquerda". Com o analogico desligado os bytes vem 0 no PCSX2;
 * isso TEM que virar 0, nao -1.
 * gcc -Wall -Wextra -Iinclude tests/pad_host_test.c -lm -o /tmp/pad_host_test */
#include <stdio.h>
#include <math.h>
#include "pad_axis.h"
#include "pad_map.h"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; \
    printf("FALHOU: "); printf(__VA_ARGS__); printf("\n"); } \
    else { printf("ok: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void)
{
    /* Analogico desligado: qualquer byte e' neutro. */
    CHECK(pad_axis_normalize(0, 0) == 0.0f,
          "desligado byte 0 -> 0 (nao esquerda total)");
    CHECK(pad_axis_normalize(255, 0) == 0.0f,
          "desligado byte 255 -> 0");
    CHECK(pad_axis_normalize(128, 0) == 0.0f,
          "desligado byte 128 -> 0");
    /* Analogico ligado e solto: centro e vizinhanca = 0. */
    CHECK(pad_axis_normalize(128, 1) == 0.0f, "centro 128 -> 0");
    CHECK(pad_axis_normalize(100, 1) == 0.0f, "solto 100 -> 0");
    CHECK(pad_axis_normalize(156, 1) == 0.0f, "solto 156 -> 0");
    CHECK(pad_axis_normalize(92, 1) == 0.0f, "borda deadzone 92 -> 0");
    CHECK(pad_axis_normalize(164, 1) == 0.0f, "borda deadzone 164 -> 0");
    /* Curso util reescalado ate os extremos. */
    CHECK(pad_axis_normalize(0, 1) == -1.0f, "esquerda total 0 -> -1");
    CHECK(pad_axis_normalize(255, 1) == 1.0f, "direita total 255 -> 1");
    float mid_l = pad_axis_normalize(46, 1);
    float mid_r = pad_axis_normalize(210, 1);
    CHECK(mid_l < -0.4f && mid_l > -0.6f, "meio esquerda 46 -> %.2f", mid_l);
    CHECK(mid_r > 0.4f && mid_r < 0.6f, "meio direita 210 -> %.2f", mid_r);
    /* Simetria: sem vies p/ nenhum lado. */
    float sum = pad_axis_normalize(46, 1) + pad_axis_normalize(210, 1);
    CHECK(fabsf(sum) < 0.05f, "simetria esquerda+direita = %.3f", sum);
    /* ---- frente 26: D-Pad x analogico (pad_axis_merge_dpad) ---- */
    CHECK(pad_axis_merge_dpad(0.2f, 1, 0) == -1.0f,
          "D-Pad esq vence analogico fora do centro");
    CHECK(pad_axis_merge_dpad(-0.8f, 0, 1) == 1.0f,
          "D-Pad dir cancela analogico p/ esquerda");
    CHECK(pad_axis_merge_dpad(0.7f, 1, 1) == 0.0f,
          "esq+dir juntos se anulam (sem vies)");
    CHECK(pad_axis_merge_dpad(0.7f, 0, 0) == 0.7f,
          "sem D-Pad vale o analogico proporcional");
    CHECK(pad_axis_merge_dpad(0.0f, 0, 0) == 0.0f,
          "tudo neutro = 0");

    /* ---- frente 26: mapeamento da corrida (pad_map_race) ---- */
    PadMapRace m;
    m = pad_map_race(PADMAP_BTN_CIRCLE, 0, 0, 0, 0);
    CHECK(m.accel && !m.brake && !m.drift && !m.item_use,
          "Circle accelerates (DS A)");
    m = pad_map_race(PADMAP_BTN_SQUARE, 0, 0, 0, 0);
    CHECK(!m.brake && !m.accel, "Square = DS Y minimap (main toggles)");
    m = pad_map_race(PADMAP_BTN_CIRCLE | PADMAP_BTN_CROSS, 0, 0, 0, 0);
    CHECK(m.accel && m.brake, "Circle+Cross = brake (race.c decides)");
    m = pad_map_race(PADMAP_BTN_R1, 0, 0, 0, 0);
    CHECK(m.drift, "R1 hop/drift (DS R)");
    m = pad_map_race(PADMAP_BTN_R2, 0, 0, 0, 0);
    CHECK(m.drift && !m.balloon, "R2 drift, nao balao");
    m = pad_map_race(PADMAP_BTN_L1, 0, 0, 0, 0);
    CHECK(m.item_use && !m.balloon, "L1 item (DS L)");
    m = pad_map_race(PADMAP_BTN_CROSS, 0, 0, 0, 0);
    CHECK(m.brake && !m.accel && !m.item_use,
          "Cross brakes/reverses (DS B), not item");
    m = pad_map_race(0, 0, 0, 0, -1.0f);
    CHECK(m.accel && !m.brake, "right stick up accelerates");
    m = pad_map_race(0, 0, 0, 0, 1.0f);
    CHECK(m.brake && !m.accel, "right stick down reverses");
    m = pad_map_race(PADMAP_BTN_L2, 0, 0, 0, 0);
    CHECK(m.balloon && !m.item_use && !m.drift,
          "L2 so enche balao (DS SELECT/mic)");
    m = pad_map_race(PADMAP_BTN_L2 | PADMAP_BTN_R2, 0, 0, 0, 0);
    CHECK(m.balloon && m.drift,
          "encher balao drifando nao alterna diag (L3+R3)");
    m = pad_map_race(PADMAP_BTN_TRIANGLE, 0, 0, 0, 0);
    CHECK(m.look_back && !m.item_use, "Triangle look back (DS X)");
    m = pad_map_race(PADMAP_BTN_R3, 0, 0, 0, 0);
    CHECK(m.look_back, "R3 olhar p/ tras");
    m = pad_map_race(PADMAP_BTN_SELECT | PADMAP_BTN_START, 0, 0, 0, 0);
    CHECK(!m.accel && !m.brake && !m.drift && !m.item_use &&
          !m.balloon && !m.look_back,
          "SELECT/START fora do mapa de corrida (main: mapa/pausa)");
    /* Direcao: sinal e borda do snaking */
    m = pad_map_race(0, -1.0f, 0, 0, 0);
    CHECK(m.steer == 1.0f && m.steer_pressed == 1,
          "esquerda total: steer +1 e borda +1");
    m = pad_map_race(0, 1.0f, 0, -1.0f, 0);
    CHECK(m.steer == -1.0f && m.steer_pressed == -1,
          "virada p/ direita: borda -1 (toque alternado)");
    m = pad_map_race(0, 1.0f, 0, 1.0f, 0);
    CHECK(m.steer_pressed == 0, "segurar direcao nao repete borda");
    m = pad_map_race(0, 0.4f, 0, 0, 0);
    CHECK(m.steer_pressed == 0 && m.steer < 0,
          "analogico parcial gira sem contar toque de carga");
    /* Tilt/arremesso pelo ly mesclado */
    m = pad_map_race(0, 0, -1.0f, 0, 0);
    CHECK(m.tilt == 1, "cima: arremesso p/ frente / tilt +1");
    m = pad_map_race(0, 0, 1.0f, 0, 0);
    CHECK(m.tilt == -1, "baixo: soltar atras / tilt -1");
    m = pad_map_race(0, 0, 0, 0, 0);
    CHECK(m.tilt == 0, "neutro: casco frente, banana atras (race.c)");

    printf(fails ? "RESULTADO: %d FALHAS\n" : "RESULTADO: TUDO OK\n", fails);
    return fails ? 1 : 0;
}
