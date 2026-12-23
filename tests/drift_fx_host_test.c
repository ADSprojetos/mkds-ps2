/* drift_fx_host_test.c - pool/estagios das faiscas de drift
 * (modulo puro).
 * gcc -Wall -Wextra -Iinclude tests/drift_fx_host_test.c \
 *     src/drift_fx.c -lm -o /tmp/drift_fx_host_test && \
 *     /tmp/drift_fx_host_test */
#include <stdio.h>
#include <string.h>
#include "drift_fx.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHA %d: %s\n", __LINE__, #c); fails++; } } while (0)

static DriftFxEmitter emitter(int is_player, int drifting, int charge,
                              int boosting, float dist2)
{
    DriftFxEmitter e;
    memset(&e, 0, sizeof e);
    e.pos[1] = 0.0f;
    e.ground_y = 0.0f;
    e.yaw = 0.0f; /* frente = -Z; rodas atras em +Z */
    e.is_player = is_player;
    e.drifting = drifting;
    e.charge = charge;
    e.boosting = boosting;
    e.dist2 = dist2;
    return e;
}

static int count_stage(const DriftFx *fx, int stage)
{
    int n = 0;
    for (int i = 0; i < DRIFT_FX_POOL; i++)
        if (fx->pool[i].life && fx->pool[i].stage == stage) n++;
    return n;
}

