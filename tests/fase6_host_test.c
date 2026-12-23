/* fase6_host_test.c - etapa C: IA, duracoes, grade/desbloqueios,
 * VS, missoes/objetos, staff ghosts, cerimonia/creditos.
 * gcc -Wall -Wextra -Itests/shim -Iinclude tests/fase6_host_test.c \
 *     src/fase6.c src/items.c src/modes.c -lm -o /tmp/fase6_test \
 *     && /tmp/fase6_test */
#include <stdio.h>
#include <string.h>
#include "fase6.h"
#include "items.h"
#include "modes.h"

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static void test_durations(void)
{
    ItemsState st;
    ItemWorldView world;
    int i;
    CHECK(F6_STAR_FRAMES == 451, "estrela 451");
    CHECK(F6_GOLD_WINDOW_FRAMES == 450 && F6_GOLD_REUSE_DELAY == 12 &&
          F6_KINOKO_BOOST_FRAMES == 90, "dourado 450/12/90");
    CHECK(f6_thunder_shrink_frames(1) == 510 &&
          f6_thunder_shrink_frames(8) == 90 &&
          f6_thunder_shrink_frames(4) == 330, "raio por posicao");
    memset(&world, 0, sizeof(world));
    world.active_karts = 8;
    for (i = 0; i < 8; i++) world.position[i] = i + 1;
    items_init(&st, 12345, 0);
    st.karts[0].held = ITEM_LIGHTNING; st.karts[0].held_count = 1;
    items_use(&st, 0, 1, &world);
    CHECK(st.karts[1].shrink_timer == 450, "2o encolhe 450 (%d)",
          st.karts[1].shrink_timer);
    CHECK(st.karts[7].shrink_timer == 90, "8o encolhe 90");
    CHECK(st.karts[0].shrink_timer == 0, "quem usa nao encolhe");
    /* estrela: 451 frames */
    items_init(&st, 1, 0);
    st.karts[0].held = ITEM_STAR; st.karts[0].held_count = 1;
    items_use(&st, 0, 1, &world);
    CHECK(st.karts[0].star_timer == 451, "star timer 451");
    for (i = 0; i < 450; i++) items_step(&st, &world);
    CHECK(st.karts[0].star_timer == 1, "estrela ainda ativa no 450");
    items_step(&st, &world);
    CHECK(st.karts[0].star_timer == 0, "estrela acaba no 451");
    /* dourado: janela 450, reuso so apos 12 frames */
    items_init(&st, 1, 0);
    st.karts[0].held = ITEM_GOLD_MUSHROOM; st.karts[0].held_count = 1;
    items_use(&st, 0, 1, &world);
    CHECK(st.karts[0].gold_timer == 450, "janela dourado 450");
    CHECK(items_use(&st, 0, 1, &world) == 0, "reuso bloqueado <12");
    for (i = 0; i < 12; i++) items_step(&st, &world);
    CHECK(items_use(&st, 0, 1, &world) != 0, "reuso liberado aos 12");
    CHECK(st.karts[0].boost_timer == 90, "boost dourado 90");
}

static void test_ai_params(void)
{
    F6AiParam par = {6144, 478, 20480}; /* Figure-8 GP 150cc */
    s32 lim;
    CHECK(f6_ai_param_index(20, 2, 1, 0) == 19 * 12 + 2, "indice GP");
    CHECK(f6_ai_param_index(20, 2, 0, 2) == 19 * 12 + 11, "indice VS hard");
    CHECK(f6_ai_param_index(0, 0, 1, 0) == -1, "course invalido");
    CHECK(f6_ai_gap_limit(8, 8) == 0xccd &&
          f6_ai_gap_limit(8, 1) == 0, "gap table 8");
    /* teto: base 0x7800 + 6144 = 0x9000 */
    lim = f6_ai_speed_limit(&par, 0x7800, 0, 2, 2, 8, 0, 0, 0);
    CHECK(lim > 0x7800 && lim <= 0xa000, "rubber teto %x", lim);
    /* rank melhor que indice: reduz x0,90 c/ piso */
    lim = f6_ai_speed_limit(&par, 0x7800, 0x9000, 1, 5, 8, 0, 0, 0);
    CHECK(lim < 0x9000 && lim >= par.speed_limit_floor,
          "reduz adiantado %x", lim);
    /* muito atras: catch-up acima do teto base */
    lim = f6_ai_speed_limit(&par, 0x7800, 0x7800, 8, 8, 8, -4096, 0, 0);
    CHECK(lim > 0x9000 && lim <= 0xa000, "catch-up %x", lim);
    /* blooper x0,70 */
    {
        s32 a = f6_ai_speed_limit(&par, 0x7800, 0x9000, 2, 2, 8, 0, 0, 0);
        s32 b = f6_ai_speed_limit(&par, 0x7800, 0x9000, 2, 2, 8, 0, 0, 1);
        CHECK(b < a, "blooper reduz limite");
    }
    /* single CPU: adicao/2 */
    {
        s32 a = f6_ai_speed_limit(&par, 0x7800, 0, 2, 2, 8, 0, 0, 0);
        s32 b = f6_ai_speed_limit(&par, 0x7800, 0, 2, 2, 2, 0, 1, 0);
        CHECK(b <= a, "single cpu adicao menor");
    }
}

