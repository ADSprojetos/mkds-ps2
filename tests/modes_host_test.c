/* modes_host_test.c - logica dos modos no host (sem assets/ROM).
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/modes_host_test.c \
 *     src/modes.c src/fase6.c -o /tmp/modes_host_test && /tmp/modes_host_test */
#include <stdio.h>
#include <string.h>
#include "modes.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static void test_gp(void)
{
    GpState gp;
    ModesProgress prog;
    int order[MODE_KARTS];
    /* Jogador vence as 4; kart1 sempre 2o, kart2 sempre 3o... */
    static const int race[MODE_KARTS] = {0,1,2,3,4,5,6,7};
    int i;
    CHECK(gp_points_for_position(1) == 10 && gp_points_for_position(8) == 0 &&
          gp_points_for_position(9) == 0, "pontos MKDS");
    CHECK(gp_init(&gp, 0, MODE_CC_MIRROR) == 0 && gp.cls.cc == 150 &&
          gp.cls.mirror == 1, "mirror = 150 + flag");
    CHECK(gp_init(&gp, 8, MODE_CC_50) == -1, "copa invalida");
    CHECK(gp_init(&gp, 0, MODE_CC_150) == 0, "init copa 0");
    CHECK(gp_current_track(&gp) == 0, "pista 0 da copa 0");
    CHECK(gp_race_config(&gp).bot_count == 7 &&
          gp_race_config(&gp).items_enabled == 1, "config GP");
    for (i = 0; i < 4; i++) {
        CHECK(gp_current_track(&gp) == i, "pista %d da copa", i);
        CHECK(gp_record_race_score(&gp, race, 300) == 0, "corrida %d", i);
    }
    CHECK(gp.done && gp_current_track(&gp) == -1, "copa terminada");
    CHECK(gp.points[0] == 40 && gp.points[1] == 32 && gp.points[7] == 0,
          "pontos acumulados %d/%d/%d", gp.points[0], gp.points[1], gp.points[7]);
    gp_standings(&gp, order);
    CHECK(order[0] == 0 && order[1] == 1 && order[7] == 7, "classificacao");
    CHECK(gp_trophy(&gp, 0) == GP_TROPHY_GOLD &&
          gp_trophy(&gp, 1) == GP_TROPHY_SILVER &&
          gp_trophy(&gp, 2) == GP_TROPHY_BRONZE &&
          gp_trophy(&gp, 3) == GP_TROPHY_NONE, "trofeus");
    CHECK(gp_stars(&gp, 0) == 3 && gp_grade(&gp) == 7,
          "40 pts + score 1200 = 3 estrelas (got %d)", gp_stars(&gp, 0));
    CHECK(gp_record_race(&gp, race) == -1, "5a corrida recusada");
    modes_progress_init(&prog);
    CHECK(prog.cups_unlocked[2] == ((1u<<0)|(1u<<1)|(1u<<4)|(1u<<5)),
          "Mush/Flower/Shell/Banana liberadas no inicio");
    CHECK(modes_progress_apply_gp(&prog, &gp) == 1, "aplica copa");
    CHECK(!(prog.cups_unlocked[2] & (1u << 2)),
          "Star exige ouro Mushroom+Flower (mask=%u)",
          prog.cups_unlocked[2]);
    CHECK(prog.trophy[2][0] == GP_TROPHY_GOLD && prog.stars[2][0] == 3,
          "trofeu/estrelas salvos");
    /* Permutacao invalida e desempate por vitorias */
    CHECK(gp_init(&gp, 1, MODE_CC_50) == 0, "init copa 1");
    { static const int bad[MODE_KARTS] = {0,0,2,3,4,5,6,7};
      CHECK(gp_record_race(&gp, bad) == -1, "permutacao invalida"); }
    printf("GP ok: 4 corridas, 40 pts, ouro, grade 3 estrelas, desbloqueio exato\n");
}

