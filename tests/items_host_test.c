/* items_host_test.c - roleta/efeitos/bots no host (sem assets/ROM).
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/items_host_test.c \
 *     src/items.c src/fase6.c -lm -o /tmp/items_host_test && /tmp/items_host_test */
#include <stdio.h>
#include <string.h>
#include "items.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static ItemWorldView world8(void)
{
    ItemWorldView w;
    int i;
    memset(&w, 0, sizeof(w));
    w.active_karts = 8;
    for (i = 0; i < 8; i++) {
        w.pos[i][0] = i * 20 * 4096;    /* espalhados em X */
        w.position[i] = i + 1;
        w.yaw[i] = -6434;               /* frente +X (conv. race.h) */
    }
    return w;
}

static void test_tables(void)
{
    int t, cpu, rank, id, sum;
    /* Soma 200 por linha em todas as tabelas (ItemSlotList.dat). */
    for (t = 0; t < 4; t++)
        for (cpu = 0; cpu < 2; cpu++) {
            int rows = t >= 2 ? 3 : 8;
            for (rank = 1; rank <= rows; rank++) {
                sum = 0;
                for (id = 0; id < ITEM_COUNT; id++)
                    sum += item_table_weight((ItemTableKind)t, cpu, rank,
                                             (ItemId)id);
                CHECK(sum == 200, "tabela %d cpu %d rank %d soma %d",
                      t, cpu, rank, sum);
            }
        }
    /* Amostras conferidas contra o .dat da ROM europeia. */
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 1, ITEM_BANANA) == 90,
          "GP humano 1o: banana 90");
    CHECK(item_table_weight(ITEM_TABLE_GP, 0, 8, ITEM_GOLD_MUSHROOM) == 55,
          "GP humano 8o: dourado 55");
    CHECK(item_table_weight(ITEM_TABLE_GP, 1, 8, ITEM_LIGHTNING) == 25,
          "GP CPU 8o: raio 25");
    CHECK(item_table_weight(ITEM_TABLE_VS, 0, 1, ITEM_GREEN_SHELL) == 40,
          "VS humano 1o: verde 40");
    CHECK(item_table_weight(ITEM_TABLE_BALLOON, 0, 3, ITEM_RED_SHELL) == 80,
          "Balloon humano faixa3: vermelho 80");
    CHECK(item_table_weight(ITEM_TABLE_SHINE, 1, 1, ITEM_GREEN_SHELL) == 90,
          "Shine CPU faixa1: verde 90");
    CHECK(item_forced_weight(1, ITEM_BANANA) == 200, "forced 1 = banana");
    CHECK(item_forced_weight(4, ITEM_STAR) == 200, "forced 4 = estrela");
    /* Rank de Battle (formula do original). */
    CHECK(item_battle_rank_balloon(3) == 1 &&
          item_battle_rank_balloon(1) == 3 &&
          item_battle_rank_balloon(5) == 1, "rank balloon");
    CHECK(item_battle_rank_shine(10, 10) == 1 &&
          item_battle_rank_shine(0, 10) == 3, "rank shine");
    printf("Tabelas ok: somas 200, amostras do .dat, rank battle\n");
}