static void test_ai_table_drift_start(void)
{
    int is_cpu[8] = {0,1,1,1,1,1,1,1};
    int listed[8] = {0,1,1,0,0,0,0,0};
    int out[8], i, seen[9] = {0};
    u32 rng = 42;
    int pts[8] = {40, 20, 18, 10, 8, 6, 4, 2};
    f6_ai_assign_table_indices(is_cpu, listed, NULL, 0, F6_AI_HARD,
                               &rng, out);
    CHECK(out[1] == 1 && out[2] == 2, "listed 1/2");
    CHECK(out[0] == 8, "humano indice alto %d", out[0]);
    for (i = 0; i < 8; i++) {
        CHECK(out[i] >= 1 && out[i] <= 8 && !seen[out[i]],
              "indice unico kart %d", i);
        seen[out[i]] = 1;
    }
    /* humano >=4 pts a frente: 2o listed vira 1 */
    f6_ai_assign_table_indices(is_cpu, listed, pts, 0, F6_AI_NORMAL,
                               &rng, out);
    CHECK(out[1] == 1 && out[2] == 1, "promocao listed por pontos");
    /* troca dinamica */
    {
        int ti[8] = {8,1,2,3,4,5,6,7};
        int rank[8] = {3,5,2,1,4,6,7,8};
        CHECK(f6_ai_maybe_swap_table_index(ti, listed, rank, 0x28f) == 1 &&
              ti[1] == 2 && ti[2] == 1, "troca dinamica GP");
        CHECK(f6_ai_maybe_swap_table_index(ti, listed, rank, 0x100) == 0,
              "sem troca antes do progresso");
    }
    /* drift EPOI */
    {
        int dir, charge;
        CHECK(f6_ai_drift_from_epoi(1, &dir, &charge) == 1 &&
              dir == 1 && charge == 1, "epoi 1 esq carga");
        CHECK(f6_ai_drift_from_epoi(4, &dir, &charge) == 1 &&
              dir == -1 && charge == 0, "epoi 4 dir sem carga");
        CHECK(f6_ai_drift_from_epoi(5, &dir, &charge) == -1, "epoi 5 libera");
        CHECK(f6_ai_drift_start_limit(F6_AI_EASY, 6) == 0 &&
              f6_ai_drift_start_limit(F6_AI_HARD, 1) == 0x1000,
              "limites drift");
        CHECK(f6_ai_drift_charge_limit(F6_AI_EASY, 1) == 0,
              "easy sem carga maxima");
        CHECK(f6_ai_drift_can_start(0x6000, 0x7800, 100, 1000) == 1 &&
              f6_ai_drift_can_start(0x1000, 0x7800, 100, 1000) == 0,
              "condicao velocidade drift");
        CHECK(f6_ai_drift_should_abandon(0x1000, 0x7800, 0) == 1,
              "abandona drift lento");
    }
    /* offset lateral */
    {
        s32 off = f6_ai_side_offset_step(0, 4096, 0, 100);
        CHECK(off == 0, "offset so apos frame 180");
        off = f6_ai_side_offset_step(0, 4096, 0, 200);
        CHECK(off == 0x267, "offset walk passo %d", off);
        off = f6_ai_side_offset_step(0xb36, 4096, 0, 200);
        CHECK(off == 0xb36, "offset clamp 0,70");
        CHECK(f6_ai_side_offset_step(off, 4096, 1, 200) == 0,
              "offset zero no drift");
    }
    /* largada */
    CHECK(f6_ai_start_boost_limit(F6_AI_HARD, 3) == 0x1000 &&
          f6_ai_start_boost_limit(F6_AI_HARD, 4) == 0xccd &&
          f6_ai_start_boost_limit(F6_AI_EASY, 2) == 0, "boost largada");
    rng = 7;
    CHECK(f6_ai_start_boost_level(F6_AI_HARD, 1, &rng) == 5,
          "listed nivel maximo");
    CHECK(f6_ai_start_swing_limit(F6_AI_HARD, 8) == 0 &&
          f6_ai_start_swing_limit(F6_AI_EASY, 7) == 0x99a, "swing");
    /* recuperacao */
    {
        F6Recovery r;
        int i, stage = 0;
        f6_ai_recovery_init(&r);
        for (i = 0; i < 25; i++)
            stage = f6_ai_recovery_step(&r, 1, 0, 0);
        CHECK(stage == F6_REC_STEER_FLAT, "recuperacao steer_flat %d", stage);
        for (i = 0; i < 130; i++)
            stage = f6_ai_recovery_step(&r, 1, 0, 0);
        CHECK(stage == F6_REC_SLOW, "recuperacao slow %d", stage);
        /* frente 24: sem contato o estagio zera apos o timer de
         * 10f (nao instantaneo por andar, nao avanca sozinho) */
        for (i = 0; i < 11; i++)
            stage = f6_ai_recovery_step(&r, 0, 1, 0);
        CHECK(stage == F6_REC_NONE, "recuperacao zera sem contato");
        /* limite de curva: 5 graus = teto, 50 graus = piso */
        CHECK(f6_ai_turn_speed_limit(0x5000) == 0xa000,
              "curva 5 graus sem reducao");
        CHECK(f6_ai_turn_speed_limit(0x37000) ==
              ((0x1000 - 0x668) * 0xa000 >> 12),
              "curva 55 graus piso %x",
              f6_ai_turn_speed_limit(0x37000));
        CHECK(f6_ai_turn_speed_limit(0x1c000) < 0xa000 &&
              f6_ai_turn_speed_limit(0x1c000) >
              f6_ai_turn_speed_limit(0x37000),
              "curva 28 graus intermediario");
        f6_ai_recovery_init(&r);
        for (i = 0; i < 25 + 130; i++)
            stage = f6_ai_recovery_step(&r, 1, 0, 1);
        CHECK(stage == F6_REC_REQUEST_LINK, "battle pula slow %d", stage);
    }
}