static void test_tt_ghost(void)
{
    TtState tt;
    ModesProgress prog;
    static u8 buf[65536];
    GhostWriter w;
    GhostReader r;
    s32 pos[3], yaw;
    u32 f, bytes;
    CHECK(tt_init(&tt, 5, 3) == 0, "tt init");
    CHECK(tt_race_config(&tt).bot_count == 0 &&
          tt_race_config(&tt).items_enabled == 0, "TT sozinho sem itens");
    /* Frente 27: 1o cruzamento e a largada (lap 0->1), nao fecha
     * volta; sem isso best_lap saia ~30f e o TT acabava em 2 voltas. */
    CHECK(tt_on_lap_crossed(&tt, 100) == 0 && tt.best_lap_frames == 0,
          "largada abre a volta 1");
    CHECK(tt_on_lap_crossed(&tt, 3700) == 1, "volta 1");
    CHECK(tt_on_lap_crossed(&tt, 7100) == 1, "volta 2");
    CHECK(tt_on_lap_crossed(&tt, 10600) == 2 && tt.finished, "fim TT");
    CHECK(tt.best_lap_frames == 3400 && tt.total_frames == 10600,
          "melhor volta/total %u/%u", tt.best_lap_frames, tt.total_frames);
    modes_progress_init(&prog);
    CHECK(tt_apply_records(&prog, &tt) == 3, "recordes novos");
    CHECK(tt_apply_records(&prog, &tt) == 0, "mesmo tempo nao e recorde");

    /* Ghost: 600 frames andando +X com curva; roundtrip exato nas
     * amostras e interpolado no frame impar. */
    CHECK(ghost_writer_init(&w, buf, sizeof(buf), 5) == 0, "ghost init");
    for (f = 0; f <= 600; f++) {
        s32 p[3] = { (s32)(f * 100), 4096, (s32)(f * f / 10) };
        ghost_writer_push(&w, f, p, (s32)(f * 20));
    }
    bytes = ghost_writer_finish(&w, 600);
    CHECK(w.count == 301, "amostras 30Hz: %u", w.count);
    CHECK(bytes < 301 * 9 + GHOST_HEADER_SIZE + 64,
          "ghost compacto: %u bytes p/ 10 s", bytes);
    CHECK(ghost_reader_init(&r, buf, bytes) == 0 && r.track_id == 5 &&
          r.total_frames == 600, "ghost reader");
    CHECK(ghost_reader_at(&r, 600, pos, &yaw) == 0 &&
          pos[0] == 60000 && pos[1] == 4096 && pos[2] == 36000 && yaw == 12000,
          "ghost fim exato (%d,%d,%d,yaw %d)", pos[0], pos[1], pos[2], yaw);
    CHECK(ghost_reader_at(&r, 0, pos, &yaw) == 0 && pos[0] == 0, "ghost inicio");
    CHECK(ghost_reader_at(&r, 101, pos, &yaw) == 0 && pos[0] == 10100,
          "ghost interpolado frame impar (%d)", pos[0]);
    buf[40] ^= 0xFF;
    CHECK(ghost_reader_init(&r, buf, bytes) == -1, "checksum pega corrupcao");
    printf("TT ok: voltas/recordes; ghost %u bytes/10s, roundtrip+interpolacao\n",
           bytes);
}

static void test_vs(void)
{
    VsRules rules;
    VsState vs;
    static const int race[MODE_KARTS] = {2,0,1,3,4,5,6,7};
    memset(&rules, 0, sizeof(rules));
    rules.bot_count = 8; rules.cc = MODE_CC_100; rules.race_count = 2;
    CHECK(vs_rules_valid(&rules) == 0, "8 bots invalido");
    rules.bot_count = 3; rules.items_enabled = 0;
    rules.track_order = VS_TRACK_ORDERED; rules.start_track = 31;
    rules.points_enabled = 1;
    CHECK(vs_init(&vs, &rules, 42) == 0, "vs init");
    CHECK(vs_race_config(&vs).bot_count == 3 &&
          vs_race_config(&vs).items_enabled == 0 &&
          vs_race_config(&vs).cc == 100, "config VS respeita regras");
    CHECK(vs.current_track == 31, "pista inicial");
    CHECK(vs_record_race(&vs, race) == 0, "vs corrida 1");
    CHECK(vs.current_track == 0, "ordered da volta 31->0");
    /* 4 karts ativos: tabela rankpoint.rpt = 10/7/4/1 */
    CHECK(vs.points[2] == 10 && vs.points[0] == 7 && vs.points[7] == 0,
          "pontos VS 4 karts (slot sem kart ignorado)");
    CHECK(vs_record_race(&vs, race) == 0 && vs.done, "serie de 2 termina");
    CHECK(vs_record_race(&vs, race) == -1, "serie done recusa");
    rules.track_order = VS_TRACK_RANDOM; rules.race_count = 0;
    CHECK(vs_init(&vs, &rules, 7) == 0, "vs random init");
    { int prev = vs.current_track, i, ok = 1;
      for (i = 0; i < 20; i++) {
          vs_record_race(&vs, race);
          if (vs.current_track == prev) ok = 0;
          prev = vs.current_track;
      }
      CHECK(ok && !vs.done, "random nao repete, serie infinita"); }
    printf("VS ok: regras, ordered/random, pontos, fim de serie\n");
}

