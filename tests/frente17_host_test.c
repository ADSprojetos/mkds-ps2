/* frente17_host_test.c - vento de velocidade + estrela
 * arco-iris (frente 17): roleta/variante, duracao/invencivel/
 * flip da estrela, ciclo de cor, gatilho e teto do vento.
 * gcc -Wall -Wextra -Itests/shim -Iinclude \
 *     tests/frente17_host_test.c src/items.c src/fase6.c \
 *     src/drift_fx.c -lm -o /tmp/frente17_host_test && \
 *     /tmp/frente17_host_test */
#include <stdio.h>
#include <string.h>
#include "items.h"
#include "drift_fx.h"

static int fails;
#define CHECK(c) do { if (!(c)) { \
    printf("FALHA %d: %s\n", __LINE__, #c); fails++; } } while (0)

static ItemWorldView world8(void)
{
    ItemWorldView w;
    memset(&w, 0, sizeof w);
    w.active_karts = 8;
    for (int i = 0; i < 8; i++) {
        w.pos[i][0] = i * 20 * 4096; /* longe um do outro */
        w.position[i] = i + 1;
    }
    return w;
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
    /* ---- roleta: estrela so de 5o p/ tras (GP humano), peso
     * exato da tabela; variante c triplica, b divide por 4 ---- */
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 1, ITEM_STAR) == 0);
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 4, ITEM_STAR) == 0);
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 5, ITEM_STAR) == 10);
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 6, ITEM_STAR) == 25);
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 7, ITEM_STAR) == 40);
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 8, ITEM_STAR) == 25);
    {
        /* frequencia empirica em 7o: variante a ~40/200=20%,
         * c bem mais, b bem menos (mesma seed, so variante) */
        int got[3] = {0, 0, 0};
        for (int v = 0; v < 3; v++) {
            ItemsState st;
            items_init(&st, 12345u, 0);
            st.thunder_block = st.spiny_block = st.blooper_block = 0;
            ItemPickCtx ctx;
            memset(&ctx, 0, sizeof ctx);
            ctx.table = ITEM_TABLE_GP;
            ctx.rank = 7;
            ctx.kart_variant = v;
            for (int i = 0; i < 4000; i++)
                if (items_pick(&st, &ctx) == ITEM_STAR) got[v]++;
        }
        printf("estrela em 7o/4000: var a=%d b=%d c=%d\n",
               got[0], got[1], got[2]);
        CHECK(got[0] > 600 && got[0] < 1000);   /* ~800 */
        CHECK(got[1] < got[0] / 2);             /* /4: 20%->8% */
        /* x3 no peso, mas o total tambem cresce (todo indice
         * >=9 triplica): 40/200=20% -> 120/400=30% */
        CHECK(got[2] > got[0] * 5 / 4);
    }

    /* ---- estrela: ativa 451 frames, invencivel, flip em quem
     * encosta, hit de item nao pega nela ---- */
    {
        ItemsState st;
        ItemWorldView w = world8();
        items_init(&st, 999u, 0);
        st.karts[0].held = ITEM_STAR;
        st.karts[0].held_count = 1;
        int ev = items_use(&st, 0, 1, &w);
        CHECK(ev & ITEM_EV_STAR);
        CHECK(st.karts[0].star_timer == 451);
        CHECK(st.karts[0].held == ITEM_NONE);
        CHECK(items_invincible(&st, 0));
        /* kart 1 encosta no 0 (estrela): flip 75 nele */
        w.pos[1][0] = w.pos[0][0] + 4096; /* 1,0 unid. */
        items_step(&st, &w);
        CHECK(st.karts[1].spin_timer > 0);
        CHECK(st.karts[0].spin_timer == 0);
        /* casco do kart 2 no kart 0: bloqueado, sem spin */
        w.pos[1][0] = 20 * 4096;
        st.karts[1].spin_timer = 0;
        st.karts[2].held = ITEM_GREEN_SHELL;
        st.karts[2].held_count = 1;
        w.yaw[2] = 0; /* frente -Z... posicao manda: poe o 2
                         atras do 0 mirando nele via objeto */
        w.pos[2][0] = w.pos[0][0];
        w.pos[2][2] = w.pos[0][2] + 3 * 4096;
        /* yaw p/ frente = -Z: casco anda -Z, rumo ao kart 0 */
        items_use(&st, 2, 1, &w);
        int blocked = 0;
        for (int f = 0; f < 60; f++) {
            int e = items_step(&st, &w);
            if (e & ITEM_EV_SHIELD_BLOCK) blocked = 1;
            if (st.karts[0].spin_timer > 0) break;
        }
        CHECK(blocked);
        CHECK(st.karts[0].spin_timer == 0);
        /* duracao total: 451 frames desde o uso (1 ja passou
         * no encostao + 60 do casco = 61; faltam 390) */
        int frames = 61;
        while (st.karts[0].star_timer > 0 && frames < 600) {
            items_step(&st, &w);
            frames++;
        }
        printf("estrela durou %d frames (esperado 451)\n", frames);
        CHECK(frames == 451);
        CHECK(!items_invincible(&st, 0));
    }

    /* ---- cor arco-iris: 8 cores na ordem do original, troca
     * a cada 3 frames, volta ao inicio em 24 ---- */
    {
        unsigned char rgb[3], prev[3];
        drift_fx_star_tint(0, rgb);
        CHECK(rgb[0] == 255 && rgb[1] == 24 && rgb[2] == 24);
        drift_fx_star_tint(2, rgb);   /* ainda vermelho */
        CHECK(rgb[0] == 255 && rgb[1] == 24);
        drift_fx_star_tint(3, rgb);   /* laranja */
        CHECK(rgb[0] == 255 && rgb[1] == 140 && rgb[2] == 24);
        drift_fx_star_tint(6, rgb);   /* amarelo */
        CHECK(rgb[0] == 255 && rgb[1] == 255);
        drift_fx_star_tint(9, rgb);   /* verde */
        CHECK(rgb[0] == 24 && rgb[1] == 255 && rgb[2] == 24);
        drift_fx_star_tint(12, rgb);  /* ciano */
        CHECK(rgb[1] == 255 && rgb[2] == 255);
        drift_fx_star_tint(15, rgb);  /* azul-claro */
        CHECK(rgb[1] == 140 && rgb[2] == 255);
        drift_fx_star_tint(18, rgb);  /* azul */
        CHECK(rgb[0] == 24 && rgb[1] == 24 && rgb[2] == 255);
        drift_fx_star_tint(21, rgb);  /* magenta */
        CHECK(rgb[0] == 255 && rgb[1] == 24 && rgb[2] == 255);
        drift_fx_star_tint(24, rgb);  /* ciclo fecha */
        CHECK(rgb[0] == 255 && rgb[1] == 24 && rgb[2] == 24);
        /* toda cor tem canal dominante 255 e nenhum neutro */
        for (unsigned f = 0; f < 24; f += 3) {
            drift_fx_star_tint(f, rgb);
            CHECK(rgb[0] == 255 || rgb[1] == 255 || rgb[2] == 255);
            if (f) CHECK(memcmp(rgb, prev, 3) != 0);
            memcpy(prev, rgb, 3);
        }
        /* brilho da particula: 8 cores pastel do original */
        DriftFxParticle p;
        memset(&p, 0, sizeof p);
        p.stage = DRIFT_FX_STAR;
        p.life = p.max_life = 10;
        unsigned char rgba[4];
        p.variant = 0;
        drift_fx_color(&p, rgba);
        CHECK(rgba[0] == 255 && rgba[1] == 107 && rgba[2] == 107);
        p.variant = 4 << 5;           /* ciano */
        drift_fx_color(&p, rgba);
        CHECK(rgba[0] == 107 && rgba[1] == 255 && rgba[2] == 255);
        CHECK(rgba[3] == 128);
    }

    /* ---- vento: so em boost/drift rapido/estrela/vacuo ---- */
    CHECK(drift_fx_wind_wanted(0, 0, 0.47f, 0, 0) == 0);
    CHECK(drift_fx_wind_wanted(0, 1, 0.20f, 0, 0) == 0);
    CHECK(drift_fx_wind_wanted(0, 1, 0.36f, 0, 0) == 1);
    CHECK(drift_fx_wind_wanted(0, 1, 0.47f, 0, 0) == 1);
    CHECK(drift_fx_wind_wanted(1, 0, 0.10f, 0, 0) == 2);
    CHECK(drift_fx_wind_wanted(0, 0, 0.47f, 1, 0) == 2);
    CHECK(drift_fx_wind_wanted(0, 0, 0.47f, 0, 1) == 1);
    CHECK(drift_fx_wind_wanted(0, 0, 0.47f, 0, 2) == 2);

    /* emissao: jogador nivel2 = 2 linhas, nivel1 = 1, bot
     * perto nivel2 = 1, sem vento = 0; teto do pool no pior
     * caso (8 karts tudo ligado) */
    {
        DriftFx fx;
        DriftFxEmitter em[8];
        memset(em, 0, sizeof em);
        for (int i = 0; i < 8; i++) {
            em[i].pos[1] = em[i].ground_y = 0.0f;
            em[i].speed = 0.6f;
            em[i].dist2 = i == 0 ? 0.0f : 100.0f;
        }
        em[0].is_player = 1;
        drift_fx_reset(&fx);
        em[0].wind = 2;
        drift_fx_tick(&fx, em, 1);
        CHECK(count_stage(&fx, DRIFT_FX_WIND) == 2);
        drift_fx_reset(&fx);
        em[0].wind = 1;
        drift_fx_tick(&fx, em, 1);
        CHECK(count_stage(&fx, DRIFT_FX_WIND) == 1);
        drift_fx_reset(&fx);
        em[0].wind = 0;
        drift_fx_tick(&fx, em, 8);
        CHECK(count_stage(&fx, DRIFT_FX_WIND) == 0);
        /* pior caso: todos drift laranja + vento2 + estrela +
         * contato + poeira, 600 ticks: pool <= 96 e emissao
         * por tick par <= 9 + drift (2 + 3 bots) */
        drift_fx_reset(&fx);
        int peak = 0;
        unsigned max_emit = 0;
        for (int t = 0; t < 600; t++) {
            for (int i = 0; i < 8; i++) {
                em[i].drifting = 1;
                em[i].charge = 4;
                em[i].wind = 2;
                em[i].star = 1;
                em[i].contact = 1;
                em[i].dust_kind = 1;
                em[i].pos[0] = i * 3.0f;
            }
            unsigned before = fx.emitted;
            drift_fx_tick(&fx, em, 8);
            unsigned d = fx.emitted - before;
            if (d > max_emit) max_emit = d;
            int alive = 0;
            for (int i = 0; i < DRIFT_FX_POOL; i++)
                if (fx.pool[i].life) alive++;
            if (alive > peak) peak = alive;
        }
        printf("pior caso vento+estrela: pico %d/%d, max "
               "emissao/tick %u\n", peak, DRIFT_FX_POOL, max_emit);
        CHECK(peak <= DRIFT_FX_POOL);
        CHECK(max_emit <= 14); /* 5 drift + 9 orcamento */
        CHECK(count_stage(&fx, DRIFT_FX_WIND) > 0);
        CHECK(count_stage(&fx, DRIFT_FX_STAR) > 0);
    }

    printf(fails ? "frente17: %d FALHAS\n" : "frente17: OK\n",
           fails);
    return fails != 0;
}