static void test_ai_item(void)
{
    u32 rng = 99;
    int i, h;
    for (i = 0; i < 50; i++) {
        h = f6_ai_item_hold_frames(ITEM_GREEN_SHELL, F6_AI_NORMAL, &rng);
        /* timer em ticks de 8 frames (turno do kart) */
        CHECK(h >= 0 && h < 52 * 8 && h % 8 == 0,
              "timer arremessavel %d", h);
        h = f6_ai_item_hold_frames(ITEM_STAR, F6_AI_EASY, &rng);
        CHECK(h >= 0 && h < 10 * 8, "timer estrela easy %d", h);
        h = f6_ai_item_hold_frames(ITEM_MUSHROOM, F6_AI_NORMAL, &rng);
        CHECK(h >= 0 && h < 10 * 8, "timer cogumelo %d", h);
        h = f6_ai_item_hold_frames(ITEM_MUSHROOM3, F6_AI_NORMAL, &rng);
        CHECK(h >= 5 * 8 && h < 15 * 8, "timer cogumelo x3 %d", h);
        h = f6_ai_item_hold_frames(ITEM_BANANA, F6_AI_EASY, &rng);
        CHECK(h >= 15 * 8 && h < 67 * 8, "timer banana easy %d", h);
    }
    CHECK(f6_ai_item_direction(ITEM_GREEN_SHELL, 1, 8, F6_AI_NORMAL, 0) == -1,
          "1o joga tras");
    CHECK(f6_ai_item_direction(ITEM_GREEN_SHELL, 8, 8, F6_AI_NORMAL, 0) == 1,
          "ultimo joga frente");
    CHECK(f6_ai_item_direction(ITEM_BANANA, 4, 8, F6_AI_NORMAL, 0) == -1,
          "banana meio tras");
    CHECK(f6_ai_item_direction(ITEM_RED_SHELL, 4, 8, F6_AI_NORMAL, 0) == 1,
          "casco meio frente");
    CHECK(f6_ai_item_direction(ITEM_BANANA, 4, 8, F6_AI_HARD, 1) == 1,
          "hard mira alvo frente");
    {
        int rank[8] = {3,2,4,1,5,6,7,8};
        s32 dist2[8] = {0, 1000, 1000, 999999, 0, 0, 0, 0};
        s32 dot[8] = {0, 4096, -4096, 4096, 0, 0, 0, 0};
        CHECK(f6_ai_hard_target(0, rank, dist2, dot, 8) == 1,
              "alvo hard a frente");
        dist2[1] = 999999;
        CHECK(f6_ai_hard_target(0, rank, dist2, dot, 8) == 2,
              "alvo hard cai p/ tras");
    }
}

static void test_gp_grade_unlocks(void)
{
    F6GpRaceScoreInput in;
    u8 gold[4][8];
    u8 trop[4][8];
    memset(&in, 0, sizeof(in));
    in.rank_time_frames = 6930; in.elapsed_frames = 6930;
    CHECK(f6_gp_race_score(&in) == 0, "score no rank time = 0");
    in.elapsed_frames = 0; in.first_place_frames = 6930;
    in.start_boost = 1; in.mini_turbos = 10; in.item_hits_dealt = 2;
    CHECK(f6_gp_race_score(&in) == 1000 + 150 + 25 + 20 + 10,
          "score maximo termos %d", f6_gp_race_score(&in));
    in.course_contacts = 1; in.mapobj_hits = 1; in.respawns = 1;
    in.surface_count = 30;
    CHECK(f6_gp_race_score(&in) == 1205 - 20 - 30 - 70 - 10,
          "score penalidades");
    CHECK(f6_gp_grade(1000, 40) == 7 && f6_grade_stars(7) == 3, "3 estrelas");
    CHECK(f6_gp_grade(1000, 36) == 6, "2 estrelas");
    CHECK(f6_gp_grade(700, 40) == 6, "2 estrelas score");
    CHECK(f6_gp_grade(0, 40) == 3, "grade B");
    CHECK(f6_gp_grade(-1, 0) == 0, "grade E");
    memset(gold, 0, sizeof(gold));
    memset(trop, 0, sizeof(trop));
    CHECK(f6_unlocked_cups(gold, 0) ==
          ((1u<<0)|(1u<<1)|(1u<<4)|(1u<<5)), "copas sempre abertas");
    gold[0][0] = gold[0][1] = 1;
    CHECK(f6_unlocked_cups(gold, 0) & (1u << 2), "Star ouro Mush+Flower");
    CHECK(!(f6_unlocked_cups(gold, 1) & (1u << 2)), "Star so na classe");
    gold[0][2] = 1;
    CHECK(f6_unlocked_cups(gold, 0) & (1u << 3), "Special ouro Star");
    gold[0][4] = gold[0][5] = 1; gold[0][6] = 1;
    CHECK(f6_unlocked_cups(gold, 0) == 0xff, "todas copas 50cc");
    CHECK(!f6_mirror_unlocked(gold), "mirror ainda nao");
    gold[2][3] = gold[2][7] = 1;
    CHECK(f6_mirror_unlocked(gold), "mirror ouro Spec+Light 150");
    gold[0][7] = 1; gold[0][3] = 1; gold[1][7] = 1;
    CHECK(f6_unlocked_secret_chars(gold) ==
          ((1u<<8)|(1u<<9)|(1u<<10)), "Daisy/Dry/Waluigi");
    gold[3][3] = 1;
    CHECK(f6_unlocked_secret_chars(gold) & (1u << 11), "R.O.B. mirror");
    CHECK(f6_kart_appear_level(gold) == 3, "kart nivel 3");
    gold[3][7] = 1;
    CHECK(f6_kart_appear_level(gold) == 4, "kart nivel 4");
    /* staff roll */
    memset(gold, 0, sizeof(gold)); memset(trop, 0, sizeof(trop));
    trop[0][3] = trop[0][7] = 1;
    CHECK(f6_staff_roll_kind(gold, trop, 0, 3, 2) == 1, "staff roll normal");
    CHECK(f6_staff_roll_kind(gold, trop, 0, 0, 1) == 0, "sem roll Mushroom");
    memset(gold, 1, sizeof(gold));
    CHECK(f6_staff_roll_kind(gold, trop, 0, 7, 1) == 2, "staff roll true");
    /* integracao modes.c */
    {
        GpState gp;
        ModesProgress prog;
        static const int order[8] = {0,1,2,3,4,5,6,7};
        int i;
        gp_init(&gp, 0, MODE_CC_150);
        for (i = 0; i < 4; i++) gp_record_race_score(&gp, order, 300);
        CHECK(gp.points[0] == 40 && gp.score_total == 1200, "gp score acumula");
        CHECK(gp_grade(&gp) == 7 && gp_stars(&gp, 0) == 3, "gp 3 estrelas");
        modes_progress_init(&prog);
        CHECK(prog.cups_unlocked[0] ==
              ((1u<<0)|(1u<<1)|(1u<<4)|(1u<<5)), "progresso copas base");
        modes_progress_apply_gp(&prog, &gp);
        CHECK(prog.trophy[2][0] == GP_TROPHY_GOLD &&
              prog.stars[2][0] == 3, "progresso trofeu/estrelas");
        CHECK(!(prog.cups_unlocked[2] & (1u << 2)),
              "Star exige Flower tambem");
    }
}

