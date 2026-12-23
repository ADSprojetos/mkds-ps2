/* pontos_host_test.c - frente 12: pontuacao/resultados no host.
 * gcc -Wall -Wextra -DMKDS_HOST_TEST -Itests/shim -Iinclude \
 *     tests/pontos_host_test.c src/menu.c src/save_mc.c src/font.c \
 *     src/modes.c src/fase6.c -o /tmp/pontos_host_test \
 *     && /tmp/pontos_host_test
 * Cobre: tabela rankpoint.rpt (GP, VS por n karts, equipes
 * equil./deseq.) conferida na ROM europeia + Mario Wiki, acumulo
 * GP/VS entre pistas, desempate original (total, humano, chegada
 * na ultima corrida), trofeu/ranking final, e a exibicao nos
 * resultados (posicao acumulada, nome, +pts da corrida, total;
 * equipes; Battle sem pts inventados). */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "modes.h"
#include "fase6.h"

/* ---- stubs gsKit (mesmo padrao do menu_host_test) ---- */
static char drawn_text[16384];
static int drawn_len;
static void drawn_reset(void) { drawn_len = 0; drawn_text[0] = 0; }
static int drawn_contains(const char *s)
{ return strstr(drawn_text, s) != NULL; }
void gsKit_prim_sprite(GSGLOBAL *gs, float x1, float y1, float x2,
                       float y2, int z, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)x2; (void)y2; (void)z;
  (void)color; }
void gsKit_prim_triangle_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                            float x2, float y2, int z2,
                            float x3, float y3, int z3, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)z1; (void)x2; (void)y2; (void)z2;
  (void)x3; (void)y3; (void)z3; (void)color; }
void gsKit_prim_line_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                        float x2, float y2, int z2, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)z1; (void)x2; (void)y2; (void)z2;
  (void)color; }
void gsKit_fontm_print_scaled(GSGLOBAL *gs, GSFONTM *font, float x,
                              float y, int z, float scale, u64 color,
                              const char *string)
{ (void)gs; (void)font; (void)x; (void)y; (void)z; (void)scale;
  (void)color;
  if (string && drawn_len < (int)sizeof(drawn_text) - 64)
      drawn_len += snprintf(drawn_text + drawn_len,
                            sizeof(drawn_text) - drawn_len,
                            "%s\n", string); }

static int checks, fails;
#define CHECK(cond, ...) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FALHOU %s:%d: ", __FILE__, __LINE__); \
                   printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* Tabelas da ROM (rankpoint.rpt) / Mario Wiki. */
static const int expect_vs[9][8] = {
    {0,0,0,0,0,0,0,0},
    {10,0,0,0,0,0,0,0},
    {10,5,0,0,0,0,0,0},
    {10,7,4,0,0,0,0,0},
    {10,7,4,1,0,0,0,0},
    {10,8,5,2,0,0,0,0},
    {10,8,6,3,1,0,0,0},
    {10,8,6,4,2,1,0,0},
    {10,8,6,4,3,2,1,0}
};

static void test_tabelas(void)
{
    int n, p;
    for (n = 1; n <= 8; n++)
        for (p = 1; p <= 8; p++) {
            CHECK(rank_points(n, p) == expect_vs[n][p - 1],
                  "rank_points(%d,%d)=%d esperado %d", n, p,
                  rank_points(n, p), expect_vs[n][p - 1]);
            CHECK(f6_rank_points(n, p) == expect_vs[n][p - 1],
                  "f6_rank_points(%d,%d)", n, p);
        }
    CHECK(gp_points_for_position(1) == 10 &&
          gp_points_for_position(2) == 8 &&
          gp_points_for_position(8) == 0 &&
          gp_points_for_position(0) == 0 &&
          gp_points_for_position(9) == 0, "tabela GP 10/8/6/4/3/2/1/0");
    /* Equipes equilibradas 4x4 e 2x2; desequilibradas 7x1/1x1. */
    CHECK(rank_points_teams(8, 1, 4, 4) == 15 &&
          rank_points_teams(8, 2, 4, 4) == 12 &&
          rank_points_teams(8, 8, 4, 4) == 0, "equipes 4x4 15/12/.../0");
    CHECK(rank_points_teams(4, 3, 2, 2) == 6 &&
          rank_points_teams(4, 4, 2, 2) == 1, "equipes 2x2 15/10/6/1");
    CHECK(rank_points_teams(8, 2, 7, 1) == 7 &&
          rank_points_teams(8, 3, 7, 1) == 2 &&
          rank_points_teams(2, 2, 1, 1) == 5,
          "equipes desequilibradas");
    CHECK(f6_rank_points_teams(8, 1, 4, 4) == 15 &&
          f6_rank_points_teams(8, 2, 7, 1) == 7,
          "f6 equipes = modes equipes");
    printf("tabelas ok: GP/VS 1..8 karts + equipes equil./deseq.\n");
}