static void test_pick(void)
{
    ItemsState st;
    ItemPickCtx ctx;
    int i, seen[ITEM_COUNT];
    items_init(&st, 12345, 1);
    memset(&ctx, 0, sizeof(ctx));
    ctx.table = ITEM_TABLE_GP; ctx.rank = 1;
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < 4000; i++) seen[items_pick(&st, &ctx)]++;
    /* 1o lugar nunca pega raio/estrela/dourado/bullet. */
    CHECK(!seen[ITEM_LIGHTNING] && !seen[ITEM_STAR] &&
          !seen[ITEM_GOLD_MUSHROOM] && !seen[ITEM_BULLET_BILL],
          "1o sem itens fortes");
    CHECK(seen[ITEM_BANANA] > seen[ITEM_GREEN_SHELL],
          "banana e o mais comum em 1o (%d>%d)",
          seen[ITEM_BANANA], seen[ITEM_GREEN_SHELL]);
    /* Bloqueio inicial: 8o nao pega raio/espinhoso/blooper cedo. */
    ctx.rank = 8;
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < 4000; i++) seen[items_pick(&st, &ctx)]++;
    CHECK(!seen[ITEM_LIGHTNING] && !seen[ITEM_SPINY_SHELL],
          "bloqueio inicial segura raio/espinhoso");
    CHECK(seen[ITEM_GOLD_MUSHROOM] > 0 && seen[ITEM_BULLET_BILL] > 0,
          "8o pega dourado/bullet");
    /* Depois do bloqueio, raio volta. */
    st.thunder_block = 0;
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < 4000; i++) seen[items_pick(&st, &ctx)]++;
    CHECK(seen[ITEM_LIGHTNING] > 0, "raio volta apos bloqueio");
    /* Segurando triplo: so indices < 9. */
    ctx.rank = 5; ctx.held_is_triple = 1;
    for (i = 0; i < 2000; i++)
        CHECK(items_pick(&st, &ctx) < ITEM_GREEN_SHELL3,
              "triplo na mao limita o sorteio");
    /* Forced (missao). */
    memset(&ctx, 0, sizeof(ctx)); ctx.forced_row = 2;
    CHECK(items_pick(&st, &ctx) == ITEM_MUSHROOM, "forced 2 = cogumelo");
    printf("Pick ok: posicao, bloqueio, triplo, forced\n");
}

static void test_roulette(void)
{
    ItemsState st;
    ItemPickCtx ctx;
    ItemWorldView w = world8();
    ItemRouletteHud hud;
    int f, ev = 0, changes = 0;
    ItemId prev = ITEM_NONE;
    items_init(&st, 999, 0);
    memset(&ctx, 0, sizeof(ctx));
    ctx.table = ITEM_TABLE_GP; ctx.rank = 4;
    ev = items_box_touched(&st, 0, &ctx, 0);
    CHECK(ev & ITEM_EV_ROULETTE_START, "roleta comeca (som)");
    CHECK(items_box_touched(&st, 0, &ctx, 0) == 0,
          "segunda caixa recusada girando");
    /* Gira ate pousar: ~214 + 33 frames, icones trocam varias vezes,
     * resultado so entra na mao no fim. */
    for (f = 0; f < 400 && st.karts[0].roulette.state != ROULETTE_IDLE;
         f++) {
        items_roulette_hud(&st, 0, &hud);
        if (hud.running && hud.upper != prev && hud.upper != ITEM_NONE)
            changes++;
        prev = hud.upper;
        if (f == 100) {
            CHECK(hud.running && !hud.result_locked,
                  "frame 100 ainda girando");
            CHECK(st.karts[0].held == ITEM_NONE,
                  "item nao entra na mao girando");
        }
        ev = items_step(&st, &w);
    }
    CHECK(f > 240 && f < 260, "roleta normal ~247 frames (foi %d)", f);
    CHECK(changes >= 10, "icones passaram (%d trocas)", changes);
    CHECK(ev & (ITEM_EV_ROULETTE_STOP | ITEM_EV_ROULETTE_STOP_TRIPLE),
          "som de pegou no fim");
    CHECK(st.karts[0].held != ITEM_NONE, "item na mao apos roleta");
    items_roulette_hud(&st, 0, &hud);
    CHECK(!hud.running && hud.lower == st.karts[0].held,
          "HUD parado mostra item da mao");
    CHECK(items_box_touched(&st, 0, &ctx, 0) == 0,
          "caixa recusada com item na mao");

    /* Apertar o botao para mais cedo, mas nao antes do frame 60. */
    items_init(&st, 7, 0);
    items_box_touched(&st, 0, &ctx, 0);
    items_roulette_press(&st.karts[0].roulette);
    for (f = 0; f < 400 && st.karts[0].roulette.state != ROULETTE_IDLE;
         f++)
        items_step(&st, &w);
    CHECK(f > 85 && f < 110, "parada cedo ~94 frames (foi %d)", f);

    /* Giro curto (missao): bem mais rapido, botao nao encurta. */
    items_init(&st, 7, 0);
    items_box_touched(&st, 0, &ctx, 1);
    items_roulette_press(&st.karts[0].roulette);
    for (f = 0; f < 400 && st.karts[0].roulette.state != ROULETTE_IDLE;
         f++)
        items_step(&st, &w);
    CHECK(f > 35 && f < 60, "giro curto ~42 frames (foi %d)", f);
    printf("Roleta ok: tempos, icones, trava no resultado, sons\n");
}