static void test_vs(void)
{
    F6VsRules r;
    F6VsState vs;
    static const int order[8] = {0,1,2,3,4,5,6,7};
    int i;
    memset(&r, 0, sizeof(r));
    r.cc = 150; r.cpu = F6_VS_CPU_HARD; r.track_list = F6_VS_LIST_ORDERED;
    r.rule = F6_VS_RULE_RACE; r.rule_count = 4; r.teams = F6_VS_TEAMS_OFF;
    r.start_track = 30;
    CHECK(f6_vs_rules_valid(&r), "regras VS validas");
    r.rule = F6_VS_RULE_WIN; r.rule_count = 11;
    CHECK(!f6_vs_rules_valid(&r), "win count max 10");
    r.rule = F6_VS_RULE_RACE; r.rule_count = 4;
    CHECK(f6_vs_init(&vs, &r, 5) == 0 && vs.current_track == 30, "vs init");
    for (i = 0; i < 4; i++) f6_vs_record_race(&vs, order);
    CHECK(vs.done && vs.winner == 0 && vs.points[0] == 40, "vs race count");
    CHECK(vs.points[1] == 32, "vs pontos rankpoint");
    /* win count + equipes */
    r.rule = F6_VS_RULE_WIN; r.rule_count = 2; r.teams = F6_VS_TEAMS_ON;
    r.track_list = F6_VS_LIST_SINGLE; r.start_track = 5;
    f6_vs_init(&vs, &r, 5);
    CHECK(f6_vs_is_teammate(&vs, 0, 1) == 1 &&
          f6_vs_is_teammate(&vs, 0, 2) == 0, "equipes 4x4");
    f6_vs_record_race(&vs, order);
    CHECK(!vs.done && vs.current_track == 5, "pista unica repete");
    f6_vs_record_race(&vs, order);
    CHECK(vs.done && vs.winner == vs.team[0], "win count equipe");
    /* sem CPU + embaralhada */
    r.cpu = F6_VS_CPU_NONE; r.rule = F6_VS_RULE_FREE; r.rule_count = 0;
    r.teams = F6_VS_TEAMS_OFF; r.track_list = F6_VS_LIST_SHUFFLED;
    f6_vs_init(&vs, &r, 123);
    CHECK(f6_vs_bot_count(&vs) == 0, "sem CPU");
    {
        int seen[33] = {0}, ok = 1;
        for (i = 0; i < 33; i++) {
            if (vs.shuffled[i] < 0 || vs.shuffled[i] > 31) ok = 0;
            seen[vs.shuffled[i]]++;
        }
        CHECK(ok, "lista embaralhada 33 posicoes");
        f6_vs_record_race(&vs, order);
        CHECK(!vs.done, "free nao termina");
    }
    CHECK(f6_rank_points(8, 1) == 10 && f6_rank_points(8, 8) == 0 &&
          f6_rank_points(2, 2) == 5 && f6_rank_points(5, 4) == 2,
          "rankpoint.rpt da ROM");
}