static void test_gp_acumulo_desempate(void)
{
    GpState gp;
    int order[8];
    /* Corrida 1: kart1 vence, jogador 2o. Corrida 2: jogador
     * vence, kart1 2o. Empate 18x18: jogador na frente (bit
     * humano do desempate original). */
    static const int r1[8] = {1,0,2,3,4,5,6,7};
    static const int r2[8] = {0,1,2,3,4,5,6,7};
    CHECK(gp_init(&gp, 0, MODE_CC_150) == 0, "gp init");
    CHECK(gp_record_race(&gp, r1) == 0, "gp corrida 1");
    CHECK(gp.points[1] == 10 && gp.points[0] == 8 &&
          gp.last_points[0] == 8 && gp.last_position[0] == 2,
          "gp +pts/total corrida 1 (%d/%d)", gp.last_points[0],
          gp.points[0]);
    gp_standings(&gp, order);
    CHECK(order[0] == 1 && order[1] == 0, "lider apos corrida 1");
    CHECK(gp_record_race(&gp, r2) == 0, "gp corrida 2");
    CHECK(gp.points[0] == 18 && gp.points[1] == 18, "empate 18x18");
    gp_standings(&gp, order);
    CHECK(order[0] == 0 && order[1] == 1,
          "empate: jogador antes do CPU (desempate original)");
    /* Empate entre CPUs: melhor chegada na ultima corrida.
     * kart2: 6+6=12 (3o,3o); kart3: 4+4=8... monta empate
     * kart4 (3+3=6, 5o) x kart5 (2+2=4) nao empata; usa
     * corridas 3/4 p/ fechar a copa e conferir trofeu. */
    CHECK(gp_record_race(&gp, r2) == 0, "gp corrida 3");
    CHECK(gp_record_race(&gp, r1) == 0 && gp.done, "gp corrida 4 fecha");
    CHECK(gp.points[0] == 36 && gp.points[1] == 36,
          "total final 36x36 (%d/%d)", gp.points[0], gp.points[1]);
    gp_standings(&gp, order);
    CHECK(order[0] == 0 && gp_trophy(&gp, 0) == GP_TROPHY_GOLD &&
          gp_trophy(&gp, 1) == GP_TROPHY_SILVER,
          "ranking final/trofeu com desempate original");
    printf("GP ok: acumulo, +pts da corrida, desempate, trofeu\n");
}

