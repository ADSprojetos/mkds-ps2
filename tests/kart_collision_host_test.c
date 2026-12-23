/* kart_collision_host_test.c - colisao kart-kart (frente 2):
 * separacao posicional, push lateral por peso (ApplyKartPush da
 * decompilacao), anti-tunel, aglomerado de 3, parede, estrela.
 * Sintetico e deterministico, sem assets/ROM: testa o nucleo puro
 * include/kart_collision.h que o race.c usa p/ todos os pares.
 * Pesos reais do asset (kart Standard 2048 + personagem):
 * leve = char8 (819) total 0,70; pesado = char3 (3276) total 1,30.
 * gcc -Wall -Wextra -Iinclude tests/kart_collision_host_test.c \
 *     -lm -o /tmp/kart_collision_host_test */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "kart_collision.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static KartCollBody body(float x, float z, float weight)
{
    KartCollBody b;
    memset(&b, 0, sizeof(b));
    b.x = b.prev_x = x; b.z = b.prev_z = z;
    b.fwd_x = 1.0f; /* frente +X */
    b.radius = 0.5f;
    b.weight = weight;
    b.flags = KC_F_ACTIVE;
    return b;
}
static float dist(const KartCollBody *a, const KartCollBody *b)
{
    float dx = b->x - a->x, dz = b->z - a->z;
    return sqrtf(dx * dx + dz * dz);
}
static int finite_body(const KartCollBody *b)
{
    return isfinite(b->x) && isfinite(b->z) &&
           isfinite(b->shift_x) && isfinite(b->hit_vx);
}
/* 1 frame: guarda prev, integra velocidade propria, colide, aplica
 * shift; hit vira velocidade extra com decay 0,93 (fila hit_vel). */
static void sim_frame(KartCollBody *b, int n, float *extra_vx,
                      float *extra_vz)
{
    for (int i = 0; i < n; i++) {
        b[i].prev_x = b[i].x; b[i].prev_z = b[i].z;
        b[i].x += b[i].vx + extra_vx[i];
        b[i].z += b[i].vz + extra_vz[i];
    }
    kart_collision_step(b, n);
    for (int i = 0; i < n; i++) {
        b[i].x += b[i].shift_x; b[i].z += b[i].shift_z;
        extra_vx[i] = (extra_vx[i] + b[i].hit_vx) * 0.93f;
        extra_vz[i] = (extra_vz[i] + b[i].hit_vz) * 0.93f;
    }
}

static void test_parados_sobrepostos(void)
{
    KartCollBody b[2] = { body(0, 0, 1.0f), body(0.6f, 0, 1.0f) };
    float ex[2] = {0, 0}, ez[2] = {0, 0}, last_x = 0;
    for (int f = 0; f < 60; f++) {
        sim_frame(b, 2, ex, ez);
        if (f == 50) last_x = b[0].x;
    }
    printf("parados: dist final %.4f (rr=1,0) hit=%.4f\n",
           dist(&b[0], &b[1]), fabsf(b[0].hit_vx) + fabsf(b[1].hit_vx));
    CHECK(dist(&b[0], &b[1]) >= 0.999f, "separacao >= soma raios");
    CHECK(finite_body(&b[0]) && finite_body(&b[1]), "sem NaN");
    CHECK(fabsf(b[0].x - last_x) < 0.0001f, "sem jitter apos separar");
    CHECK(b[0].hit_vx == 0 && b[1].hit_vx == 0,
          "parado nao recebe impulso lateral");
}

static void test_aproximacao(void)
{
    /* rapido atras, levemente deslocado, alcanca o lento: nao
     * atravessa e empurra o da frente p/ o lado */
    KartCollBody b[2] = { body(-3, 0, 1.0f), body(0, 0.35f, 1.0f) };
    b[0].vx = 0.45f; b[0].speed_ratio = 1.0f;
    b[1].vx = 0.20f; b[1].speed_ratio = 0.45f;
    float ex[2] = {0, 0}, ez[2] = {0, 0}, min_d = 99;
    for (int f = 0; f < 120; f++) {
        sim_frame(b, 2, ex, ez);
        float d = dist(&b[0], &b[1]);
        if (d < min_d) min_d = d;
        CHECK(finite_body(&b[0]) && finite_body(&b[1]), "sem NaN f=%d", f);
    }
    printf("aproximacao: dist minima pos-colisao %.4f, lento "
           "deslocado z=%.3f\n", min_d, b[1].z - 0.35f);
    CHECK(min_d >= 0.95f, "nunca fica sobreposto (min %.3f)", min_d);
    CHECK(b[1].z > 0.45f, "lento empurrado p/ o lado (z=%.3f)", b[1].z);
}