static void test_mission(void)
{
    F6MissionScoreInput in;
    MissionState m;
    memset(&in, 0, sizeof(in));
    in.time_score_frames = 3600; in.score_weight = 50;
    in.elapsed_frames = 1600;
    CHECK(f6_mission_score(&in) == 100, "score missao tempo");
    CHECK(f6_mission_grade(100) == 7 && f6_mission_grade(99) == 6 &&
          f6_mission_grade(0) == 3 && f6_mission_grade(-1) == 2,
          "grade missao");
    /* Fase 12: mapeamento grade->letra/estrelas original
     * (cup_records.c + GradeStrings LVsel/MSsel): score
     * <0=C, 0..49=B, 50..69=A, 70..89=1*, 90..99=2*, >=100=3*;
     * save guarda grade-1 (1..6) sem mudar o formato. */
    {
        static const int scores[6] = {-1, 0, 50, 70, 90, 100};
        static const char *labels[6] = {"C", "B", "A",
                                        "1*", "2*", "3*"};
        int ok = 1, i;
        for (i = 0; i < 6; i++) {
            int g = f6_mission_grade(scores[i]);
            if (g != i + 2 ||
                strcmp(f6_mission_grade_label(g), labels[i]) ||
                f6_mission_grade_stars(g) != (i < 3 ? 0 : i - 2) ||
                f6_mission_save_slot(g) != i + 1 ||
                f6_mission_grade_from_save(i + 1) != g)
                ok = 0;
        }
        CHECK(ok, "missao score->grade->letra/estrela/save C..3*");
        CHECK(f6_mission_grade(49) == 3 &&
              f6_mission_grade(69) == 4 &&
              f6_mission_grade(89) == 5,
              "missao fronteiras B/A/1*");
        CHECK(f6_mission_grade_label(0) &&
              !strcmp(f6_mission_grade_label(0), "E") &&
              !strcmp(f6_mission_grade_label(1), "D") &&
              f6_mission_grade_label(8) == NULL &&
              f6_mission_save_slot(0) == 0 &&
              f6_mission_grade_from_save(0) == 0 &&
              f6_mission_grade_from_save(7) == 0,
              "missao E/D inalcancaveis + invalidos sem nota");
        /* Nota da fase (LVsel): minimo original das 9. */
        {
            u8 all_a[9] = {3,3,3,3,3,3,3,3,3};
            u8 one_c[9] = {6,6,6,6,6,6,6,6,1};
            u8 no_boss[9] = {6,6,6,6,6,6,6,6,0};
            u8 gap_mid[9] = {6,6,0,3,3,3,3,3,3};
            u8 empty[9] = {0,0,0,0,0,0,0,0,0};
            CHECK(f6_mission_level_grade(all_a) == 4 &&
                  f6_mission_level_grade(one_c) == 2 &&
                  f6_mission_level_grade(no_boss) == 0 &&
                  f6_mission_level_grade(empty) == 0,
                  "LVsel nota da fase = minimo (chefe sem nota=0)");
            CHECK(f6_mission_level_grade(gap_mid) == 4,
                  "LVsel particularidade original: buraco no meio "
                  "vale o minimo depois dele");
        }
    }
    in.item_hits_received = 1; in.course_contacts = 1;
    in.mapobj_hits = 1; in.respawns = 1;
    CHECK(f6_mission_score(&in) == 100 - 5 - 5 - 10 - 20,
          "score missao penalidades");
    CHECK(mission_init(&m, 1, 0) == 0, "mission init");
    m.elapsed_frames = 0;
    m.count = m.def.target;
    mission_event(&m, 0);
    /* evento com amount 0 nao fecha se objetivo e posicao; forca
     * pelo caminho de sucesso via count+evento quando aplicavel */
    if (m.status != MISSION_SUCCESS) {
        m.count = 0;
        mission_event(&m, m.def.target);
    }
    CHECK(m.status == MISSION_SUCCESS && m.grade >= 2 &&
          m.stars == f6_mission_grade_stars(m.grade),
          "missao grade/estrela %d/%d", m.grade, m.stars);
    /* objetos MK2O sintetico: moeda, 2 portoes, chefe, placa */
    {
        u8 buf[32 + 5 * 48];
        F6MissionWorld w;
        s32 pos[3] = {0, 0, 0};
        int kinds[5] = {104, 110, 110, 501, 345};
        int i, ev;
        memset(buf, 0, sizeof(buf));
        memcpy(buf, "MK2O", 4);
        buf[8] = 5;
        for (i = 0; i < 5; i++) {
            u8 *r = buf + 32 + i * 48;
            s32 x = i * 4096 * 4;
            memcpy(r, &x, 4);
            r[20] = kinds[i] & 0xff; r[21] = kinds[i] >> 8;
        }
        CHECK(f6_mission_world_load(&w, buf, sizeof(buf)) == 0 &&
              w.coins_total == 1 && w.gates_total == 2 &&
              w.bosses_total == 1, "mk2o parse");
        ev = f6_mission_world_touch(&w, pos, 4096);
        CHECK((ev & F6_MEV_COIN) && w.coins_got == 1, "coleta moeda");
        pos[0] = 2 * 4096 * 4; /* portao 2 antes do 1: nao conta */
        ev = f6_mission_world_touch(&w, pos, 4096);
        CHECK(!(ev & F6_MEV_GATE) && w.gates_passed == 0,
              "portao fora de ordem nao conta");
        pos[0] = 4096 * 4;
        ev = f6_mission_world_touch(&w, pos, 4096);
        CHECK((ev & F6_MEV_GATE) && w.gates_passed == 1, "portao 1");
        pos[0] = 2 * 4096 * 4;
        f6_mission_world_touch(&w, pos, 4096);
        CHECK(w.gates_passed == 2, "portao 2 na ordem");
        pos[0] = 3 * 4096 * 4;
        ev = f6_mission_world_touch(&w, pos, 4096);
        CHECK((ev & F6_MEV_BOSS) && w.bosses_hit == 1, "chefe acertado");
        ev = f6_mission_world_touch(&w, pos, 4096);
        CHECK(!(ev & F6_MEV_BOSS) && w.bosses_hit == 1,
              "toque no chefe nao conta por frame");
        pos[0] = 4 * 4096 * 4;
        ev = f6_mission_world_touch(&w, pos, 4096);
        CHECK(ev & F6_MEV_SIGN, "placa");
        CHECK(!w.spawn_valid, "mk2o v1 sem spawn");
    }
    /* MK2O v3 (fase 10): trailer spawn KTPS apos grupos/pontos */
    {
        u8 buf[32 + 48 + 8 + 20 + 16];
        F6MissionWorld w;
        s32 spawn[3] = {0, 37 * 4096 + 2048, 42600};
        s32 yaw = 180 * 4096;
        memset(buf, 0, sizeof(buf));
        memcpy(buf, "MK2O", 4);
        buf[4] = 3; buf[8] = 1; buf[12] = 1; buf[16] = 1;
        buf[32 + 20] = 501 & 0xff; buf[32 + 21] = 501 >> 8;
        buf[32 + 48 + 4] = 1;              /* grupo: start0 count1 */
        memcpy(buf + 32 + 48 + 8 + 20, spawn, 12);
        memcpy(buf + 32 + 48 + 8 + 20 + 12, &yaw, 4);
        CHECK(f6_mission_world_load(&w, buf, sizeof(buf)) == 0 &&
              w.spawn_valid && w.spawn[1] == spawn[1] &&
              w.spawn[2] == 42600 && w.spawn_yaw_deg == yaw &&
              w.groups == 1 && w.points_count == 1,
              "mk2o v3 spawn KTPS");
        /* v3 truncado nao quebra nem inventa spawn */
        CHECK(f6_mission_world_load(&w, buf, sizeof(buf) - 8) == 0 &&
              !w.spawn_valid, "mk2o v3 truncado sem spawn");
    }
}

static void test_staff_ghost(void)
{
    static u8 buf[4096];
    F6StaffGhostInfo info;
    u32 w1, w2;
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "NKDG", 4);
    /* char 0, kart 0, course 20, ano 5, mes 10, dia 15 */
    w1 = 0 | (0 << 4) | (20 << 10) | (5 << 16) | (10 << 23) | (15 << 27);
    memcpy(buf + 4, &w1, 4);
    /* filled, minuto 1, segundo 36, ms 481 */
    w2 = 1 | (1 << 8) | (36 << 15) | (481 << 22);
    memcpy(buf + 8, &w2, 4);
    /* volta 0: 0:32.160 empacotada BE 3 bytes */
    {
        u32 v = (0 << 17) | (32 << 10) | 160;
        buf[0x20] = v >> 16; buf[0x21] = v >> 8; buf[0x22] = v;
    }
    /* RLE: 4 pares, 100+50+10+1 frames */
    buf[0x230] = 8;
    buf[0x234] = 1;    buf[0x235] = 100; /* A */
    buf[0x236] = 1|32; buf[0x237] = 50;  /* A+direita */
    buf[0x238] = 1|4;  buf[0x239] = 10;  /* A+drift */
    buf[0x23a] = 8;    buf[0x23b] = 1;   /* item */
    CHECK(f6_staff_ghost_parse(buf, sizeof(buf), &info) == 0,
          "ghost parse");
    CHECK(info.course_id == 20 && info.filled == 1 &&
          info.total_ms == 96481, "ghost header %d %d",
          info.course_id, info.total_ms);
    CHECK(info.lap_ms[0] == 32160, "ghost volta %d", info.lap_ms[0]);
    CHECK(info.total_frames == 161, "ghost frames RLE");
    CHECK(f6_staff_ghost_keys_at(buf, sizeof(buf), 0) == 1, "teclas f0");
    CHECK(f6_staff_ghost_keys_at(buf, sizeof(buf), 120) == (1|32),
          "teclas f120");
    CHECK(f6_staff_ghost_keys_at(buf, sizeof(buf), 160) == 8, "teclas f160");
    CHECK(f6_staff_ghost_keys_at(buf, sizeof(buf), 161) == -1, "fim ghost");
    CHECK(f6_staff_ghost_unlocked(104198, 104199) == 1 &&
          f6_staff_ghost_unlocked(104199, 104199) == 0,
          "desbloqueio estrito");
    buf[0] = 'X';
    CHECK(f6_staff_ghost_parse(buf, sizeof(buf), &info) == -1,
          "magic invalido");
}