static void give(ItemsState *st, int kart, ItemId id)
{
    st->karts[kart].held = id;
    st->karts[kart].held_count =
        (id == ITEM_MUSHROOM3 || id == ITEM_GREEN_SHELL3 ||
         id == ITEM_BANANA3 || id == ITEM_RED_SHELL3) ? 3 : 1;
}

static void test_effects(void)
{
    ItemsState st;
    ItemWorldView w = world8();
    int i, ev;
    items_init(&st, 42, 0);

    /* Cogumelo x3: 3 boosts de 90 frames. */
    give(&st, 0, ITEM_MUSHROOM3);
    for (i = 0; i < 3; i++) {
        ev = items_use(&st, 0, 0, &w);
        CHECK((ev & ITEM_EV_BOOST) && st.karts[0].boost_timer == 90,
              "boost %d de 90 frames", i);
        CHECK(items_speed_factor(&st, 0) > 4096, "boost acelera");
    }
    CHECK(st.karts[0].held == ITEM_NONE, "triplo esgotado");

    /* Dourado: janela com boosts repetidos, expira sozinho. */
    give(&st, 0, ITEM_GOLD_MUSHROOM);
    items_use(&st, 0, 0, &w);
    CHECK(st.karts[0].gold_timer > 0 && st.karts[0].held != ITEM_NONE,
          "dourado abre janela");
    st.karts[0].boost_timer = 0;
    ev = items_use(&st, 0, 0, &w);
    CHECK(ev == 0, "dourado: reuso bloqueado antes de 12 frames");
    for (i = 0; i < 12; i++) items_step(&st, &w);
    ev = items_use(&st, 0, 0, &w);
    CHECK((ev & ITEM_EV_BOOST) && st.karts[0].boost_timer == 90,
          "dourado repete boost apos 12 frames");
    st.karts[0].gold_timer = 1;
    items_step(&st, &w);
    CHECK(st.karts[0].held == ITEM_NONE, "dourado expira");

    /* Estrela: invencivel, derruba quem encosta. */
    give(&st, 0, ITEM_STAR);
    items_use(&st, 0, 0, &w);
    CHECK(items_invincible(&st, 0), "estrela invencivel");
    w.pos[1][0] = w.pos[0][0] + 4096;   /* encostado */
    ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_HIT) && st.karts[1].spin_timer > 0 &&
          st.hit_count == 1 && st.hit_victim[0] == 1 &&
          st.hit_attacker[0] == 0, "estrela derruba vizinho");
    w = world8();

    /* Raio: encolhe os outros, derruba item, nao afeta invencivel. */
    items_init(&st, 42, 0);
    give(&st, 3, ITEM_LIGHTNING);
    give(&st, 1, ITEM_BANANA);
    st.karts[2].star_timer = 100;
    ev = items_use(&st, 3, 0, &w);
    CHECK(ev & ITEM_EV_LIGHTNING, "raio usado");
    CHECK(st.karts[0].shrink_timer > st.karts[7].shrink_timer,
          "frente encolhe mais tempo");
    CHECK(st.karts[1].held == ITEM_NONE, "raio derruba item");
    CHECK(st.karts[2].shrink_timer == 0, "estrela protege do raio");
    CHECK(st.thunder_block == 1800, "bloqueio do raio recomeca");
    CHECK(items_speed_factor(&st, 0) < 4096, "encolhido e lento");

    /* Blooper: tinta so em quem esta a frente. */
    items_init(&st, 42, 0);
    give(&st, 4, ITEM_BLOOPER);         /* posicao 5 */
    items_use(&st, 4, 0, &w);
    CHECK(items_ink_on_screen(&st, 0) && !items_ink_on_screen(&st, 7),
          "tinta so na frente");
    CHECK(st.blooper_block == 900, "bloqueio do blooper");

    /* Boo: rouba de quem esta a frente + invisivel. */
    items_init(&st, 42, 0);
    give(&st, 5, ITEM_BOO);
    give(&st, 2, ITEM_RED_SHELL);
    give(&st, 7, ITEM_BANANA);
    ev = items_use(&st, 5, 0, &w);
    CHECK((ev & ITEM_EV_STEAL) && st.karts[5].held == ITEM_RED_SHELL &&
          st.karts[2].held == ITEM_NONE && st.last_steal_from == 2,
          "boo rouba da frente");
    CHECK(items_invincible(&st, 5), "boo intangivel");
    printf("Efeitos ok: cogumelos, estrela, raio, blooper, boo\n");
}

