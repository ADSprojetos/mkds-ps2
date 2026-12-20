/* pad_host_test.c - analogico neutro = direcao zero (fase 3.3).
 * Feedback do Rhuan: "o analogico desligado fica puxando pra
 * esquerda". Com o analogico desligado os bytes vem 0 no PCSX2;
 * isso TEM que virar 0, nao -1.
 * gcc -Wall -Wextra -Iinclude tests/pad_host_test.c -lm -o /tmp/pad_host_test */
#include <stdio.h>
#include <math.h>
#include "pad_axis.h"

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
    printf(fails ? "RESULTADO: %d FALHAS\n" : "RESULTADO: TUDO OK\n", fails);
    return fails ? 1 : 0;
}