static void test_battle(void)
{
    BattleState b;
    int i, ev;
    /* Balloon original: 1 inflado + 4 reserva, maximo 3. */
    CHECK(battle_init(&b, BATTLE_BALLOON, 8, -1) == 0, "balloon init");
    CHECK(b.balloons[0] == 1 && b.reserve[0] == 4, "1 inflado + 4 reserva");
    ev = battle_hit(&b, 1, 0);
    CHECK((ev & BATTLE_EV_HIT) && (ev & BATTLE_EV_ELIMINATED) &&
          b.balloons[1] == 0 && !b.alive[1] && b.score[0] == 1,
          "hit no unico balao elimina, atacante pontua");
    /* Encher segurando Circulo/L2: 45 frames = +1, ate 3 */
    for (i = 0; i < BATTLE_INFLATE_FRAMES - 1; i++)
        ev = battle_inflate_hold(&b, 0, 1);
    CHECK(ev == 0 && b.balloons[0] == 1, "ainda enchendo");
    ev = battle_inflate_hold(&b, 0, 1);
    CHECK((ev & BATTLE_EV_INFLATED) && b.balloons[0] == 2 &&
          b.reserve[0] == 3, "balao enchido");
    battle_inflate_hold(&b, 0, 0); /* solta: zera progresso */
    for (i = 0; i < BATTLE_INFLATE_FRAMES; i++) battle_inflate_hold(&b, 0, 1);
    CHECK(b.balloons[0] == 3 && b.reserve[0] == 2, "maximo 3 inflados");
    for (i = 0; i < BATTLE_INFLATE_FRAMES * 2; i++)
        battle_inflate_hold(&b, 0, 1);
    CHECK(b.balloons[0] == 3 && b.reserve[0] == 2,
          "no maximo nao enche nem gasta reserva");
    /* Eliminar todos menos o jogador fecha por hit (sem relogio) */
    for (i = 2; i < 8; i++)
        while (b.alive[i]) battle_hit(&b, i, 0);
    CHECK(b.over && b.winner == 0, "ultimo vivo vence (winner=%d)", b.winner);
    /* Fim por tempo (so se limite passado): mais baloes vence */
    CHECK(battle_init(&b, BATTLE_BALLOON, 4, 10) == 0, "balloon tempo");
    battle_inflate_hold(&b, 1, 1);
    for (i = 0; i < BATTLE_INFLATE_FRAMES; i++) battle_inflate_hold(&b, 1, 1);
    for (i = 0; i < 10; i++) ev = battle_tick(&b);
    CHECK(b.over && b.winner == 1, "tempo: mais baloes vence");

    /* Shine Runners original: 9 Shines, hit derruba 1, periodo
     * 60 s e depois 30 s, menos Shines sai (empate sai junto,
     * todos iguais ninguem sai). */
    CHECK(battle_init(&b, BATTLE_SHINE, 4, -1) == 0, "shine init");
    CHECK(b.shines_ground == 9 &&
          b.shine_period_left == BATTLE_SHINE_FIRST_PERIOD_FRAMES,
          "9 shines, 1o periodo 60 s");
    CHECK(battle_shine_pickup(&b, 2) & BATTLE_EV_SHINE_PICK, "pega shine");
    CHECK(battle_shine_pickup(&b, 2) & BATTLE_EV_SHINE_PICK, "pega outro");
    CHECK(b.score[2] == 2 && b.shines_ground == 7, "contagem de shines");
    ev = battle_hit(&b, 2, 0);
    CHECK((ev & BATTLE_EV_SHINE_DROP) && b.score[2] == 1 &&
          b.shines_ground == 8, "hit derruba 1 shine");
    battle_shine_pickup(&b, 0);
    /* Fim do periodo: kart1 e kart3 com 0 saem juntos */
    b.shine_period_left = 1;
    ev = battle_tick(&b);
    CHECK((ev & BATTLE_EV_ELIMINATED) && !b.alive[1] && !b.alive[3] &&
          b.alive[0] && b.alive[2] && !b.over,
          "eliminacao dos empatados no minimo");
    CHECK(b.shine_period_left == BATTLE_SHINE_PERIOD_FRAMES,
          "periodo seguinte 30 s");
    /* Todos iguais: ninguem sai */
    b.score[0] = b.score[2] = 1;
    b.shine_period_left = 1;
    ev = battle_tick(&b);
    CHECK(!(ev & BATTLE_EV_ELIMINATED) && b.alive[0] && b.alive[2],
          "todos iguais, ninguem sai");
    /* Desempate final: kart0 fica com menos e sai; sobra o kart2 */
    b.score[0] = 0; b.score[2] = 2;
    b.shine_period_left = 1;
    ev = battle_tick(&b);
    CHECK((ev & BATTLE_EV_OVER) && b.over && b.winner == 2,
          "ultimo vivo vence o shine");
    printf("Battle ok: balao 1+4/max3, shine 9/contagem/eliminacao\n");
}