static void test_gp_desempate_cpu(void)
{
    GpState gp;
    int order[8];
    /* kart1 e kart2 empatam em 14; na ultima corrida kart2
     * chegou na frente (2o contra 4o): kart2 fica acima mesmo
     * com menos vitorias (1 contra 0 nao decide no original). */
    static const int r1[8] = {1,3,4,2,0,5,6,7}; /* k1=10 k2=4 */
    static const int r2[8] = {3,2,4,1,0,5,6,7}; /* k2=+8 k1=+4 */
    gp_init(&gp, 0, MODE_CC_50);
    gp_record_race(&gp, r1);
    gp_record_race(&gp, r2);
    CHECK(gp.points[1] == 14 && gp.points[2] == 12,
          "montagem desempate cpu (%d/%d)", gp.points[1], gp.points[2]);
    /* ajusta p/ empate real: kart2 12, kart4 6+6=12, ultima
     * corrida kart4 3o, kart2 2o -> kart2 na frente */
    gp_standings(&gp, order);
    CHECK(gp.points[2] == gp.points[4], "empate kart2/kart4");
    {
        int i2 = -1, i4 = -1, i;
        for (i = 0; i < 8; i++) {
            if (order[i] == 2) i2 = i;
            if (order[i] == 4) i4 = i;
        }
        CHECK(i2 >= 0 && i2 < i4,
              "empate CPU: melhor chegada na ultima corrida na frente");
    }
    printf("GP desempate CPU ok\n");
}

static void test_vs_fase6(void)
{
    F6VsRules r;
    F6VsState vs;
    int order[8], active, i;
    static const int race[8] = {0,1,2,3,4,5,6,7};
    memset(&r, 0, sizeof(r));
    r.cc = 150; r.cpu = F6_VS_CPU_HARD;
    r.track_list = F6_VS_LIST_ORDERED;
    r.rule = F6_VS_RULE_RACE; r.rule_count = 4;
    r.teams = F6_VS_TEAMS_OFF; r.start_track = 0;
    CHECK(f6_vs_init(&vs, &r, 5) == 0, "vs init");
    for (i = 0; i < 4; i++) f6_vs_record_race(&vs, race);
    CHECK(vs.done && vs.winner == 0 && vs.points[0] == 40 &&
          vs.points[1] == 32 && vs.last_points[0] == 10 &&
          vs.last_position[1] == 2,
          "vs 8 karts acumula 40/32 (%d/%d)", vs.points[0],
          vs.points[1]);
    active = f6_vs_standings(&vs, order);
    CHECK(active == 8 && order[0] == 0 && order[7] == 7,
          "vs standings");
    /* Equipes 4x4: tabela 15/12/9/6/4/2/1/0 e total da equipe. */
    r.teams = F6_VS_TEAMS_ON; r.rule_count = 1;
    f6_vs_init(&vs, &r, 5);
    f6_vs_record_race(&vs, race);
    CHECK(vs.points[0] == 15 && vs.points[1] == 12 &&
          vs.team_points[vs.team[0]] ==
              15 + 12 + 4 + 2,
          "vs equipes 4x4: pts e total da equipe (%d/%d)",
          vs.points[0], vs.team_points[vs.team[0]]);
    /* Sem CPU: so o jogador ativo, standings retorna 1. */
    r.teams = F6_VS_TEAMS_OFF; r.cpu = F6_VS_CPU_NONE;
    r.rule = F6_VS_RULE_FREE; r.rule_count = 0;
    f6_vs_init(&vs, &r, 5);
    f6_vs_record_race(&vs, race);
    active = f6_vs_standings(&vs, order);
    CHECK(active == 1 && order[0] == 0 && vs.points[0] == 10 &&
          vs.points[1] == 0, "vs sem CPU: 1 ativo, bots sem pontos");
    /* Win Count: standings por vitorias. */
    r.cpu = F6_VS_CPU_HARD; r.rule = F6_VS_RULE_WIN; r.rule_count = 2;
    f6_vs_init(&vs, &r, 5);
    f6_vs_record_race(&vs, race);
    { static const int race2[8] = {1,0,2,3,4,5,6,7};
      f6_vs_record_race(&vs, race2); }
    CHECK(!vs.done && vs.wins[0] == 1 && vs.wins[1] == 1,
          "win count 1x1 nao termina");
    f6_vs_standings(&vs, order);
    CHECK(order[0] == 0, "win count empate: jogador na frente");
    printf("VS fase6 ok: acumulo, equipes, sem CPU, win count\n");
}

