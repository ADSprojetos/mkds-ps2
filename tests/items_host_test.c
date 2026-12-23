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
        CHECK(items_speed_factor(&st, 0) == 4096,
              "boost e do race.c, nao do speed_factor (19F)");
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
    CHECK((ev & ITEM_EV_HIT) && st.karts[1].spin_timer == 45,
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

    /* Bob-omb solta atras: fuse curto de 90 frames (antes 300
     * p/ qualquer direcao), explosao em area, spin 80. */
    items_init(&st, 42, 0);
    give(&st, 0, ITEM_BOBOMB);
    items_use(&st, 0, -1, &w);
    CHECK(st.objects[0].life == 90, "bomba atras fuse curto 90");
    w.pos[0][0] += 100 * 4096;          /* dono sai de perto */
    w.pos[1][0] = st.objects[0].pos[0] + 2 * 4096;
    w.pos[1][2] = st.objects[0].pos[2];
    ev = 0;
    for (i = 0; i < 400 && !(ev & ITEM_EV_EXPLOSION); i++)
        ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_EXPLOSION) && i >= 85 && i <= 95,
          "bob-omb explodiu no fuse curto (%d frames)", i);
    CHECK(st.karts[1].spin_timer == 80 &&
          st.hit_count >= 1 && st.hit_spin[0] == 80,
          "explosao spin 80 (hit_spin=%d)",
          st.hit_count ? st.hit_spin[0] : -1);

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

    /* Fake box parada derruba (flip 75, como casco). */
    items_init(&st, 42, 0);
    w = world8();
    give(&st, 0, ITEM_FAKE_BOX);
    items_use(&st, 0, -1, &w);
    w.pos[3][0] = st.objects[0].pos[0];
    w.pos[3][2] = st.objects[0].pos[2];
    ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_HIT) && st.karts[3].spin_timer == 75,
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