static void test_award_credits(void)
{
    CHECK(f6_award_char_y_offset(0, 0) == 0x7000, "offset personagem");
    CHECK(f6_award_kart_y_offset(35) == 0x7ae, "offset kart");
    CHECK(strcmp(f6_award_trophy_model(0, 3), "T_kino_a") == 0 &&
          strcmp(f6_award_trophy_model(7, 1), "T_thun_c") == 0,
          "modelo trofeu");
    CHECK(f6_award_phase(0) == F6_SCENE_AWARD_ENTER &&
          f6_award_phase(F6_AWARD_ENTER_FRAMES) == F6_SCENE_AWARD_TROPHY &&
          f6_award_phase(F6_AWARD_TOTAL_FRAMES) == F6_SCENE_DONE,
          "fases cerimonia");
    CHECK(F6_INTRO_FRAMES == 180, "intro 180");
    CHECK(f6_credits_line(0, 10) == 0 &&
          f6_credits_line(90, 10) == 1 &&
          f6_credits_line(900, 10) == -1, "creditos rolagem");
    CHECK(F6_AWARD_TOTAL_FRAMES == 1381, "award encerra >0x564");
}

static void test_boss(void)
{
    F6BossState b;
    s32 home[3] = {0, 0, 0};
    s32 kart[3] = {20 * 4096, 0, 0};
    int i, ev = 0, saw;
    CHECK(f6_boss_def(501)->counter_limit == 1 &&
          f6_boss_def(502)->counter_limit == 3 &&
          f6_boss_def(509)->counter_limit == 3 &&
          f6_boss_def(999) == NULL, "HP dos chefes do .prm");
    CHECK(f6_boss_kind_for_level(4) == 509 &&
          f6_boss_kind_for_level(8) == 0, "chefe por nivel");

    /* bomb king: hit -> bounce -> stopped; 3 hits derrotam */
    f6_boss_init(&b, 504, home, 0);
    ev = f6_boss_update(&b, kart, 0, 1);
    CHECK((ev & F6_BEV_HIT_COUNTED) && b.hits == 1 &&
          b.script == F6_BSCRIPT_BOUNCE, "bomb hit 1 bounce");
    ev = f6_boss_update(&b, kart, 0, 1);
    CHECK(!(ev & F6_BEV_HIT_COUNTED) && b.hits == 1,
          "cooldown do hit");
    saw = 0;
    for (i = 0; i < 400; i++) {
        f6_boss_update(&b, kart, 0, 0);
        if (b.script == F6_BSCRIPT_STOPPED) saw = 1;
    }
    CHECK(saw, "bomb quica e para (stopped)");
    f6_boss_update(&b, kart, 0, 1);
    for (i = 0; i < 400; i++) f6_boss_update(&b, kart, 0, 0);
    ev = f6_boss_update(&b, kart, 0, 1);
    CHECK((ev & F6_BEV_DEFEATED) && b.state == F6_BOSS_DEFEATED,
          "bomb derrotado com 3 hits");

    /* bomb king: anel de bombas apos walk (random 2/3) ou
     * chase+stored; em 3000 frames arremessa e explode */
    f6_boss_init(&b, 504, home, 0);
    kart[0] = 30 * 4096;
    saw = 0;
    for (i = 0; i < 3000 && !saw; i++) {
        ev = f6_boss_update(&b, kart, 0, 0);
        if (ev & F6_BEV_THREW_BOMBS) saw = 1;
    }
    CHECK(saw, "bomb arremessa bombas (anel/stored)");
    saw = 0;
    for (i = 0; i < 2000 && !saw; i++) {
        ev = f6_boss_update(&b, kart, 0, 0);
        if (ev & F6_BEV_BOMB_EXPLODED) saw = 1;
    }
    CHECK(saw, "bomba explode no timer do .prm");

    /* donketu: item nao conta; boost lanca e pouso conta
     * (fallback sem agua); com agua, so conta caindo nela */
    f6_boss_init(&b, 501, home, 0);
    kart[0] = 4096;
    ev = f6_boss_update(&b, kart, 0, 1);
    CHECK(!(ev & F6_BEV_HIT_COUNTED), "donketu ignora item");
    kart[0] = 20 * 4096;
    for (i = 0; i < 70; i++) f6_boss_update(&b, kart, 0, 0);
    kart[0] = b.pos[0] + 4096; kart[2] = b.pos[2];
    ev = f6_boss_update(&b, kart, 1, 0);
    CHECK(b.script == F6_BSCRIPT_LAUNCHED, "donketu lancado");
    saw = 0;
    for (i = 0; i < 200; i++) {
        ev = f6_boss_update(&b, kart, 1, 0);
        if (ev & F6_BEV_DEFEATED) saw = 1;
    }
    CHECK(saw && b.hits == 1, "donketu derrotado com 1 (fallback)");
    /* king ice com agua: 3 quedas na agua */
    f6_boss_init(&b, 502, home, 0);
    f6_boss_set_environment(&b, 0, -20 * 4096, 1);
    for (i = 0; i < 70; i++) {
        kart[0] = 40 * 4096; kart[2] = 0;
        f6_boss_update(&b, kart, 0, 0);
    }
    CHECK(b.pos[2] > 0 || b.pos[0] != 0, "king ice se move");
    b.pos[0] = 0; b.pos[2] = 0; b.pos[1] = 0;
    b.script = F6_BSCRIPT_WALK; b.script_timer = 0;
    b.hit_cooldown = 0;
    kart[0] = 4096; kart[2] = 0;
    f6_boss_update(&b, kart, 1, 0);
    saw = 0;
    for (i = 0; i < 400; i++) {
        ev = f6_boss_update(&b, kart, 1, 0);
        if (ev & F6_BEV_IN_WATER) saw = 1;
        if (b.script == F6_BSCRIPT_WALK) break;
    }
    CHECK(saw && b.hits == 1, "ice contou queda na agua (%d)", b.hits);

    /* kuriking: path value>=200 cresce, >=1 arremessa */
    {
        F6BossPathPoint pts[2];
        memset(pts, 0, sizeof(pts));
        pts[0].pos[2] = 5 * 4096; pts[0].value = 200;
        pts[0].percent = 4096;
        pts[1].pos[2] = 60 * 4096; pts[1].value = 3;
        pts[1].percent = 4096;
        f6_boss_init(&b, 503, home, 0);
        f6_boss_set_path(&b, pts, 2);
        kart[0] = 100 * 4096; kart[2] = 0;
        saw = 0;
        for (i = 0; i < 2000 && !saw; i++) {
            ev = f6_boss_update(&b, kart, 0, 0);
            if (ev & F6_BEV_GREW) saw = 1;
        }
        CHECK(saw, "kuriking cresce no value 200");
        for (i = 0; i < 300; i++) f6_boss_update(&b, kart, 0, 0);
        CHECK(b.scale_fx == 8192 && b.counter == 1,
              "kuriking escala dobrou (%d)", b.scale_fx);
        saw = 0;
        for (i = 0; i < 4000 && !saw; i++) {
            ev = f6_boss_update(&b, kart, 0, 0);
            if (ev & F6_BEV_THREW_BOMBS) saw = 1;
        }
        CHECK(saw, "kuriking arremessa no value 3");
    }

    /* fase 10: leque do kuriking exato (rotacao 6371/bomba,
     * raio 286720 fx12 mundo = 17920 fx32) + giro angular
     * com teto anglePerCall + raio de explosao 69,60 mundo */
    {
        int nact = 0;
        s64 d2;
        f6_boss_init(&b, 503, home, 0);   /* dir (0,4096) = +z */
        b.script = F6_BSCRIPT_THROW_RING;
        b.script_timer = 14; b.throw_count = 5; b.speed = 0;
        kart[0] = 200 * 4096; kart[2] = 0;
        ev = f6_boss_update(&b, kart, 0, 0);
        CHECK((ev & F6_BEV_THREW_BOMBS) != 0, "leque arremessou");
        for (i = 0; i < F6_BOSS_MAX_BOMBS; i++) {
            if (!b.bombs[i].active) continue;
            nact++;
            d2 = (s64)b.bombs[i].pos[0] * b.bombs[i].pos[0] +
                 (s64)b.bombs[i].pos[2] * b.bombs[i].pos[2];
            CHECK(d2 > (s64)17500 * 17500 &&
                  d2 < (s64)18300 * 18300,
                  "bomba %d no raio 17920 (%d,%d)", i,
                  b.bombs[i].pos[0], b.bombs[i].pos[2]);
        }
        CHECK(nact == 5, "leque com 5 bombas (%d)", nact);
        /* i=2 no centro (+z), i=0/i=4 a -/+70 graus */
        CHECK(b.bombs[2].pos[0] > -200 && b.bombs[2].pos[0] < 200 &&
              b.bombs[2].pos[2] > 17500, "centro do leque +z");
        CHECK(b.bombs[0].pos[0] < -16000 &&
              b.bombs[0].pos[2] > 5500 && b.bombs[0].pos[2] < 6800,
              "ponta esq -70 graus (%d,%d)",
              b.bombs[0].pos[0], b.bombs[0].pos[2]);
        CHECK(b.bombs[4].pos[0] > 16000 &&
              b.bombs[4].pos[2] > 5500 && b.bombs[4].pos[2] < 6800,
              "ponta dir +70 graus (%d,%d)",
              b.bombs[4].pos[0], b.bombs[4].pos[2]);
        /* giro: FACE_KART teto 1820/65536 volta = 10 graus */
        f6_boss_init(&b, 503, home, 0);
        b.script = F6_BSCRIPT_FACE_KART; b.script_timer = 0;
        b.speed = 0;
        kart[0] = 100 * 4096; kart[2] = 0;
        f6_boss_update(&b, kart, 0, 0);
        CHECK(b.dir[0] > 650 && b.dir[0] < 770 && b.dir[1] > 3950,
              "giro de 10 graus/frame (%d,%d)", b.dir[0], b.dir[1]);
        /* explosao: 4,2 unid pega, 4,6 nao (raio 4,35) */
        f6_boss_init(&b, 504, home, 0);
        b.bombs[0].active = 1; b.bombs[0].timer = 1;
        b.bombs[0].kind = 0;
        kart[0] = 17203; kart[2] = 0;      /* 4,2 unidades */
        ev = f6_boss_update(&b, kart, 0, 0);
        CHECK((ev & F6_BEV_BOMB_EXPLODED) &&
              (ev & F6_BEV_HIT_KART), "explosao pega a 4,2 unid");
        f6_boss_init(&b, 504, home, 0);
        b.bombs[0].active = 1; b.bombs[0].timer = 1;
        b.bombs[0].kind = 0;
        kart[0] = 18841; kart[2] = 0;      /* 4,6 unidades */
        ev = f6_boss_update(&b, kart, 0, 0);
        CHECK((ev & F6_BEV_BOMB_EXPLODED) &&
              !(ev & F6_BEV_HIT_KART), "explosao nao pega a 4,6");
    }

    /* hanachan: segmentos atras, sem HP, baloes reduzem */
    f6_boss_init(&b, 508, home, 0);
    kart[0] = 100 * 4096; kart[2] = 0;
    for (i = 0; i < 240; i++) ev = f6_boss_update(&b, kart, 0, 1);
    CHECK(b.state != F6_BOSS_DEFEATED && b.pos[2] > 0,
          "hanachan corre, sem HP");
    CHECK(b.seg_pos[0][2] < b.pos[2] &&
          b.seg_pos[3][2] < b.seg_pos[0][2],
          "segmentos atras da cabeca");
    {
        F6BossState b2;
        f6_boss_init(&b2, 508, home, 0);
        f6_boss_set_balloons(&b2, 1);
        for (i = 0; i < 240; i++) f6_boss_update(&b2, kart, 0, 0);
        CHECK(b2.pos[2] < b.pos[2],
              "hanachan mais lenta com 1 balao (%d<%d)",
              b2.pos[2], b.pos[2]);
    }

    /* iwante: mao aproxima, cai (slam), alterna; 3 hits */
    f6_boss_init(&b, 507, home, 0);
    kart[0] = 5 * 4096; kart[2] = 0;
    saw = 0;
    for (i = 0; i < 3000 && !saw; i++) {
        ev = f6_boss_update(&b, kart, 0, 0);
        if (ev & F6_BEV_SLAM) saw = 1;
    }
    CHECK(saw, "iwante slam pousa");
    CHECK(b.hand_pos[0][0] != b.hand_pos[1][0] ||
          b.hand_pos[0][2] != b.hand_pos[1][2], "duas maos");
    b.hit_cooldown = 0;
    ev = f6_boss_update(&b, kart, 0, 1);
    CHECK((ev & F6_BEV_HIT_COUNTED) && b.hits == 1, "iwante hit 1");
    for (i = 0; i < 70; i++) f6_boss_update(&b, kart, 0, 0);
    b.hit_cooldown = 0;
    f6_boss_update(&b, kart, 0, 1);
    CHECK(b.hits == 2 && b.repeats == 5,
          "iwante hit 2 -> repeats 5");
    for (i = 0; i < 70; i++) f6_boss_update(&b, kart, 0, 0);
    b.hit_cooldown = 0;
    ev = f6_boss_update(&b, kart, 0, 1);
    CHECK((ev & F6_BEV_DEFEATED) && b.hits == 3,
          "iwante derrotado com 3");

    /* teresa: escondida c/ timer alto, alpha sobe, rouba 10,
     * devolve ao apanhar */
    f6_boss_init(&b, 509, home, 0);
    kart[0] = 4096; kart[2] = 0;
    for (i = 0; i < 30; i++) f6_boss_update(&b, kart, 0, 0);
    CHECK(b.alpha_fx < 31 * 4096, "teresa some (alpha cai)");
    f6_boss_set_mission_timer(&b, 300);
    f6_boss_update(&b, kart, 0, 0);
    CHECK(b.script == F6_BSCRIPT_WALK, "teresa aparece timer<360");
    f6_boss_set_mission_timer(&b, 100);
    saw = 0;
    for (i = 0; i < 600 && !saw; i++) {
        kart[0] = b.pos[0] + 4096; kart[2] = b.pos[2];
        ev = f6_boss_update(&b, kart, 0, 0);
        if (ev & F6_BEV_STOLE_COINS) saw = 1;
    }
    CHECK(saw && b.coins_held == 10, "teresa rouba 10");
    for (i = 0; i < 70; i++) f6_boss_update(&b, kart, 0, 0);
    b.hit_cooldown = 0;
    ev = f6_boss_update(&b, kart, 0, 1);
    CHECK((ev & F6_BEV_RETURNED_COINS) && b.coins_held == 0,
          "teresa devolve ao apanhar");
}