int main(void)
{
    /* Estagios: cinza 0..1, azul 2..3, laranja 4, chama no MT. */
    CHECK(drift_fx_stage(0, 0, 0) == DRIFT_FX_NONE);
    CHECK(drift_fx_stage(0, 4, 0) == DRIFT_FX_NONE);
    CHECK(drift_fx_stage(1, 0, 0) == DRIFT_FX_SMOKE);
    CHECK(drift_fx_stage(1, 1, 0) == DRIFT_FX_SMOKE);
    CHECK(drift_fx_stage(1, 2, 0) == DRIFT_FX_BLUE);
    CHECK(drift_fx_stage(1, 3, 0) == DRIFT_FX_BLUE);
    CHECK(drift_fx_stage(1, 4, 0) == DRIFT_FX_ORANGE);
    CHECK(drift_fx_stage(0, 0, 1) == DRIFT_FX_BOOST);
    CHECK(drift_fx_stage(1, 4, 1) == DRIFT_FX_BOOST);

    DriftFx fx;
    drift_fx_reset(&fx);
    CHECK(fx.alive == 0 && fx.emitted == 0);

    /* Jogador azul: emissao no tick par, 2 (uma por roda). */
    DriftFxEmitter em[1] = { emitter(1, 1, 2, 0, 0) };
    drift_fx_tick(&fx, em, 1);
    CHECK(fx.emitted == 2);
    CHECK(count_stage(&fx, DRIFT_FX_BLUE) == 2);
    /* Rodas traseiras: atras do kart (yaw 0 => +Z) e dos dois
     * lados (x com sinais opostos). */
    {
        float xs[2]; int n = 0;
        for (int i = 0; i < DRIFT_FX_POOL; i++)
            if (fx.pool[i].life) {
                CHECK(fx.pool[i].pos[2] > 1.0f);
                CHECK(fx.pool[i].pos[1] > 0.0f &&
                      fx.pool[i].pos[1] < 0.6f);
                if (n < 2) xs[n++] = fx.pool[i].pos[0];
            }
        CHECK(n == 2 && xs[0] * xs[1] < 0.0f);
    }
    drift_fx_tick(&fx, em, 1); /* tick impar: sem emissao */
    CHECK(fx.emitted == 2);

    /* Fumaca do jogador: 1 por emissao. */
    drift_fx_reset(&fx);
    em[0] = emitter(1, 1, 0, 0, 0);
    drift_fx_tick(&fx, em, 1);
    CHECK(fx.emitted == 1);
    CHECK(count_stage(&fx, DRIFT_FX_SMOKE) == 1);

    /* Transicao azul -> laranja: velhas ficam azuis, novas
     * nascem laranja. */
    drift_fx_reset(&fx);
    em[0] = emitter(1, 1, 3, 0, 0);
    for (int t = 0; t < 6; t++) drift_fx_tick(&fx, em, 1);
    int blue_before = count_stage(&fx, DRIFT_FX_BLUE);
    CHECK(blue_before > 0);
    em[0].charge = 4;
    for (int t = 0; t < 4; t++) drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_ORANGE) > 0);
    CHECK(count_stage(&fx, DRIFT_FX_BLUE) > 0); /* ainda vivas */

    /* Bot: fumaca nao emite; azul perto emite 1; longe nao. */
    drift_fx_reset(&fx);
    DriftFxEmitter bots[3] = {
        emitter(0, 1, 0, 0, 100.0f),                    /* fumaca */
        emitter(0, 1, 2, 0, 100.0f),                    /* azul perto */
        emitter(0, 1, 4, 0, 100.0f * 100.0f),           /* longe */
    };
    drift_fx_tick(&fx, bots, 3);
    CHECK(fx.emitted == 1);
    CHECK(count_stage(&fx, DRIFT_FX_BLUE) == 1);

    /* Teto de bots emissores por emissao. */
    drift_fx_reset(&fx);
    DriftFxEmitter many[8];
    for (int i = 0; i < 8; i++)
        many[i] = emitter(0, 1, 4, 0, 10.0f);
    drift_fx_tick(&fx, many, 8);
    CHECK(fx.emitted == (unsigned)DRIFT_FX_MAX_BOTS);

    /* No ar nao emite; sem drift/boost nao emite. */
    drift_fx_reset(&fx);
    em[0] = emitter(1, 1, 4, 0, 0);
    em[0].pos[1] = 3.0f;
    drift_fx_tick(&fx, em, 1);
    CHECK(fx.emitted == 0);
    em[0] = emitter(1, 0, 0, 0, 0);
    drift_fx_tick(&fx, em, 1);
    drift_fx_tick(&fx, em, 1);
    CHECK(fx.emitted == 0);

    /* Regime/pior caso: jogador + 7 bots laranja por 600 ticks
     * nunca passa do pool e fica bem abaixo dele. */
    drift_fx_reset(&fx);
    many[0] = emitter(1, 1, 4, 0, 0);
    for (int i = 1; i < 8; i++)
        many[i] = emitter(0, 1, 4, 0, 10.0f);
    int peak = 0;
    for (int t = 0; t < 600; t++) {
        drift_fx_tick(&fx, many, 8);
        int alive = 0;
        for (int i = 0; i < DRIFT_FX_POOL; i++)
            if (fx.pool[i].life) alive++;
        if (alive > peak) peak = alive;
        CHECK(alive <= DRIFT_FX_POOL);
    }
    printf("pico de vivas (jogador+7 bots): %d/%d\n", peak,
           DRIFT_FX_POOL);
    CHECK(peak > 10 && peak <= 64);

    /* Sem emissao, tudo morre em <= 30 ticks. */
    for (int t = 0; t < 30; t++) drift_fx_tick(&fx, NULL, 0);
    CHECK(count_stage(&fx, DRIFT_FX_ORANGE) == 0);
    CHECK(fx.alive == 0);

    /* Cores: azul tem B>R, laranja/chama R>B, fumaca neutra;
     * alpha cai com a vida e nunca passa de 128. */
    DriftFxParticle p;
    memset(&p, 0, sizeof p);
    unsigned char rgba[4], rgba2[4];
    p.max_life = 16; p.life = 16; p.variant = 0;
    p.stage = DRIFT_FX_BLUE;
    drift_fx_color(&p, rgba);
    CHECK(rgba[2] > rgba[0] && rgba[3] > 0 && rgba[3] <= 128);
    p.stage = DRIFT_FX_ORANGE;
    drift_fx_color(&p, rgba);
    CHECK(rgba[0] > rgba[2] && rgba[1] > rgba[2]);
    p.stage = DRIFT_FX_BOOST;
    drift_fx_color(&p, rgba);
    CHECK(rgba[0] >= rgba[1] && rgba[1] > rgba[2]);
    p.stage = DRIFT_FX_SMOKE;
    drift_fx_color(&p, rgba);
    CHECK(rgba[0] == rgba[1] && rgba[3] < 0x78);
    p.life = 4;
    drift_fx_color(&p, rgba2);
    CHECK(rgba2[3] < rgba[3]);

    /* Reset limpa tudo. */
    drift_fx_reset(&fx);
    CHECK(fx.alive == 0 && fx.emitted == 0 &&
          count_stage(&fx, DRIFT_FX_BLUE) == 0);

    printf(fails ? "drift_fx_host_test: %d falhas\n"
                 : "drift_fx_host_test OK\n", fails);
    return fails ? 1 : 0;
}