static void test_vs_modes(void)
{
    VsRules rules;
    VsState vs;
    int order[8];
    static const int race[8] = {2,0,1,3,4,5,6,7};
    memset(&rules, 0, sizeof(rules));
    rules.bot_count = 3; rules.cc = MODE_CC_100;
    rules.race_count = 2; rules.points_enabled = 1;
    CHECK(vs_init(&vs, &rules, 42) == 0, "modes vs init");
    vs_record_race(&vs, race);
    CHECK(vs.points[2] == 10 && vs.points[0] == 7 &&
          vs.last_points[0] == 7 && vs.last_position[0] == 2,
          "modes VS 4 karts usa 10/7/4/1 (%d)", vs.points[0]);
    vs_standings(&vs, order);
    CHECK(order[0] == 2 && order[1] == 0, "modes vs standings");
    printf("VS modes ok\n");
}

static void test_exibicao(void)
{
    MkdsSave save;
    MenuState st;
    GSGLOBAL gs; GSFONTM font;
    MenuResultEntry e[8];
    MenuResultInfo info;
    int i;
    save_defaults(&save);
    menu_init(&st, &save);
    memset(&gs, 0, sizeof(gs)); memset(&font, 0, sizeof(font));
    memset(e, 0, sizeof(e));
    for (i = 0; i < 8; i++) {
        e[i].character = i;
        e[i].points = 18 - i;
        e[i].race_points = 8;
        e[i].race_position = 2;
        e[i].wins = 1;
    }
    memset(&info, 0, sizeof(info));
    info.kind = MENU_RESULT_GP;
    info.race_index = 2; info.race_total = 4; info.grade = -1;
    menu_show_results_info(&st, e, 8, 0, 0, &info);
    CHECK(st.screen == MENU_ST_RESULTS &&
          st.result_info.kind == MENU_RESULT_GP, "show GP info");
    drawn_reset();
    menu_draw(&gs, &font, &st, NULL);
    CHECK(drawn_contains("Classificacao da copa"),
          "cabecalho classificacao da copa");
    CHECK(drawn_contains("+8 = 18 pts"),
          "linha com +pts da corrida e total");
    CHECK(drawn_contains("(2nd)"), "linha com chegada na corrida");
    /* VS equipes + win count */
    info.kind = MENU_RESULT_VS; info.teams = 1;
    info.team_points[0] = 31; info.team_points[1] = 29;
    info.show_wins = 0; info.series_done = 1;
    menu_show_results_info(&st, e, 8, 0, 0, &info);
    drawn_reset();
    menu_draw(&gs, &font, &st, NULL);
    CHECK(drawn_contains("Classificacao final da serie") &&
          drawn_contains("Equipe 1: 31 pts"),
          "VS final + total das equipes");
    /* Battle: sem pts inventados */
    info.kind = MENU_RESULT_BATTLE; info.teams = 0;
    info.battle_kind = 0;
    e[0].points = 3; e[0].race_points = 2; e[0].wins = 5;
    e[0].race_position = 1;
    menu_show_results_info(&st, e, 8, 0, 0, &info);
    drawn_reset();
    menu_draw(&gs, &font, &st, NULL);
    CHECK(drawn_contains("Balloon Battle") &&
          drawn_contains("3 baloes (+2)") &&
          drawn_contains("5 estouros"),
          "battle balloon sem pts inventados");
    /* Legado continua igual (generico, pts + tempo) */
    menu_show_results(&st, e, 8, 0, 3);
    CHECK(st.result_info.kind == MENU_RESULT_GENERIC &&
          st.result_trophy == 3, "legado menu_show_results intacto");
    drawn_reset();
    menu_draw(&gs, &font, &st, NULL);
    CHECK(drawn_contains("Trofeu de Ouro"), "trofeu legado exibido");
    printf("exibicao ok: GP/VS/equipes/Battle/legado\n");
}

int main(void)
{
    test_tabelas();
    test_gp_acumulo_desempate();
    test_gp_desempate_cpu();
    test_vs_fase6();
    test_vs_modes();
    test_exibicao();
    printf("pontos_host_test: %d checks, %d falhas\n", checks, fails);
    return fails ? 1 : 0;
}