static void test_award_cam(void)
{
    /* MK2C sintetico: 2 entries (kind 3 curva, kind 0 estatica)
     * + grupo de 4 pontos em reta. */
    static u8 buf[32 + 2 * 76 + 8 + 4 * 12];
    F6AwardCam cam;
    F6AwardCamFrame fr;
    s32 karts[3][3] = {{0, 0, 0}, {4096, 0, 0}, {8192, 0, 0}};
    int i;
    memset(buf, 0, sizeof(buf));
    memcpy(buf, "MK2C", 4);
    buf[8] = 2; buf[12] = 4; buf[16] = 1;
    for (i = 0; i < 2; i++) {
        u8 *r = buf + 32 + i * 76;
        s32 look_end_z = 2 * 256;   /* segue 2o colocado */
        r[62] = i == 0 ? 3 : 0;     /* kind */
        r[64] = 0;                  /* group 0 */
        r[66] = 56;                 /* curve/frame */
        r[70] = 100;                /* frames */
        r[72] = i == 0 ? 2 : 0xff;  /* next */
        r[73] = i == 0 ? 0 : 0xff;
        r[74] = i == 0 ? 1 : 0;     /* chain_start */
        r[75] = i == 0 ? 0 : 1;     /* shake = strip */
        memcpy(r + 44, &look_end_z, 4);
    }
    buf[32 + 2 * 76 + 4] = 4;       /* grupo: start 0, count 4 */
    for (i = 0; i < 4; i++) {
        s32 x = i * 10 * 4096;
        memcpy(buf + 32 + 2 * 76 + 8 + i * 12, &x, 4);
    }
    CHECK(f6_award_cam_load(&cam, buf, sizeof(buf)) == 0 &&
          cam.entry_count == 2 && cam.point_count == 4,
          "mk2c parse");
    CHECK(f6_award_cam_at(&cam, 0, karts, &fr) == 0 &&
          fr.entry == 0 && !fr.strip_enabled, "cam entry 0");
    CHECK(f6_award_cam_at(&cam, 50, karts, &fr) == 0 &&
          fr.pos[0] > 0, "curva B-spline anda (%d)", fr.pos[0]);
    /* next=2 fora da cadeia sintetica: frame 100 nao resolve;
     * ajusta next p/ 1 e confere entry estatica + strip */
    cam.entries[0].next = 1;
    CHECK(f6_award_cam_at(&cam, 150, karts, &fr) == 0 &&
          fr.entry == 1 && fr.strip_enabled && fr.followed == 2 &&
          fr.look_at[0] == 4096, "cam segue 2o, strip ligado");
    CHECK(f6_award_cam_at(&cam, 9999, karts, &fr) == -1,
          "fora da cadeia = fallback");
}

int main(void)
{
    test_durations();
    test_ai_params();
    test_ai_table_drift_start();
    test_ai_item();
    test_gp_grade_unlocks();
    test_vs();
    test_mission();
    test_staff_ghost();
    test_award_credits();
    test_boss();
    test_award_cam();
    printf("fase6_host_test: %d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