static void test_tres_aglomerados(void)
{
    KartCollBody b[3] = { body(0, 0, 0.7f), body(0.1f, 0.05f, 1.3f),
                          body(-0.05f, 0.1f, 1.0f) };
    float ex[3] = {0, 0, 0}, ez[3] = {0, 0, 0}, snap[3];
    for (int f = 0; f < 180; f++) {
        sim_frame(b, 3, ex, ez);
        if (f == 170)
            for (int i = 0; i < 3; i++) snap[i] = b[i].x + b[i].z;
    }
    float d01 = dist(&b[0], &b[1]), d02 = dist(&b[0], &b[2]),
          d12 = dist(&b[1], &b[2]);
    printf("aglomerado 3: distancias %.3f %.3f %.3f (rr=1,0)\n",
           d01, d02, d12);
    CHECK(d01 >= 0.99f && d02 >= 0.99f && d12 >= 0.99f,
          "todos os pares separados");
    for (int i = 0; i < 3; i++) {
        CHECK(finite_body(&b[i]), "sem NaN kart %d", i);
        CHECK(fabsf(b[i].x + b[i].z - snap[i]) < 0.001f,
              "sem jitter kart %d", i);
    }
}

/* Um empurrao lateral: quem empurra vem rapido por tras/lado,
 * empurrado parado de frente p/ +X. Retorna hit e deslocamento
 * total do empurrado integrando o hit com decay 0,93 por 120f. */
static void empurrao(float w_push, float w_pushed, int extra_flags,
                     float *hit_out, float *desloc_out)
{
    KartCollBody b[2] = { body(-0.8f, 0, w_push), body(0, 0.55f, w_pushed) };
    b[0].vx = 0.45f; b[0].speed_ratio = 1.0f;
    b[0].flags |= extra_flags & KC_F_KINOKO;
    b[1].flags |= extra_flags & KC_F_SHRINK;
    kart_collision_step(b, 2);
    float hx = b[1].hit_vx, hz = b[1].hit_vz;
    *hit_out = sqrtf(hx * hx + hz * hz);
    float x = 0, z = 0, vx = hx, vz = hz;
    for (int f = 0; f < 120; f++) {
        x += vx; z += vz; vx *= 0.93f; vz *= 0.93f;
    }
    *desloc_out = sqrtf(x * x + z * z);
}

static void test_assimetria_peso(void)
{
    float hit_pl, desl_pl, hit_lp, desl_lp;
    empurrao(1.30f, 0.70f, 0, &hit_pl, &desl_pl); /* pesado -> leve */
    empurrao(0.70f, 1.30f, 0, &hit_lp, &desl_lp); /* leve -> pesado */
    printf("pesado(1,30)->leve(0,70): hit %.4f modelo/frame, "
           "deslocamento %.3f\n", hit_pl, desl_pl);
    printf("leve(0,70)->pesado(1,30): hit %.4f modelo/frame, "
           "deslocamento %.3f\n", hit_lp, desl_lp);
    printf("razao de assimetria: %.2fx\n", hit_pl / hit_lp);
    CHECK(hit_pl > 3.0f * hit_lp,
          "pesado empurra leve muito mais longe (%.4f vs %.4f)",
          hit_pl, hit_lp);
    CHECK(desl_pl > 3.0f * desl_lp, "deslocamento assimetrico");
    CHECK(hit_pl <= KC_MAX_HIT && hit_lp <= KC_MAX_HIT,
          "impulso dentro do teto anti-lancamento");

    float hit_kin, desl_kin, hit_shr, desl_shr;
    empurrao(1.0f, 1.0f, KC_F_KINOKO, &hit_kin, &desl_kin);
    empurrao(1.0f, 1.0f, KC_F_SHRINK, &hit_shr, &desl_shr);
    printf("cogumelo empurrando: hit %.4f; empurrado encolhido: "
           "hit %.4f (teto %.2f)\n", hit_kin, hit_shr, KC_MAX_HIT);
    CHECK(hit_kin > hit_lp, "cogumelo dobra peso de quem empurra");
    CHECK(hit_shr <= KC_MAX_HIT + 0.0001f,
          "encolhido nao e' lancado (hit %.4f)", hit_shr);
}