static void test_mission_progress(void)
{
    MissionState m;
    MissionDef d;
    ModesProgress prog, back;
    static u8 blob[MODES_PROGRESS_BLOB_SIZE];
    int lvl, idx, total = 0;
    for (lvl = 1; lvl <= 7; lvl++)
        for (idx = 0; idx < 9; idx++) {
            CHECK(mission_def(lvl, idx, &d) == 0, "def %d/%d", lvl, idx);
            total++;
            if (idx == 8) CHECK(d.objective == MISSION_BOSS_RACE ||
                                d.objective == MISSION_COLLECT_COINS,
                                "chefe (kind exato da ROM)");
        }
    CHECK(total == 63, "7 fases x (8+chefe) = 63");
    CHECK(mission_def(8, 0, &d) == -1, "nivel invalido");

    modes_progress_init(&prog);
    CHECK(mission_unlocked(&prog, 1, 0) == 1, "primeira liberada");
    /* Frente 25 (original): 8 missoes da fase aberta sao livres
     * em qualquer ordem; chefe e fase 2 travados. */
    CHECK(mission_unlocked(&prog, 1, 1) == 1, "1-2 livre (original)");
    CHECK(mission_unlocked(&prog, 1, 7) == 1, "1-8 livre (original)");
    CHECK(mission_unlocked(&prog, 1, 8) == 0, "chefe 1 travado");
    CHECK(mission_unlocked(&prog, 2, 0) == 0, "nivel 2 travado");
    {
        ModesProgress mp;
        modes_progress_init(&mp);
        for (int i = 0; i < 8; i++) mp.mission_stars[0][i] = 1;
        CHECK(mission_unlocked(&mp, 1, 8) == 1,
              "chefe apos as 8 missoes");
        CHECK(mission_unlocked(&mp, 2, 0) == 0,
              "fase 2 so apos o chefe");
        mp.mission_stars[0][8] = 1;
        CHECK(mission_unlocked(&mp, 2, 0) == 1, "fase 2 apos chefe 1");
        /* fase 7: 1 estrela (slot 4) em tudo das fases 1-6 */
        for (int l = 0; l < 6; l++)
            for (int i = 0; i < 9; i++) mp.mission_stars[l][i] = 3;
        CHECK(mission_unlocked(&mp, 7, 0) == 0,
              "fase 7 travada com nota A (slot 3)");
        for (int l = 0; l < 6; l++)
            for (int i = 0; i < 9; i++) mp.mission_stars[l][i] = 4;
        CHECK(mission_unlocked(&mp, 7, 0) == 1,
              "fase 7 com 1 estrela em tudo");
    }

    /* Tabela exata da ROM: 1-1 = Figure-8, 5 portoes, Mario;
     * 1-2 = 15 moedas; chefe 1 = mr09 no palco de chefe 1. */
    CHECK(mission_def(1, 0, &d) == 0 && d.mr_id == 54 &&
          d.objective == MISSION_PASS_GATES && d.target == 5 &&
          d.track_id == 0 && d.character == 0 &&
          d.time_limit_frames == 2100, "1-1 exata da ROM");
    CHECK(mission_def(1, 1, &d) == 0 &&
          d.objective == MISSION_COLLECT_COINS && d.target == 15,
          "1-2 = 15 moedas");
    CHECK(mission_def(1, 8, &d) == 0 && d.mr_id == 9 &&
          d.course_kind == 3 && d.course_index == 0,
          "chefe 1 no MR_stage1");
    CHECK(mission_def(7, 8, &d) == 0 && d.objective == MISSION_BOSS_RACE &&
          d.engine == 2, "chefe 7 rapido");
    /* Sucesso: portoes rapido = grade 7/3 estrelas, desbloqueia */
    CHECK(mission_init(&m, 1, 0) == 0 &&
          m.def.objective == MISSION_PASS_GATES, "missao 1-1 portoes");
    CHECK(mission_event(&m, m.def.target - 1) == MISSION_RUNNING, "quase");
    CHECK(mission_event(&m, 1) == MISSION_SUCCESS && m.grade == 7 &&
          m.stars == 3, "sucesso grade 7 = 3 estrelas (fase 12)");
    CHECK(modes_progress_apply_mission(&prog, &m) == 1 &&
          mission_unlocked(&prog, 1, 1) == 1, "desbloqueio sequencial");

    /* Falha por tempo */
    CHECK(mission_init(&m, 1, 1) == 0, "missao 1-2");
    m.elapsed_frames = (u32)m.def.time_limit_frames;
    CHECK(mission_tick(&m) == MISSION_FAILED, "tempo estourado falha");
    CHECK(mission_event(&m, 99) == MISSION_FAILED, "falha e terminal");

    /* Chefe 1 (kind 7, acertar o Big Bully): fecha por evento.
     * Chefe 7 (kind 6, corrida): so vence em 1o. */
    CHECK(mission_init(&m, 1, 8) == 0, "chefe 1");
    CHECK(mission_event(&m, 1) == MISSION_SUCCESS, "chefe 1: hit fecha");
    /* Fase 8: HP/alvo dos chefes = count_limit da ROM */
    {
        static const int boss_target[7] = {1, 3, 1, 50, 3, 3, 1};
        static const int boss_kind[7] =
            {501, 507, 503, 509, 504, 502, 508};
        int l;
        for (l = 1; l <= 7; l++) {
            CHECK(mission_def(l, 8, &d) == 0 && d.is_boss &&
                  d.boss_kind == boss_kind[l - 1] &&
                  d.target == boss_target[l - 1],
                  "chefe L%d kind/alvo %d/%d", l, d.boss_kind,
                  d.target);
        }
    }
    CHECK(mission_init(&m, 2, 8) == 0, "chefe 2 iwante");
    CHECK(mission_event(&m, 1) == MISSION_RUNNING &&
          mission_event(&m, 1) == MISSION_RUNNING &&
          mission_event(&m, 1) == MISSION_SUCCESS,
          "chefe 2: 3 hits, nao 1");
    /* Contagem pendente teresa (kind 1): passo a cada 8 frames,
     * transfer rouba 10, from-boss devolve, drop de hit = 5. */
    CHECK(mission_init(&m, 4, 8) == 0 && m.timer_start == 400 &&
          m.timer_max == 900, "teresa timer do .prm");
    mission_pending_count_up(&m, 20);
    {
        int i;
        for (i = 0; i < 8; i++) mission_tick(&m);
    }
    CHECK(m.count == 1 && m.pending_count_up == 19,
          "pending: 1 passo/8 frames (%d/%d)", m.count,
          m.pending_count_up);
    m.count = 20; m.pending_count_up = 0;
    mission_pending_boss_transfer(&m, 10);
    {
        int i;
        for (i = 0; i < 80; i++) mission_tick(&m);
    }
    CHECK(m.count == 10 && m.boss_count == 10,
          "transfer rouba 10 (%d/%d)", m.count, m.boss_count);
    mission_pending_count_up_from_boss(&m, 10);
    {
        int i;
        for (i = 0; i < 80; i++) mission_tick(&m);
    }
    CHECK(m.count == 20 && m.boss_count == 0,
          "from-boss devolve 10 (%d/%d)", m.count, m.boss_count);
    mission_pending_drop_on_kart_hit(&m);
    {
        int i;
        for (i = 0; i < 40; i++) mission_tick(&m);
    }
    CHECK(m.count == 15, "drop de hit = 5 (%d)", m.count);
    CHECK(mission_init(&m, 7, 8) == 0, "chefe 7");
    CHECK(mission_finish_race(&m, 2) == MISSION_FAILED, "chefe 7: 2o falha");
    CHECK(mission_init(&m, 7, 8) == 0, "chefe 7 de novo");
    CHECK(mission_finish_race(&m, 1) == MISSION_SUCCESS, "chefe 7: 1o vence");

    /* Frente 27: count atribuido direto pelo main (portoes/caixas
     * do mundo) fecha no tick; kind 4 (mini-turbos) so fecha no
     * fim das voltas; finish_race nunca deixa RUNNING. */
    CHECK(mission_init(&m, 1, 0) == 0, "portoes direto");
    m.count = m.def.target;
    CHECK(mission_tick(&m) == MISSION_SUCCESS && m.grade > 0,
          "portoes: count direto fecha no tick");
    CHECK(mission_init(&m, 1, 7) == 0 && m.def.kind_orig == 4,
          "drift kind4");
    m.count = m.def.target;
    CHECK(mission_tick(&m) == MISSION_RUNNING,
          "kind4 nao fecha antes das voltas");
    CHECK(mission_finish_race(&m, 1) == MISSION_SUCCESS &&
          m.grade > 0, "kind4 fecha no fim das voltas");
    CHECK(mission_init(&m, 1, 7) == 0, "drift kind4 sem alvo");
    m.count = m.def.target - 1;
    CHECK(mission_finish_race(&m, 1) == MISSION_FAILED,
          "kind4 sem alvo falha no fim");
    /* Kind 6 nao falha por tempo (sem countdown no original) */
    CHECK(mission_init(&m, 7, 8) == 0 && m.def.kind_orig == 6,
          "chefe 7 kind6");
    m.elapsed_frames = (u32)m.def.time_limit_frames + 600;
    CHECK(mission_tick(&m) == MISSION_RUNNING,
          "kind6 sem timeout");

    /* Serializacao do progresso (buffer p/ Memory Card) */
    prog.tt_best_lap_frames[3] = 3400;
    CHECK(modes_progress_serialize(&prog, blob, sizeof(blob)) ==
          MODES_PROGRESS_BLOB_SIZE, "serialize");
    CHECK(modes_progress_deserialize(&back, blob, sizeof(blob)) == 0 &&
          back.tt_best_lap_frames[3] == 3400 &&
          back.mission_stars[0][0] == 6 &&
          back.cups_unlocked[0] == prog.cups_unlocked[0],
          "roundtrip progresso");
    blob[20] ^= 1;
    CHECK(modes_progress_deserialize(&back, blob, sizeof(blob)) == -1,
          "checksum progresso");
    CHECK(mode_is_implemented(MODE_GRAND_PRIX) &&
          mode_is_implemented(MODE_MISSION) &&
          !mode_is_implemented(MODE_EMBLEM_EDITOR),
          "mode_is_implemented honesto");
    printf("Mission ok: 63 defs, sucesso/falha/chefe/desbloqueio; save roundtrip\n");
}


