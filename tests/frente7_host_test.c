/* frente7_host_test.c - slipstream (slipstream.h) + particulas
 * de corrida (drift_fx estendido), modulos puros.
 * gcc -Wall -Wextra -Iinclude tests/frente7_host_test.c \
 *     src/drift_fx.c -lm -o /tmp/frente7_host_test && \
 *     /tmp/frente7_host_test */
#include <stdio.h>
#include <string.h>
#include "drift_fx.h"
#include "slipstream.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FALHA %d: %s\n", __LINE__, #c); fails++; } } while (0)

/* ---------- slipstream ---------- */
/* 2 karts em fila reta rumo a -Z: lider em z=-dist, perseguidor
 * na origem; velocidades acima dos limiares do original. */
static void fila(SlipKart k[2], float dist, float lateral)
{
    memset(k, 0, sizeof(SlipKart) * 2);
    for (int i = 0; i < 2; i++) {
        k[i].active = 1;
        k[i].fwd_z = -1.0f;
        k[i].vel_len_x = 0x6000; /* > 0x4000 e >= 0x2000 */
    }
    k[1].x = lateral;
    k[1].z = -dist;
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
    SlipState st[2];
    SlipKart k[2];

    /* Atras alinhado e perto (3,0 < 3,75): acumula nas checagens
     * (kart 0 checa em frame%8==0) e dispara na 16a checagem:
     * frames 8,16,...,128 => boost no frame 128 (~2,1 s). */
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 0.0f);
    int boost_frame = -1;
    for (unsigned f = 1; f <= 200; f++) {
        slipstream_step(st, k, 2, f);
        if (f == 64) { /* 8 checagens: acumulando, fator subiu */
            CHECK(st[0].building && st[0].count == 8);
            CHECK(slip_factor(&st[0]) > SLIP_FACTOR_ONE);
            CHECK(slip_factor(&st[0]) <= SLIP_FACTOR_BUILD_MAX);
        }
        if (st[0].boost_frames > 0 && boost_frame < 0)
            boost_frame = (int)f;
    }
    printf("slipstream: boost no frame %d (esperado 128)\n",
           boost_frame);
    CHECK(boost_frame == 128);
    CHECK(slip_factor(&st[0]) == SLIP_FACTOR_BOOST ||
          st[0].boost_frames == 0); /* pode ter expirado no fim */

    /* Duracao do boost: ~180 frames de fator 1,30, depois 1,0. */
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 0.0f);
    int boost_frames_seen = 0;
    for (unsigned f = 1; f <= 400; f++) {
        slipstream_step(st, k, 2, f);
        if (st[0].boost_frames > 0) {
            boost_frames_seen++;
            CHECK(slip_factor(&st[0]) == SLIP_FACTOR_BOOST);
            k[1].z = -30.0f; /* lider some: boost nao cancela */
        }
    }
    printf("slipstream: boost durou %d frames\n", boost_frames_seen);
    CHECK(boost_frames_seen >= 178 && boost_frames_seen <= 182);
    CHECK(slip_factor(&st[0]) == SLIP_FACTOR_ONE);

    /* Fora do cone (lateral 3,0 a 3,0 a frente = 45 graus):
     * nunca acumula. */
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 3.0f);
    for (unsigned f = 1; f <= 200; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].count == 0 && !st[0].building &&
          st[0].boost_frames == 0);
    CHECK(slip_factor(&st[0]) == SLIP_FACTOR_ONE);

    /* Longe demais p/ acumular (> 7,75): nada. */
    memset(st, 0, sizeof st);
    fila(k, 12.0f, 0.0f);
    for (unsigned f = 1; f <= 200; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].count == 0 && st[0].boost_frames == 0);

    /* No cone mas fora do alcance do boost (5,0): acumula e o
     * fator sobe ate 1,20, sem disparar; ao fechar p/ 3,0
     * dispara na checagem seguinte (contagem ja > 15). */
    memset(st, 0, sizeof st);
    fila(k, 5.0f, 0.0f);
    for (unsigned f = 1; f <= 240; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].building && st[0].count > 15);
    CHECK(st[0].boost_frames == 0);
    CHECK(slip_factor(&st[0]) == SLIP_FACTOR_BUILD_MAX);
    k[1].z = -3.0f;
    int fired = 0;
    for (unsigned f = 241; f <= 256; f++) {
        slipstream_step(st, k, 2, f);
        if (st[0].boost_frames > 0) fired = 1;
    }
    CHECK(fired);

    /* Reset ao sair do cone: contagem e fator zeram na checagem. */
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 0.0f);
    for (unsigned f = 1; f <= 64; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].count == 8 && st[0].building);
    k[1].x = 6.0f; /* sai do cone */
    for (unsigned f = 65; f <= 80; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].count == 0 && !st[0].building);
    CHECK(slip_factor(&st[0]) == SLIP_FACTOR_ONE);

    /* Velocidades abaixo do limiar nao acumulam (propria lenta;
     * lider lento). Bullet (no_build) nao acumula. */
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 0.0f);
    k[0].vel_len_x = 0x4000; /* precisa ser > 0x4000 */
    for (unsigned f = 1; f <= 200; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].count == 0);
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 0.0f);
    k[1].vel_len_x = 0x1fff;
    for (unsigned f = 1; f <= 200; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].count == 0);
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 0.0f);
    k[0].no_build = 1;
    for (unsigned f = 1; f <= 200; f++) slipstream_step(st, k, 2, f);
    CHECK(st[0].count == 0 && st[0].boost_frames == 0);

    /* Bot tambem acumula/dispara (kart 1 atras do kart 0):
     * checagem do kart 1 em frame%8==1. */
    memset(st, 0, sizeof st);
    fila(k, 3.0f, 0.0f);
    k[0].z = -3.0f; k[1].z = 0.0f; /* inverte: 1 atras de 0 */
    boost_frame = -1;
    for (unsigned f = 1; f <= 200; f++) {
        slipstream_step(st, k, 2, f);
        if (st[1].boost_frames > 0 && boost_frame < 0)
            boost_frame = (int)f;
    }
    printf("slipstream bot: boost no frame %d\n", boost_frame);
    CHECK(boost_frame > 120 && boost_frame <= 136);

    /* ---------- particulas frente 7 ---------- */
    /* Linhas de superficie do original. */
    CHECK(drift_fx_surface_row(0, 0) == 0);  /* pista */
    CHECK(drift_fx_surface_row(2, 0) == 2);
    CHECK(drift_fx_surface_row(3, 4) == 6);
    CHECK(drift_fx_surface_row(5, 4) == 8);
    CHECK(drift_fx_surface_row(6, 1) == 5);
    CHECK(drift_fx_surface_row(10, 0) == 1); /* agua */
    CHECK(drift_fx_surface_row(17, 2) == 4);
    CHECK(drift_fx_surface_row(7, 0) == 0);  /* painel */
    CHECK(drift_fx_surface_row(99, 0) == 0);

    DriftFx fx;
    DriftFxEmitter em[8];
    memset(em, 0, sizeof em);
    for (int i = 0; i < 8; i++) {
        em[i].is_player = i == 0;
        em[i].dist2 = i == 0 ? 0.0f : 100.0f;
        em[i].speed = 0.4f;
    }

    /* Poeira offroad do jogador + respingo kind10. */
    drift_fx_reset(&fx);
    em[0].dust_kind = 2; em[0].dust_variant = 0;
    drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_DUST) == 1);
    drift_fx_reset(&fx);
    em[0].dust_kind = 10; em[0].dust_variant = 0;
    drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_SPLASH) == 1);
    em[0].dust_kind = 0;

    /* Chama de cogumelo (boosting sem drift) + vento do boost. */
    drift_fx_reset(&fx);
    em[0].boosting = 1; em[0].wind = 2;
    drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_BOOST) == 2);
    CHECK(count_stage(&fx, DRIFT_FX_WIND) == 2);
    em[0].boosting = 0; em[0].wind = 0;

    /* Estrela, spin, contato, escape (jogador). */
    drift_fx_reset(&fx);
    em[0].star = 1;
    drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_STAR) == 1);
    em[0].star = 0; em[0].spin = 1;
    drift_fx_tick(&fx, em, 1);
    drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_SPIN) >= 1);
    em[0].spin = 0; em[0].contact = 1;
    unsigned before = fx.emitted;
    drift_fx_tick(&fx, em, 1);
    drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_SPARK) >= 2);
    CHECK(fx.emitted > before);
    em[0].contact = 0; em[0].exhaust = 1; em[0].speed = 0.15f;
    before = fx.emitted;
    for (int t = 0; t < 16; t++) drift_fx_tick(&fx, em, 1);
    CHECK(count_stage(&fx, DRIFT_FX_EXHAUST) >= 1);
    CHECK(fx.emitted - before <= 3); /* esparso: ~1/8 ticks */
    em[0].exhaust = 0; em[0].speed = 0.4f;

    /* Bursts: caixa 10 cacos, teto 12, morrem sozinhos. */
    drift_fx_reset(&fx);
    float bp[3] = { 0.0f, 1.0f, -5.0f };
    drift_fx_burst(&fx, DRIFT_FX_SHARD, bp, 10, 0.16f);
    CHECK(count_stage(&fx, DRIFT_FX_SHARD) == 10);
    drift_fx_burst(&fx, DRIFT_FX_SHARD, bp, 99, 0.16f);
    CHECK(fx.emitted == 22); /* 10 + teto 12 */
    for (int t = 0; t < 40; t++) drift_fx_tick(&fx, NULL, 0);
    CHECK(count_stage(&fx, DRIFT_FX_SHARD) == 0);

    /* Orcamento global: pior caso continuo (jogador drift
     * laranja + poeira + vento + estrela; 7 bots idem perto)
     * nunca passa do pool de 96 e a emissao por tick par fica
     * no teto DRIFT_FX_EMIT_BUDGET. */
    drift_fx_reset(&fx);
    for (int i = 0; i < 8; i++) {
        em[i].drifting = 1; em[i].charge = 4;
        em[i].dust_kind = 2; em[i].dust_variant = 0;
        em[i].wind = 2; em[i].star = 1; em[i].contact = 1;
        em[i].speed = 0.4f; em[i].dist2 = i ? 100.0f : 0.0f;
    }
    int peak = 0;
    unsigned max_emit = 0;
    for (int t = 0; t < 600; t++) {
        unsigned e0 = fx.emitted;
        drift_fx_tick(&fx, em, 8);
        if (fx.emitted - e0 > max_emit) max_emit = fx.emitted - e0;
        int alive = 0;
        for (int i = 0; i < DRIFT_FX_POOL; i++)
            if (fx.pool[i].life) alive++;
        if (alive > peak) peak = alive;
        CHECK(alive <= DRIFT_FX_POOL);
    }
    printf("particulas pior caso: pico %d/%d vivas, max %u "
           "emissoes/tick\n", peak, DRIFT_FX_POOL, max_emit);
    CHECK(max_emit <= DRIFT_FX_EMIT_BUDGET);
    CHECK(peak <= DRIFT_FX_POOL);

    /* Cores novas: caco colorido, vento claro, alpha <= 128. */
    DriftFxParticle p;
    memset(&p, 0, sizeof p);
    unsigned char rgba[4];
    p.max_life = 16; p.life = 16;
    p.stage = DRIFT_FX_SHARD; p.variant = 0; /* vermelho */
    drift_fx_color(&p, rgba);
    CHECK(rgba[0] > rgba[2] && rgba[3] > 0 && rgba[3] <= 128);
    p.stage = DRIFT_FX_WIND; p.variant = 128;
    drift_fx_color(&p, rgba);
    CHECK(rgba[0] > 200 && rgba[3] <= 0x50);
    p.stage = DRIFT_FX_DUST; p.variant = 3 << 6; /* neve */
    drift_fx_color(&p, rgba);
    CHECK(rgba[0] > 220 && rgba[2] > 220);

    printf(fails ? "frente7_host_test: %d falhas\n"
                 : "frente7_host_test OK\n", fails);
    return fails ? 1 : 0;
}