static void test_fase19f(void)
{
    ItemsState st;
    ItemWorldView w = world8();
    ItemPickCtx ctx;
    int i, ev;
    memset(&ctx, 0, sizeof(ctx));
    ctx.table = ITEM_TABLE_GP; ctx.rank = 99; /* invalido */
    items_init(&st, 42, 1);
    CHECK(items_pick(&st, &ctx) == ITEM_MUSHROOM,
          "fallback cogumelo sem peso/rank invalido");
    CHECK(items_held_is_triple(ITEM_GREEN_SHELL3) &&
          items_held_is_triple(ITEM_RED_SHELL3) &&
          !items_held_is_triple(ITEM_MUSHROOM3) &&
          !items_held_is_triple(ITEM_NONE),
          "triplo = indice >=9 (cogumelo x3 fora)");
    /* correcao2: pool cheio de bananas NAO bloqueia casco:
     * recicla a banana mais velha e o casco nasce (antes o
     * pool saturava e nada aparecia no meio da corrida) */
    items_init(&st, 42, 0);
    for (i = 0; i < ITEM_MAX_OBJECTS; i++) {
        st.objects[i].kind = OBJ_BANANA;
        st.objects[i].age = i; /* objects[31] = mais velha */
    }
    give(&st, 0, ITEM_GREEN_SHELL3);
    ev = items_use(&st, 0, 1, &w);
    {
        int shells = 0, bananas = 0;
        for (i = 0; i < ITEM_MAX_OBJECTS; i++) {
            if (st.objects[i].kind == OBJ_GREEN_SHELL) shells++;
            if (st.objects[i].kind == OBJ_BANANA) bananas++;
        }
        CHECK(ev != 0 && shells == 1 && bananas == 31 &&
              st.karts[0].held_count == 2,
              "pool cheio recicla banana velha, casco nasce");
    }
    /* limite por kind: 12 bananas, a 13a recicla a mais velha */
    items_init(&st, 42, 0);
    for (i = 0; i < 12; i++) {
        st.objects[i].kind = OBJ_BANANA;
        st.objects[i].age = 100 + i;
        st.objects[i].pos[0] = i * 4096;
    }
    give(&st, 0, ITEM_BANANA);
    ev = items_use(&st, 0, -1, &w);
    {
        int bananas = 0, velha = 0;
        for (i = 0; i < ITEM_MAX_OBJECTS; i++) {
            if (st.objects[i].kind != OBJ_BANANA) continue;
            bananas++;
            if (st.objects[i].age == 111) velha = 1;
        }
        CHECK(ev != 0 && bananas == 12 && !velha,
              "banana 13 recicla a mais velha (limite 12)");
    }
    /* pool cheio sem banana/fake p/ reciclar: atomico, nao
     * consome (comportamento antigo preservado) */
    items_init(&st, 42, 0);
    for (i = 0; i < ITEM_MAX_OBJECTS; i++)
        st.objects[i].kind = OBJ_GREEN_SHELL;
    give(&st, 0, ITEM_GREEN_SHELL3);
    ev = items_use(&st, 0, 1, &w);
    CHECK(ev == 0 && st.karts[0].held == ITEM_GREEN_SHELL3 &&
          st.karts[0].held_count == 3,
          "pool cheio sem reciclavel nao consome uses_left");
    /* espinhoso nao reinicia bloqueio */
    items_init(&st, 42, 0);
    st.spiny_block = 7;
    give(&st, 7, ITEM_SPINY_SHELL);
    items_use(&st, 7, 1, &w);
    CHECK(st.spiny_block == 7, "espinhoso sem re-bloqueio no uso");
    /* dono: graca 30f, depois a propria banana atinge */
    items_init(&st, 42, 0);
    give(&st, 0, ITEM_BANANA);
    items_use(&st, 0, -1, &w);
    w.pos[0][0] = st.objects[0].pos[0];
    w.pos[0][2] = st.objects[0].pos[2];
    ev = items_step(&st, &w);
    CHECK(!(ev & ITEM_EV_HIT), "graca do dono no lancamento");
    st.objects[0].age = 31;
    ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_HIT) && st.karts[0].spin_timer == 45,
          "banana atinge o dono apos a graca");
    /* vermelho re-alveja por posicao todo frame */
    items_init(&st, 42, 0);
    w = world8();
    give(&st, 3, ITEM_RED_SHELL); /* posicao 4, alvo pos3=kart2 */
    items_use(&st, 3, 1, &w);
    CHECK(st.objects[0].target == 2, "vermelho alvo inicial");
    w.position[2] = 1; w.position[0] = 3; /* kart0 vira pos3 */
    items_step(&st, &w);
    CHECK(st.objects[0].target == 0, "vermelho re-alveja pos-1");
    /* Y: casco em outra altura nao colide */
    items_init(&st, 42, 0);
    w = world8();
    give(&st, 0, ITEM_GREEN_SHELL);
    items_use(&st, 0, 1, &w);
    w.pos[1][0] = st.objects[0].pos[0] + st.objects[0].vel[0];
    w.pos[1][2] = st.objects[0].pos[2];
    w.pos[1][1] = 10 * 4096;
    ev = items_step(&st, &w);
    CHECK(!(ev & ITEM_EV_HIT), "casco nao acerta andar acima");
    printf("Fase19F ok: fallback, atomico, graca, re-alvo, Y\n");
}

/* 2026-12-22 (analise-itens.md linhas 3-8): hit_spin por kind,
 * spin do raio, fuse/contato da bomba, raio do azul, velocidade
 * de arremesso com velocidade do kart e arco da banana/fake. */