static void test_shine_select_ghost_mc(void)
{
    BattleState b;
    int order[MODE_KARTS], i;
    char buf[96], name[32];
    static u8 blob[8192], file[16384];
    GhostWriter w;
    const u8 *blob_out;
    u32 blob_len, total, best;
    int track, character, kart, packed;
    u32 f, bytes;

    /* Selecao Balloon/Shine (contrato p/ menu/main) */
    CHECK(BATTLE_MENU_COUNT == 2 &&
          battle_kind_from_menu(0) == BATTLE_BALLOON &&
          battle_kind_from_menu(1) == BATTLE_SHINE &&
          battle_kind_from_menu(9) == BATTLE_BALLOON, "menu battle kind");
    CHECK(strcmp(battle_kind_name(BATTLE_SHINE), "Shine Runners") == 0,
          "nome shine");
    CHECK(battle_init(&b, battle_kind_from_menu(1), 8, -1) == 0 &&
          b.kind == BATTLE_SHINE, "shine selecionavel inicia");
    battle_shine_pickup(&b, 3);
    battle_shine_pickup(&b, 3);
    for (i = 0; i < 600; i++) battle_tick(&b);
    battle_standings(&b, order);
    CHECK(order[0] == 3, "lider shine e quem tem mais");
    CHECK(battle_hud_text(&b, 3, buf, sizeof(buf)) > 0 &&
          strstr(buf, "SHINES 2") != NULL, "hud shine: %s", buf);
    CHECK(battle_init(&b, BATTLE_BALLOON, 8, -1) == 0, "balloon");
    battle_hit(&b, 1, 0);
    battle_standings(&b, order);
    CHECK(order[7] == 1, "eliminado por ultimo");
    CHECK(battle_hud_text(&b, 0, buf, sizeof(buf)) > 0 &&
          strstr(buf, "BALOES 1+4") != NULL, "hud balloon: %s", buf);

    /* Ghost no Memory Card: pack/unpack roundtrip + substituir */
    CHECK(ghost_mc_filename(5, name, sizeof(name)) > 0 &&
          strcmp(name, "MKDSPS2/GHOST05.GHO") == 0, "nome ghost MC");
    CHECK(ghost_mc_filename(32, name, sizeof(name)) == -1, "track invalida");
    CHECK(ghost_writer_init(&w, blob, sizeof(blob), 5) == 0, "ghost w");
    for (f = 0; f <= 300; f++) {
        s32 p[3] = { (s32)(f * 50), 0, (s32)(f * 10) };
        ghost_writer_push(&w, f, p, 0);
    }
    bytes = ghost_writer_finish(&w, 300);
    packed = ghost_mc_pack(file, sizeof(file), blob, bytes, 2, 7, 3400);
    CHECK(packed == (int)(GHOST_MC_HEADER_SIZE + bytes), "pack ghost MC");
    CHECK(ghost_mc_unpack(file, (u32)packed, &track, &total, &best,
                          &character, &kart, &blob_out, &blob_len) == 0 &&
          track == 5 && total == 300 && best == 3400 &&
          character == 2 && kart == 7 && blob_len == bytes &&
          memcmp(blob_out, blob, bytes) == 0, "unpack ghost MC roundtrip");
    file[100] ^= 0xFF;
    CHECK(ghost_mc_unpack(file, (u32)packed, NULL, NULL, NULL, NULL,
                          NULL, NULL, NULL) == -1, "checksum ghost MC");
    CHECK(ghost_mc_should_replace(0, 300) == 1 &&
          ghost_mc_should_replace(300, 299) == 1 &&
          ghost_mc_should_replace(300, 300) == 0 &&
          ghost_mc_should_replace(300, 0) == 0, "substituir ghost");
    printf("Shine selecionavel + ghost MC ok: standings, HUD, roundtrip\n");
}

int main(void)
{
    test_gp();
    test_tt_ghost();
    test_vs();
    test_battle();
    test_mission_progress();
    test_shine_select_ghost_mc();
    printf("%d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