static void test_objects(void)
{
    ItemsState st;
    ItemWorldView w = world8();
    int i, ev = 0;
    /* Banana atras: quem passar por cima gira; dono nao. */
    items_init(&st, 42, 0);
    give(&st, 0, ITEM_BANANA);
    items_use(&st, 0, -1, &w);
    CHECK(st.objects[0].kind == OBJ_BANANA, "banana solta atras");
    w.pos[1][0] = st.objects[0].pos[0];
    w.pos[1][2] = st.objects[0].pos[2];
    ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_HIT) && st.karts[1].spin_timer == 60,
          "banana derruba quem pisa");
    w = world8();

    /* Escudo atras absorve casco. */
    items_init(&st, 42, 0);
    give(&st, 1, ITEM_BANANA);
    CHECK(items_hold_behind(&st, 1, 1) == 1, "segura banana atras");
    give(&st, 0, ITEM_GREEN_SHELL);
    w.pos[1][0] = 10 * 4096;            /* na frente do jogador */
    items_use(&st, 0, 1, &w);           /* frente +X */
    for (i = 0; i < 60 && !(ev & ITEM_EV_SHIELD_BLOCK); i++)
        ev = items_step(&st, &w);
    CHECK(ev & ITEM_EV_SHIELD_BLOCK, "escudo absorveu o casco");
    CHECK(st.karts[1].spin_timer == 0 && st.karts[1].held == ITEM_NONE,
          "escudo consumido, sem giro");
    w = world8();

    /* Vermelho persegue o da frente e acerta. */
    items_init(&st, 42, 0);
    give(&st, 2, ITEM_RED_SHELL);       /* posicao 3, alvo posicao 2 */
    w.pos[1][0] = w.pos[2][0] + 15 * 4096;
    w.pos[1][2] = 6 * 4096;             /* deslocado: precisa curvar */
    items_use(&st, 2, 1, &w);
    ev = 0;
    for (i = 0; i < 300 && !(ev & ITEM_EV_HIT); i++)
        ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_HIT) && st.karts[1].spin_timer > 0,
          "vermelho perseguiu e acertou (frame %d)", i);
    w = world8();

    /* Espinhoso vai no lider e explode em area. */
    items_init(&st, 42, 0);
    give(&st, 7, ITEM_SPINY_SHELL);
    w.pos[0][0] = w.pos[7][0] + 20 * 4096;
    items_use(&st, 7, 1, &w);
    CHECK(st.spiny_block == 1800, "bloqueio do espinhoso");
    ev = 0;
    for (i = 0; i < 300 && !(ev & ITEM_EV_EXPLOSION); i++)
        ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_EXPLOSION) && st.karts[0].spin_timer > 0,
          "espinhoso explodiu no lider");
    w = world8();

    /* Bob-omb: fuse de 300 frames, explosao em area. */
    items_init(&st, 42, 0);
    give(&st, 0, ITEM_BOBOMB);
    items_use(&st, 0, -1, &w);
    w.pos[0][0] += 100 * 4096;          /* dono sai de perto */
    w.pos[1][0] = st.objects[0].pos[0] + 2 * 4096;
    w.pos[1][2] = st.objects[0].pos[2];
    ev = 0;
    for (i = 0; i < 400 && !(ev & ITEM_EV_EXPLOSION); i++)
        ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_EXPLOSION) && i >= 295 && i <= 305,
          "bob-omb explodiu no fuse (%d frames)", i);
    CHECK(st.karts[1].spin_timer > 0, "explosao pegou vizinho");

    /* Raio exato (fase 10): 4,35 unid -- vizinho a 4,2 pega,
     * a 4,6 nao (antes o raio era 4,0). */
    items_init(&st, 42, 0);
    w = world8();
    give(&st, 0, ITEM_BOBOMB);
    items_use(&st, 0, -1, &w);
    w.pos[0][0] += 100 * 4096;
    w.pos[1][0] = st.objects[0].pos[0] + 17203;   /* 4,2 unid */
    w.pos[1][2] = st.objects[0].pos[2];
    w.pos[2][0] = st.objects[0].pos[0] + 18841;   /* 4,6 unid */
    w.pos[2][2] = st.objects[0].pos[2];
    ev = 0;
    for (i = 0; i < 400 && !(ev & ITEM_EV_EXPLOSION); i++)
        ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_EXPLOSION) && st.karts[1].spin_timer > 0 &&
          st.karts[2].spin_timer == 0,
          "raio explosao 4,35: 4,2 pega, 4,6 nao (%d/%d)",
          st.karts[1].spin_timer, st.karts[2].spin_timer);

    /* Fake box parada derruba igual banana (mas gira 90). */
    items_init(&st, 42, 0);
    w = world8();
    give(&st, 0, ITEM_FAKE_BOX);
    items_use(&st, 0, -1, &w);
    w.pos[3][0] = st.objects[0].pos[0];
    w.pos[3][2] = st.objects[0].pos[2];
    ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_HIT) && st.karts[3].spin_timer == 90,
          "fake box derruba");
    printf("Objetos ok: banana, escudo, vermelho, espinhoso, bob-omb, fake\n");
}