static void test_itens_20261222(void)
{
    ItemsState st;
    ItemWorldView w;
    int i, ev;

    /* classificacao p/ segurar/soltar do jogador */
    CHECK(items_held_is_throwable(ITEM_BANANA) &&
          items_held_is_throwable(ITEM_BANANA3) &&
          items_held_is_throwable(ITEM_FAKE_BOX) &&
          items_held_is_throwable(ITEM_GREEN_SHELL3) &&
          items_held_is_throwable(ITEM_RED_SHELL) &&
          items_held_is_throwable(ITEM_BOBOMB) &&
          !items_held_is_throwable(ITEM_SPINY_SHELL) &&
          !items_held_is_throwable(ITEM_MUSHROOM) &&
          !items_held_is_throwable(ITEM_LIGHTNING) &&
          !items_held_is_throwable(ITEM_NONE),
          "throwable = banana/fake/cascos/bomba");

    /* hit_spin: banana 45, fake/casco 75 (registrado p/ race.c) */
    items_init(&st, 42, 0); w = world8();
    give(&st, 0, ITEM_BANANA);
    items_use(&st, 0, -1, &w);
    w.pos[1][0] = st.objects[0].pos[0];
    w.pos[1][2] = st.objects[0].pos[2];
    items_step(&st, &w);
    CHECK(st.karts[1].spin_timer == 45 && st.hit_count == 1 &&
          st.hit_spin[0] == 45, "banana spin/hit_spin 45");

    items_init(&st, 42, 0); w = world8();
    give(&st, 0, ITEM_GREEN_SHELL);
    items_use(&st, 0, 1, &w);
    w.pos[1][0] = st.objects[0].pos[0] + st.objects[0].vel[0];
    w.pos[1][2] = st.objects[0].pos[2];
    items_step(&st, &w);
    CHECK(st.karts[1].spin_timer == 75 && st.hit_count == 1 &&
          st.hit_spin[0] == 75, "casco spin/hit_spin 75");

    /* hit repetido durante o spin nao reinicia nem registra */
    items_init(&st, 42, 0); w = world8();
    give(&st, 0, ITEM_BANANA);
    items_use(&st, 0, -1, &w);
    st.karts[1].spin_timer = 10;
    w.pos[1][0] = st.objects[0].pos[0];
    w.pos[1][2] = st.objects[0].pos[2];
    items_step(&st, &w);
    CHECK(st.karts[1].spin_timer == 9 && st.hit_count == 0,
          "hit durante spin nao reinicia (%d)", st.karts[1].spin_timer);

    /* raio: spin 80 + shrink + drop; invencivel imune; sem
     * hit registrado (Battle nao estoura balao de todos) */
    items_init(&st, 42, 0); w = world8();
    give(&st, 3, ITEM_LIGHTNING);
    give(&st, 1, ITEM_BANANA);
    st.karts[2].star_timer = 100;
    ev = items_use(&st, 3, 0, &w);
    CHECK((ev & ITEM_EV_LIGHTNING) &&
          st.karts[0].spin_timer == 80 &&
          st.karts[1].spin_timer == 80 &&
          st.karts[7].spin_timer == 80 &&
          st.karts[3].spin_timer == 0,
          "raio spin 80 nas vitimas");
    CHECK(st.karts[2].spin_timer == 0 &&
          st.karts[2].shrink_timer == 0, "estrela imune ao raio");
    CHECK(st.karts[0].shrink_timer > 0 &&
          st.karts[1].held == ITEM_NONE && st.hit_count == 0,
          "raio shrink/drop sem hit registrado");

    /* bomba: frente fuse 300; contato limita life a 4 */
    items_init(&st, 42, 0); w = world8();
    give(&st, 0, ITEM_BOBOMB);
    items_use(&st, 0, 1, &w);
    CHECK(st.objects[0].life == 300, "bomba p/ frente fuse 300");
    w.pos[0][0] += 100 * 4096;
    w.pos[1][0] = st.objects[0].pos[0] + st.objects[0].vel[0];
    w.pos[1][2] = st.objects[0].pos[2];
    items_step(&st, &w);
    CHECK(st.objects[0].life <= 4,
          "contato limita fuse a 4 (life=%d)", st.objects[0].life);
    ev = 0;
    for (i = 0; i < 10 && !(ev & ITEM_EV_EXPLOSION); i++)
        ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_EXPLOSION) && i <= 5,
          "bomba explode <=5f apos contato (%d)", i);

    /* bomba segurada atras: marca held_behind mas nao e escudo */
    items_init(&st, 42, 0); w = world8();
    give(&st, 1, ITEM_BOBOMB);
    CHECK(items_hold_behind(&st, 1, 1) == 1, "segura bomba atras");
    give(&st, 0, ITEM_GREEN_SHELL);
    w.pos[1][0] = 10 * 4096;
    items_use(&st, 0, 1, &w);
    ev = 0;
    for (i = 0; i < 120 && !(ev & ITEM_EV_HIT); i++)
        ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_HIT) && st.karts[1].spin_timer == 75 &&
          st.karts[1].held == ITEM_BOBOMB,
          "bomba atras nao absorve casco");

    /* azul: raio de explosao 5,44 -- 5,0 pega, 6,0 nao; spin 80 */
    items_init(&st, 42, 0); w = world8();
    st.objects[0].kind = OBJ_SPINY_SHELL;
    st.objects[0].owner = 7;
    st.objects[0].pos[0] = 0; st.objects[0].pos[1] = 0;
    st.objects[0].pos[2] = 0;
    st.objects[0].life = 1800; st.objects[0].age = 100;
    w.pos[0][0] = 2048;                 /* lider encostando */
    w.pos[0][2] = 0;
    w.pos[1][0] = 5 * 4096; w.pos[1][2] = 0;
    w.pos[2][0] = -6 * 4096; w.pos[2][2] = 0;
    ev = items_step(&st, &w);
    CHECK((ev & ITEM_EV_EXPLOSION) && st.karts[0].spin_timer == 80 &&
          st.karts[1].spin_timer == 80 && st.karts[2].spin_timer == 0,
          "azul raio 5,44: 5,0 pega, 6,0 nao (%d/%d/%d)",
          st.karts[0].spin_timer, st.karts[1].spin_timer,
          st.karts[2].spin_timer);

    /* casco nasce 0x500+kart_speed e nao e alcancado pelo dono */
    items_init(&st, 42, 0); w = world8();
    w.active_karts = 1;
    w.speed[0] = 3328;                  /* teto do kart 0,8125 */
    give(&st, 0, ITEM_GREEN_SHELL);
    items_use(&st, 0, 1, &w);
    CHECK(st.objects[0].vel[0] > 4500 && st.objects[0].vel[0] < 4700,
          "casco nasce 0x500+3328 (vel=%d)", (int)st.objects[0].vel[0]);
    {
        s32 gap0 = st.objects[0].pos[0] - w.pos[0][0];
        s32 gap1;
        for (i = 0; i < 60; i++) {
            w.pos[0][0] += 3328;        /* dono em velocidade max */
            items_step(&st, &w);
        }
        gap1 = st.objects[0].pos[0] - w.pos[0][0];
        CHECK(gap1 > gap0 + 4096,
              "distancia dono->casco cresce (%d -> %d)",
              (int)gap0, (int)gap1);
    }
    /* convergencia: parado, casco tende a 0x84c=2124 */
    items_init(&st, 42, 0); w = world8();
    w.active_karts = 1;
    give(&st, 0, ITEM_GREEN_SHELL);
    items_use(&st, 0, 1, &w);
    CHECK(st.objects[0].vel[0] > 1200 && st.objects[0].vel[0] < 1360,
          "casco parado nasce 0x500 (vel=%d)",
          (int)st.objects[0].vel[0]);
    for (i = 0; i < 300; i++) items_step(&st, &w);
    CHECK(st.objects[0].vel[0] > 2000 && st.objects[0].vel[0] <= 2124,
          "casco converge p/ 0x84c (vel=%d)",
          (int)st.objects[0].vel[0]);
    /* vermelho/azul tambem somam a velocidade do kart */
    items_init(&st, 42, 0); w = world8();
    w.speed[2] = 2000;
    give(&st, 2, ITEM_RED_SHELL);
    items_use(&st, 2, 1, &w);
    CHECK(st.objects[0].vel[0] > 3200 && st.objects[0].vel[0] < 3360,
          "vermelho nasce 0x500+2000 (vel=%d)",
          (int)st.objects[0].vel[0]);

    /* banana p/ frente: arco, pousa e para; atras: parada */
    items_init(&st, 42, 0); w = world8();
    w.active_karts = 1;
    give(&st, 0, ITEM_BANANA);
    items_use(&st, 0, 1, &w);
    CHECK(st.objects[0].falling && st.objects[0].vel[1] == 0x300 &&
          st.objects[0].vel[0] > 960 && st.objects[0].vel[0] < 1090,
          "banana arco vel_y 0x300 vel_xz 0x400 (%d/%d)",
          (int)st.objects[0].vel[0], (int)st.objects[0].vel[1]);
    for (i = 0; i < 120 && st.objects[0].falling; i++)
        items_step(&st, &w);
    CHECK(!st.objects[0].falling && st.objects[0].vel[0] == 0 &&
          st.objects[0].vel[1] == 0 && st.objects[0].pos[1] == 0 &&
          st.objects[0].pos[0] > 10 * 4096,
          "banana pousa e para (x=%d f=%d)",
          (int)st.objects[0].pos[0], i);
    items_init(&st, 42, 0); w = world8();
    give(&st, 0, ITEM_FAKE_BOX);
    w.speed[0] = 3328;
    items_use(&st, 0, 1, &w);
    CHECK(st.objects[0].falling && st.objects[0].vel[0] > 2400,
          "fake com kart rapido voa mais longe (vel=%d)",
          (int)st.objects[0].vel[0]);
    items_init(&st, 42, 0); w = world8();
    give(&st, 0, ITEM_BANANA);
    items_use(&st, 0, -1, &w);
    CHECK(!st.objects[0].falling && st.objects[0].vel[0] == 0 &&
          st.objects[0].pos[0] < w.pos[0][0],
          "banana solta atras parada");
    printf("Itens 2026-12-22 ok: hit_spin, raio, bomba, azul, "
           "velocidade, arco\n");
}

int main(void)
{
    test_tables();
    test_pick();
    test_roulette();
    test_effects();
    test_objects();
    test_bots();
    test_fase19f();
    test_itens_20261222();
    printf("%d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