static void test_frontal_sem_atravessar(void)
{
    KartCollBody b[2] = { body(-0.4f, 0, 1.0f), body(0.4f, 0, 1.0f) };
    b[0].vx = 0.6f; b[0].speed_ratio = 1.0f;
    b[1].vx = -0.6f; b[1].speed_ratio = 1.0f;
    b[1].fwd_x = -1.0f;
    float ex[2] = {0, 0}, ez[2] = {0, 0};
    for (int f = 0; f < 30; f++) {
        sim_frame(b, 2, ex, ez);
        CHECK(b[0].x < b[1].x, "ordem preservada f=%d (%.2f<%.2f)",
              f, b[0].x, b[1].x);
        CHECK(finite_body(&b[0]) && finite_body(&b[1]), "sem NaN");
    }
    printf("frontal: dist final %.3f, sem atravessar\n",
           dist(&b[0], &b[1]));
    CHECK(dist(&b[0], &b[1]) >= 0.99f, "separados de frente");
}

static void test_parede_estrela_inativo_altura(void)
{
    /* A encostado na parede (normal +X), B sobreposto empurrando
     * A p/ -X: A nao entra na parede, B absorve a separacao */
    KartCollBody b[2] = { body(0, 0, 1.0f), body(0.6f, 0, 1.0f) };
    b[0].flags |= KC_F_WALL; b[0].wall_nx = 1.0f;
    kart_collision_step(b, 2);
    printf("parede: shift A=%.3f B=%.3f\n", b[0].shift_x, b[1].shift_x);
    CHECK(b[0].shift_x >= -0.001f, "nao empurra p/ dentro da parede");
    CHECK(b[1].shift_x > 0.35f, "outro absorve separacao");

    /* estrela separa sem impulso lateral (flip e' do items.c) */
    KartCollBody s[2] = { body(0, 0, 1.0f), body(0.6f, 0.2f, 1.0f) };
    s[0].flags |= KC_F_STAR; s[0].vx = 0.5f; s[0].speed_ratio = 1.0f;
    kart_collision_step(s, 2);
    s[0].x += s[0].shift_x; s[0].z += s[0].shift_z;
    s[1].x += s[1].shift_x; s[1].z += s[1].shift_z;
    CHECK(dist(&s[0], &s[1]) >= 0.99f, "estrela nao atravessa");
    CHECK(s[1].hit_vx == 0 && s[1].hit_vz == 0,
          "estrela sem impulso lateral");

    /* inativo (respawn) e kart bem acima: sem interacao */
    KartCollBody t[2] = { body(0, 0, 1.0f), body(0.3f, 0, 1.0f) };
    t[1].flags = 0;
    kart_collision_step(t, 2);
    CHECK(t[0].shift_x == 0 && t[1].shift_x == 0, "inativo nao colide");
    t[1].flags = KC_F_ACTIVE; t[1].y = 1.5f;
    kart_collision_step(t, 2);
    CHECK(t[0].shift_x == 0 && t[1].shift_x == 0,
          "passa por cima sem colidir");
}

int main(void)
{
    test_parados_sobrepostos();
    test_aproximacao();
    test_tres_aglomerados();
    test_assimetria_peso();
    test_frontal_sem_atravessar();
    test_parede_estrela_inativo_altura();
    printf("%s: %d checks, %d falhas\n",
           fails ? "FALHOU" : "OK", checks, fails);
    return fails ? 1 : 0;
}