static void test_bots(void)
{
    ItemsState st;
    int dir = 0, i;
    items_init(&st, 42, 0);
    give(&st, 1, ITEM_MUSHROOM);
    CHECK(!items_bot_wants_use(&st, 1, -1, -1, &dir),
          "bot segura cogumelo um pouco");
    st.karts[1].bot_hold_frames = 130;
    CHECK(items_bot_wants_use(&st, 1, -1, -1, &dir),
          "bot usa cogumelo apos segurar");
    give(&st, 1, ITEM_RED_SHELL);
    st.karts[1].bot_hold_frames = 40;
    CHECK(!items_bot_wants_use(&st, 1, -1, -1, &dir),
          "bot espera alvo p/ vermelho");
    CHECK(items_bot_wants_use(&st, 1, 10 * 4096, -1, &dir) && dir == 1,
          "alvo na frente: atira p/ frente");
    CHECK(items_bot_wants_use(&st, 1, -1, 5 * 4096, &dir) && dir == -1,
          "alvo atras perto: atira p/ tras");
    st.karts[1].bot_hold_frames = 700;
    CHECK(items_bot_wants_use(&st, 1, -1, -1, &dir),
          "teto de espera: usa mesmo sem alvo");
    give(&st, 1, ITEM_BANANA);
    st.karts[1].bot_hold_frames = 40;
    CHECK(items_bot_wants_use(&st, 1, -1, 5 * 4096, &dir) && dir == -1,
          "banana solta com perseguidor perto");
    /* bot_hold_frames anda no step */
    items_init(&st, 42, 0);
    give(&st, 2, ITEM_STAR);
    {
        ItemWorldView w = world8();
        for (i = 0; i < 70; i++) items_step(&st, &w);
    }
    CHECK(items_bot_wants_use(&st, 2, -1, -1, &dir),
          "bot usa estrela apos ~1 s");
    printf("Bots ok: segurar, alvo frente/tras, teto de espera\n");
}

int main(void)
{
    test_tables();
    test_pick();
    test_roulette();
    test_effects();
    test_objects();
    test_bots();
    printf("%d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
