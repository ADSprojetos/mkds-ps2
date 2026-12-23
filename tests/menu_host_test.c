/* menu_host_test.c - menus + save v2 no host (gcc x86, sem PS2).
 * gcc -Wall -Wextra -DMKDS_HOST_TEST -Itests/shim -Iinclude \
 *     tests/menu_host_test.c src/menu.c src/save_mc.c src/font.c \
 *     -o /tmp/menu_host_test && /tmp/menu_host_test
 * Cobre: navegacao titulo->GP->cc->personagem->kart->copa->START_RACE,
 * regras do VS (motor/CPU/lista/regra/contagem/equipes -> config),
 * voltar com Triangulo, item bloqueado, repeticao D-Pad/analogico,
 * emblema (desenha, empacota, salva), opcoes, recordes, resultados,
 * save v2 roundtrip, migracao v1, checksum adulterado, e desenho de
 * todas as telas via shim gsKit (conta primitivas/textos). */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "mkds_font.h"

/* ---- stubs gsKit (shim): so contam chamadas ---- */
static int prim_count, text_count;
/* Fase 12: captura os textos desenhados p/ provar exibicao. */
static char drawn_text[16384];
static int drawn_len;
static void drawn_reset(void) { drawn_len = 0; drawn_text[0] = 0; }
static int drawn_contains(const char *s)
{ return strstr(drawn_text, s) != NULL; }
void gsKit_prim_sprite(GSGLOBAL *gs, float x1, float y1, float x2,
                       float y2, int z, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)x2; (void)y2; (void)z;
  (void)color; prim_count++; }
void gsKit_prim_triangle_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                            float x2, float y2, int z2,
                            float x3, float y3, int z3, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)z1; (void)x2; (void)y2; (void)z2;
  (void)x3; (void)y3; (void)z3; (void)color; prim_count++; }
void gsKit_prim_line_3d(GSGLOBAL *gs, float x1, float y1, int z1,
                        float x2, float y2, int z2, u64 color)
{ (void)gs; (void)x1; (void)y1; (void)z1; (void)x2; (void)y2; (void)z2;
  (void)color; prim_count++; }
void gsKit_fontm_print_scaled(GSGLOBAL *gs, GSFONTM *font, float x,
                              float y, int z, float scale, u64 color,
                              const char *string)
{ (void)gs; (void)font; (void)x; (void)y; (void)z; (void)scale;
  (void)color; text_count++;
  if (string && drawn_len < (int)sizeof(drawn_text) - 64)
      drawn_len += snprintf(drawn_text + drawn_len,
                            sizeof(drawn_text) - drawn_len,
                            "%s\n", string); }

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; \
    printf("FALHOU: "); printf(__VA_ARGS__); printf("\n"); } \
    else { printf("ok: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Um frame com botao apertado (borda + segurado), depois solta. */
static MenuAction tap(MenuState *st, u16 btn)
{
    MenuAction a = menu_update_ex(st, btn, btn, 0.0f, 0.0f);
    menu_update_ex(st, 0, 0, 0.0f, 0.0f);
    return a;
}

int main(void)
{
    MkdsSave save;
    save_defaults(&save);
    MenuState st;
    menu_init(&st, &save);

    /* ---- navegacao completa ate START_RACE (GP) ---- */
    CHECK(st.screen == MENU_ST_TITLE, "comeca no TITULO");
    tap(&st, MENU_BTN_START);
    CHECK(st.screen == MENU_ST_MAIN, "START -> MENU PRINCIPAL");
    tap(&st, MENU_BTN_CIRCLE); /* Single Player */
    CHECK(st.screen == MENU_ST_MODE, "Single Player -> MODO");
    tap(&st, MENU_BTN_CIRCLE); /* Grand Prix */
    CHECK(st.screen == MENU_ST_CC, "Grand Prix -> CILINDRADA");
    /* Fase 19: cilindrada e' grade 2x2 (50/100, 150/Mirror) */
    tap(&st, MENU_BTN_RIGHT);
    CHECK(st.cursor == MKDS_CC_100, "grade cc: direita = 100cc");
    tap(&st, MENU_BTN_LEFT);
    tap(&st, MENU_BTN_DOWN); /* 150cc */
    CHECK(st.cursor == MKDS_CC_150, "cursor em 150cc");
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_CHARACTER, "150cc -> PERSONAGEM");
    tap(&st, MENU_BTN_RIGHT); /* Luigi */
    tap(&st, MENU_BTN_DOWN);  /* Toad (grade 4 colunas) */
    CHECK(st.cursor == 5, "grade: Luigi+baixo = Donkey Kong (5), veio %d",
          st.cursor);
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_KART && st.config.character == 5,
          "personagem -> KART (DK)");
    tap(&st, MENU_BTN_DOWN); /* Rambi Rider */
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_CUP && st.config.kart == 16,
          "kart -> COPA (Rambi Rider = 16)");
    tap(&st, MENU_BTN_RIGHT); /* coluna Retro */
    tap(&st, MENU_BTN_DOWN);  /* Banana Cup */
    CHECK(st.cursor == 5, "copa Banana (5), veio %d", st.cursor);
    MenuAction a = tap(&st, MENU_BTN_CIRCLE);
    CHECK(a == MENU_ACTION_START_RACE, "copa GP -> START_RACE");
    CHECK(st.config.mode == MENU_MODE_GRAND_PRIX &&
          st.config.cc_value == 150 && !st.config.mirror &&
          st.config.character == 5 && st.config.kart == 16 &&
          st.config.cup == 5 && st.config.track == 20,
          "config GP 150cc DK/Rambi Banana pista0: mode=%d cc=%d "
          "char=%d kart=%d cup=%d track=%d",
          st.config.mode, st.config.cc_value, st.config.character,
          st.config.kart, st.config.cup, st.config.track);
    CHECK(save.last_char == 5 && save.last_kart == 16,
          "ultima selecao gravada no save");

    /* ---- voltar com Triangulo ---- */
    menu_reset_to_title(&st);
    tap(&st, MENU_BTN_START);
    tap(&st, MENU_BTN_CIRCLE); /* modo */
    tap(&st, MENU_BTN_DOWN);  /* Time Trials */
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_CHARACTER,
          "Time Trials pula cilindrada -> PERSONAGEM");
    tap(&st, MENU_BTN_CROSS);
    CHECK(st.screen == MENU_ST_MODE && st.cursor == MENU_MODE_TIME_TRIAL,
          "Triangulo volta p/ MODO no item certo");
    tap(&st, MENU_BTN_CROSS);
    CHECK(st.screen == MENU_ST_MAIN, "Triangulo volta p/ PRINCIPAL");
    tap(&st, MENU_BTN_CROSS);
    CHECK(st.screen == MENU_ST_TITLE, "Triangulo no principal -> TITULO");

    /* ---- VS: regras (fase 7) ate pista; bloqueados ---- */
    tap(&st, MENU_BTN_START);
    tap(&st, MENU_BTN_CIRCLE);
    tap(&st, MENU_BTN_DOWN); /* cursor retoma em TT -> VS */
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_VS_RULES && st.cursor == 0,
          "VS -> REGRAS DO VS (sem tela de cilindrada)");
    CHECK(st.config.cc == MKDS_CC_150 &&
          st.config.vs_cpu == MENU_VS_CPU_NORMAL &&
          st.config.vs_track_list == MENU_VS_LIST_ORDERED &&
          st.config.vs_rule == MENU_VS_RULE_RACE &&
          st.config.vs_rule_count == 4 &&
          st.config.vs_teams == MENU_VS_TEAMS_OFF,
          "defaults VS = serie antiga (Normal/ordem/Race4/off)");
    /* motor: Mirror bloqueado e pulado no giro (150 -> 50) */
    tap(&st, MENU_BTN_RIGHT);
    CHECK(st.config.cc == MKDS_CC_50,
          "motor gira pulando Mirror bloqueado (150->50)");
    tap(&st, MENU_BTN_LEFT);
    CHECK(st.config.cc == MKDS_CC_150, "motor volta p/ 150cc");
    /* CPU: Normal -> Facil -> Sem CPU -> Facil -> Normal */
    tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_LEFT); tap(&st, MENU_BTN_LEFT);
    CHECK(st.config.vs_cpu == MENU_VS_CPU_NONE, "CPU sem CPU");
    tap(&st, MENU_BTN_RIGHT); tap(&st, MENU_BTN_RIGHT);
    CHECK(st.config.vs_cpu == MENU_VS_CPU_NORMAL, "CPU Normal");
    /* lista: ordenada -> embaralhada -> ordenada */
    tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_RIGHT);
    CHECK(st.config.vs_track_list == MENU_VS_LIST_SHUFFLED,
          "lista embaralhada");
    tap(&st, MENU_BTN_LEFT);
    /* regra: Race 4, L1/R1 contagem, Free, Win guardado, Race */
    tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_R1);
    CHECK(st.vs_race_count == 5 && st.config.vs_rule_count == 5,
          "R1 sobe Race Count p/ 5");
    tap(&st, MENU_BTN_L1);
    tap(&st, MENU_BTN_RIGHT); /* Free */
    CHECK(st.config.vs_rule == MENU_VS_RULE_FREE &&
          st.config.vs_rule_count == 0, "regra Free, contagem 0");
    tap(&st, MENU_BTN_RIGHT); /* Win */
    tap(&st, MENU_BTN_R1);
    CHECK(st.config.vs_rule == MENU_VS_RULE_WIN &&
          st.config.vs_rule_count == 4, "Win Count 3->4 via R1");
    tap(&st, MENU_BTN_RIGHT); /* Race de novo: contagem retida */
    CHECK(st.config.vs_rule == MENU_VS_RULE_RACE &&
          st.config.vs_rule_count == 4,
          "Race Count retido ao trocar de regra");
    /* equipes: off -> on -> escolher, L1/R1 troca a equipe */
    tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_RIGHT); tap(&st, MENU_BTN_RIGHT);
    CHECK(st.config.vs_teams == MENU_VS_TEAMS_CHOOSE,
          "equipes: escolher");
    tap(&st, MENU_BTN_R1);
    CHECK(st.config.vs_player_team == 1, "R1: equipe Azul");
    /* OK -> personagem */
    tap(&st, MENU_BTN_DOWN);
    CHECK(st.cursor == 5, "cursor no OK das regras");
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_CHARACTER, "OK -> PERSONAGEM");
    /* voltar do personagem cai nas regras (no OK) e retorna */
    tap(&st, MENU_BTN_CROSS);
    CHECK(st.screen == MENU_ST_VS_RULES && st.cursor == 5,
          "Triangulo personagem -> REGRAS (OK)");
    tap(&st, MENU_BTN_CIRCLE);
    /* personagem bloqueado: Daisy (8); cursor retoma no DK (5) */
    tap(&st, MENU_BTN_DOWN); tap(&st, MENU_BTN_LEFT);
    CHECK(st.cursor == 8, "cursor na Daisy (8)");
    a = tap(&st, MENU_BTN_CIRCLE);
    CHECK(a == MENU_ACTION_DENIED && st.screen == MENU_ST_CHARACTER,
          "Daisy bloqueada -> DENIED");
    tap(&st, MENU_BTN_UP); tap(&st, MENU_BTN_UP); /* Mario */
    tap(&st, MENU_BTN_CIRCLE); /* kart */
    tap(&st, MENU_BTN_DOWN); tap(&st, MENU_BTN_DOWN); /* Shooting Star */
    a = tap(&st, MENU_BTN_CIRCLE);
    CHECK(a == MENU_ACTION_DENIED && st.screen == MENU_ST_KART,
          "3o kart bloqueado -> DENIED");
    tap(&st, MENU_BTN_UP); tap(&st, MENU_BTN_UP);
    tap(&st, MENU_BTN_CIRCLE); /* copa (cursor retoma na Banana) */
    /* grade 4x2 fase 11: Cima troca Retro->Nitro, Dir anda */
    tap(&st, MENU_BTN_UP); tap(&st, MENU_BTN_RIGHT); /* Star Cup */
    a = tap(&st, MENU_BTN_CIRCLE);
    CHECK(a == MENU_ACTION_DENIED && st.screen == MENU_ST_CUP,
          "Star Cup bloqueada -> DENIED");
    tap(&st, MENU_BTN_LEFT); tap(&st, MENU_BTN_LEFT); /* Mushroom */
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_TRACK, "VS: copa -> PISTA");
    tap(&st, MENU_BTN_DOWN); tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_DOWN); /* Luigi's Mansion */
    a = tap(&st, MENU_BTN_CIRCLE);
    CHECK(a == MENU_ACTION_START_RACE && st.config.track == 3 &&
          st.config.mode == MENU_MODE_VS,
          "VS START_RACE pista 3 (Luigi's Mansion)");
    CHECK(st.config.cc_value == 150 && !st.config.mirror &&
          st.config.vs_cpu == MENU_VS_CPU_NORMAL &&
          st.config.vs_track_list == MENU_VS_LIST_ORDERED &&
          st.config.vs_rule == MENU_VS_RULE_RACE &&
          st.config.vs_rule_count == 4 &&
          st.config.vs_teams == MENU_VS_TEAMS_CHOOSE &&
          st.config.vs_player_team == 1 &&
          menu_vs_rules_valid(&st.config),
          "config VS exporta regras escolhidas e valida "
          "(cpu=%d lista=%d regra=%d n=%d equipes=%d time=%d)",
          st.config.vs_cpu, st.config.vs_track_list,
          st.config.vs_rule, st.config.vs_rule_count,
          st.config.vs_teams, st.config.vs_player_team);
    /* regras -> Triangulo volta p/ MODO no VS */
    menu_reset_to_title(&st);
    tap(&st, MENU_BTN_START);
    tap(&st, MENU_BTN_CIRCLE);
    tap(&st, MENU_BTN_CIRCLE); /* cursor retoma no VS */
    CHECK(st.screen == MENU_ST_VS_RULES, "retoma VS -> REGRAS");
    tap(&st, MENU_BTN_CROSS);
    CHECK(st.screen == MENU_ST_MODE && st.cursor == MENU_MODE_VS,
          "Triangulo nas regras -> MODO (VS)");
    CHECK(menu_mode_description(MENU_MODE_VS) != NULL &&
          menu_mode_description(99) == NULL,
          "descricao pt-BR de modo existe (sem BMG equivalente)");

    /* ---- repeticao: segurar baixo 40 frames move >1 item ---- */
    menu_reset_to_title(&st);
    tap(&st, MENU_BTN_START);
    tap(&st, MENU_BTN_CIRCLE); /* modo, cursor GP */
    for (int i = 0; i < 40; i++)
        menu_update_ex(&st, 0, MENU_BTN_DOWN, 0.0f, 0.0f);
    CHECK(st.cursor != 0, "D-Pad segurado repete (cursor=%d)", st.cursor);
    menu_update_ex(&st, 0, 0, 0.0f, 0.0f);
    /* analogico navega */
    int before = st.cursor;
    menu_update_ex(&st, 0, 0, 0.0f, -1.0f);
    menu_update_ex(&st, 0, 0, 0.0f, 0.0f);
    CHECK(st.cursor == (before + 4) % 5,
          "analogico cima move cursor (%d->%d)", before, st.cursor);

    /* ---- emblema: desenha, empacota, salva ---- */
    menu_reset_to_title(&st);
    tap(&st, MENU_BTN_START);
    tap(&st, MENU_BTN_DOWN); tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_DOWN); /* Emblema */
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_EMBLEM, "principal -> EMBLEMA");
    /* pinta (0,0) vermelho segurando X, anda p/ direita pintando */
    menu_update_ex(&st, MENU_BTN_CIRCLE, MENU_BTN_CIRCLE, 0, 0);
    menu_update_ex(&st, 0, MENU_BTN_CIRCLE | MENU_BTN_RIGHT, 0, 0);
    menu_update_ex(&st, 0, 0, 0, 0);
    CHECK(menu_emblem_get(&st, 0, 0) == 4 &&
          menu_emblem_get(&st, 1, 0) == 4,
          "X segurado pinta (0,0) e (1,0) de vermelho");
    tap(&st, MENU_BTN_R1); /* cor 5 */
    tap(&st, MENU_BTN_DOWN);
    menu_update_ex(&st, MENU_BTN_CIRCLE, MENU_BTN_CIRCLE, 0, 0);
    menu_update_ex(&st, 0, 0, 0, 0);
    CHECK(menu_emblem_get(&st, 1, 1) == 5, "R1 troca cor, pinta (1,1)=5");
    /* analogico move cursor do emblema */
    menu_update_ex(&st, 0, 0, 1.0f, 0.0f);
    menu_update_ex(&st, 0, 0, 0.0f, 0.0f);
    CHECK(st.emb_x == 2, "analogico move cursor emblema x=2");
    /* Quadrado apaga */
    tap(&st, MENU_BTN_LEFT); /* volta p/ (1,1) */
    menu_update_ex(&st, MENU_BTN_SQUARE, MENU_BTN_SQUARE, 0, 0);
    menu_update_ex(&st, 0, 0, 0, 0);
    CHECK(menu_emblem_get(&st, 1, 1) == 0, "Quadrado apaga pixel");
    a = tap(&st, MENU_BTN_START);
    CHECK(a == MENU_ACTION_SAVE && st.screen == MENU_ST_MAIN,
          "START no emblema -> SAVE e volta");
    CHECK(save.emblem[0] == 0x44,
          "emblema empacotado 4bpp no save (0x%02X)", save.emblem[0]);
    /* reabrir recarrega do save */
    tap(&st, MENU_BTN_DOWN); tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_DOWN);
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(menu_emblem_get(&st, 0, 0) == 4, "reabrir emblema recarrega");
    tap(&st, MENU_BTN_CROSS);

    /* ---- opcoes ---- */
    tap(&st, MENU_BTN_DOWN); tap(&st, MENU_BTN_DOWN); /* Opcoes */
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_OPTIONS, "principal -> OPCOES");
    tap(&st, MENU_BTN_LEFT); /* musica 8->7 */
    CHECK(save.options[0] == 7, "musica ajustada p/ 7");
    a = tap(&st, MENU_BTN_CROSS);
    CHECK(a == MENU_ACTION_SAVE, "sair das opcoes -> SAVE");

    /* ---- recordes + resultados (desenho abaixo) ---- */
    save.best_total_ms[0] = 87321;
    save.best_lap_ms[0] = 28456;
    save.tt_char[0] = 0;
    tap(&st, MENU_BTN_DOWN); /* Recordes */
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_RECORDS, "principal -> RECORDES");
    tap(&st, MENU_BTN_R1);
    CHECK(st.records_page == 1, "R1 pagina recordes");
    tap(&st, MENU_BTN_CROSS);

    MenuResultEntry res[8];
    for (int i = 0; i < 8; i++) {
        res[i].character = i;
        res[i].points = 40 - i * 4;
        res[i].total_ms = 180000 + i * 3000;
    }
    menu_show_results(&st, res, 8, 0, 3);
    CHECK(st.screen == MENU_ST_RESULTS && st.result_trophy == 3,
          "menu_show_results -> RESULTADOS c/ trofeu de ouro");
    tap(&st, MENU_BTN_CIRCLE);
    CHECK(st.screen == MENU_ST_MAIN, "X nos resultados -> PRINCIPAL");

    /* ---- desenho de todas as telas (shim conta primitivas) ---- */
    GSGLOBAL gs; GSFONTM font;
    memset(&gs, 0, sizeof(gs)); memset(&font, 0, sizeof(font));
    static const MenuScreen screens[] = {
        MENU_ST_TITLE, MENU_ST_MAIN, MENU_ST_MODE, MENU_ST_CC,
        MENU_ST_CHARACTER, MENU_ST_KART, MENU_ST_CUP, MENU_ST_TRACK,
        MENU_ST_BATTLE, MENU_ST_MISSION, MENU_ST_RESULTS,
        MENU_ST_EMBLEM, MENU_ST_RECORDS, MENU_ST_OPTIONS,
        MENU_ST_VS_RULES
    };
    int draw_ok = 1;
    for (unsigned i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
        st.screen = screens[i];
        st.cursor = 0;
        prim_count = text_count = 0;
        menu_draw(&gs, &font, &st, "audio: pronto");
        printf("   tela %2d: %4d primitivas, %3d textos\n",
               (int)screens[i], prim_count, text_count);
        if (prim_count < 10 || text_count < 1) draw_ok = 0;
    }
    CHECK(draw_ok, "menu_draw desenha as 15 telas sem travar");

    /* fase 15E/19: arte do titulo 4:3 de exibicao, dentro da
     * area segura, faixa de dica/diag; diag visivel no titulo */
    {
        float tx, ty, tw, th;
        menu_title_art_rect(&tx, &ty, &tw, &th);
        float disp = (tw / th) * (448.0f / 640.0f) * (4.0f / 3.0f);
        CHECK(tw > 525.0f && tw < 526.0f && th == 368.0f &&
              tx > 57.0f && tx < 58.0f && ty == 24.0f,
              "titulo rect %.1f,%.1f %.1fx%.1f", tx, ty, tw, th);
        CHECK(disp > 1.332f && disp < 1.334f,
              "titulo exibe 4:3 (%.4f), sem espremer", disp);
        /* Frente 23: faixa inferior inteira dentro do overscan */
        CHECK(tx >= 32.0f && tx + tw <= 600.0f && ty >= 22.0f &&
              ty + th == 392.0f && ty + th + 34.0f == 426.0f,
              "titulo na area segura + faixa dica/diag 392..426");
        st.screen = MENU_ST_TITLE; st.frame = 0;
        drawn_reset();
        menu_draw(&gs, &font, &st,
                  "audio: ok rota 1 tocando vol 80 (106 amostras)");
        CHECK(drawn_contains("rota 1 tocando"),
              "diag de audio desenhado no titulo");
    }

    /* ---- fase 19: geometria das telas sem sobreposicao ----
     * Cada familia de retangulos (mesma geometria do desenho):
     * dentro da area segura CRT, sem colidir entre si e sem
     * invadir titulo/descricao/rodape/preview da tela. */
    {
        typedef int (*RectFn)(int, float *, float *, float *,
                              float *);
        static const struct { RectFn fn; int n; const char *nome;
                              float y_min, y_max, x_max; } fam[] = {
            { menu_main_item_rect, 4, "principal", 104, 348, 600 },
            { menu_mode_button_rect, 5, "modo", 78, 376, 600 },
            { menu_cc_item_rect, 4, "cilindrada", 104, 398, 600 },
            { menu_char_cell_rect, 12, "personagem", 80, 272, 372 },
            { menu_battle_item_rect, 6, "batalha", 88, 268, 600 },
            { menu_battle_kind_rect, 2, "batalha tipo", 260, 330,
              600 },
            { menu_record_row_rect, 4, "recordes", 108, 372, 600 },
            { menu_kart_item_rect, 3, "kart faixa", 312, 386, 600 },
            { menu_cup_item_rect, 8, "copa grade", 150, 213, 429 },
        };
        int ok = 1;
        for (unsigned f = 0; f < sizeof(fam) / sizeof(fam[0]); f++)
            for (int i = 0; i < fam[f].n; i++) {
                float x, y, w, h;
                if (!fam[f].fn(i, &x, &y, &w, &h)) ok = 0;
                if (x < 32 || y < fam[f].y_min ||
                    x + w > fam[f].x_max || y + h > fam[f].y_max)
                    ok = 0;
                for (int j = i + 1; j < fam[f].n; j++) {
                    float qx, qy, qw, qh;
                    fam[f].fn(j, &qx, &qy, &qw, &qh);
                    if (menu_rect_overlap(x, y, w, h,
                                          qx, qy, qw, qh))
                        ok = 0;
                }
                if (fam[f].fn(fam[f].n, &x, &y, &w, &h)) ok = 0;
            }
        CHECK(ok, "fase19: retangulos na area segura, sem colisao "
                  "nem invasao de titulo/descricao/rodape/preview");
    }

    /* ---- save v2 roundtrip ---- */
    save.trophy[MKDS_CC_150][0] = 3;
    save.stars[MKDS_CC_150][0] = 3;
    save.mission_rank[8] = 2;
    save.chars_unlocked |= (1u << 8); /* Daisy destravada */
    static u8 buf[MKDS_SAVE_V2_SIZE];
    int n = save_serialize(&save, buf, sizeof(buf));
    CHECK(n == (int)MKDS_SAVE_V2_SIZE, "serialize v2 = %d bytes", n);
    MkdsSave back;
    CHECK(save_deserialize(&back, buf, (u32)n) == 0,
          "deserialize v2 ok");
    CHECK(back.trophy[MKDS_CC_150][0] == 3 &&
          back.stars[MKDS_CC_150][0] == 3 &&
          back.mission_rank[8] == 2 &&
          (back.chars_unlocked & (1u << 8)) &&
          back.best_total_ms[0] == 87321 &&
          back.best_lap_ms[0] == 28456 &&
          back.emblem[0] == 0x44 && back.options[0] == 7 &&
          back.version == MKDS_SAVE_VERSION,
          "roundtrip preserva trofeu/estrelas/missao/recordes/"
          "emblema/opcoes");
    buf[100] ^= 0xFF; /* adultera */
    CHECK(save_deserialize(&back, buf, (u32)n) != 0,
          "checksum adulterado rejeitado");
    buf[100] ^= 0xFF;

    /* ---- som ligado: save antigo zerado migra p/ 8/8 ---- */
    {
        MkdsSave old_save = save;
        old_save.options[0] = 0; /* musica muda da build antiga */
        old_save.options[1] = 0; /* efeitos idem */
        old_save.options[4] = 0; /* sem marca de migracao */
        n = save_serialize(&old_save, buf, sizeof(buf));
        CHECK(save_deserialize(&back, buf, (u32)n) == 0 &&
              back.options[0] == 8 && back.options[1] == 8 &&
              back.options[4] == 0xA5,
              "save antigo com som 0/0 migra p/ ligado 8/8");
        /* com a marca, mutar de proposito e' respeitado */
        back.options[0] = 0;
        back.options[1] = 0;
        n = save_serialize(&back, buf, sizeof(buf));
        CHECK(save_deserialize(&back, buf, (u32)n) == 0 &&
              back.options[0] == 0 && back.options[1] == 0,
              "mudo de proposito (com marca) e' respeitado");
    }

    /* ---- migracao v1 ---- */
    static u8 v1[MKDS_SAVE_V1_SIZE];
    memset(v1, 0, sizeof(v1));
    /* monta v1 no layout antigo (LE) */
    v1[0] = 0x53; v1[1] = 0x44; v1[2] = 0x4B; v1[3] = 0x4D; /* MKDS */
    v1[4] = 1;                       /* version */
    v1[8] = 0x33;                    /* cups_unlocked */
    v1[9 + 0] = 2; v1[9 + 1] = 3;    /* stars pista 0/1 */
    u32 lap = 30123, tot = 92345;
    memcpy(v1 + 44, &lap, 4);        /* best_lap_ms[0] (host LE) */
    memcpy(v1 + 172, &tot, 4);       /* best_total_ms[0] */
    v1[300] = 0x44;                  /* emblema */
    u32 sum = 0;
    for (u32 i = 0; i < MKDS_SAVE_V1_SIZE - 4; i++)
        sum = sum * 33u + v1[i];
    memcpy(v1 + MKDS_SAVE_V1_SIZE - 4, &sum, 4);
    MkdsSave mig;
    CHECK(save_deserialize(&mig, v1, sizeof(v1)) == 0,
          "deserialize v1 (migracao) ok");
    CHECK(mig.version == 2 && mig.cups_unlocked == 0x33 &&
          mig.best_lap_ms[0] == 30123 && mig.best_total_ms[0] == 92345 &&
          mig.emblem[0] == 0x44 && mig.stars[MKDS_CC_50][0] == 3 &&
          mig.chars_unlocked == 0x00FF,
          "migracao preserva copas/recordes/emblema, defaults no resto");
    /* e o migrado serializa como v2 valido */
    n = save_serialize(&mig, buf, sizeof(buf));
    CHECK(save_deserialize(&back, buf, (u32)n) == 0 &&
          back.best_total_ms[0] == 92345,
          "migrado -> v2 -> le de volta");


    /* ---- frente 25: copas por cilindrada + migracao + missao ---- */
    {
        MkdsSave s25;
        save_defaults(&s25);
        /* ouro Mushroom+Flower so no 50cc: Star abre so no 50cc */
        s25.trophy[MKDS_CC_50][0] = 3;
        s25.trophy[MKDS_CC_50][1] = 3;
        save_recompute_unlocks(&s25);
        MenuState m25;
        menu_init(&m25, &s25);
        m25.config.mode = MENU_MODE_GRAND_PRIX;
        m25.config.cc = MKDS_CC_50;
        CHECK(menu_cup_unlocked(&m25, 2), "Star aberta no 50cc");
        m25.config.cc = MKDS_CC_100;
        CHECK(!menu_cup_unlocked(&m25, 2),
              "Star fechada no 100cc (por cilindrada)");
        m25.config.mode = MENU_MODE_TIME_TRIAL;
        CHECK(menu_cup_unlocked(&m25, 2),
              "TT: Star vale aberta em qualquer classe");
        CHECK(!menu_cup_unlocked(&m25, 3), "Special ainda fechada");
        /* personagens/Mirror/karts derivados dos trofeus */
        s25.trophy[MKDS_CC_50][7] = 3;   /* Daisy */
        s25.trophy[MKDS_CC_50][3] = 3;   /* Dry Bones */
        s25.trophy[MKDS_CC_100][7] = 3;  /* Waluigi */
        s25.trophy[MKDS_CC_100][3] = 3;  /* 3o kart */
        s25.trophy[MKDS_CC_150][3] = 3;
        s25.trophy[MKDS_CC_150][7] = 3;  /* Mirror + nivel 3 */
        save_recompute_unlocks(&s25);
        CHECK((s25.chars_unlocked & (1u << 8)) &&
              (s25.chars_unlocked & (1u << 9)) &&
              (s25.chars_unlocked & (1u << 10)) &&
              !(s25.chars_unlocked & (1u << 11)),
              "Daisy/Dry Bones/Waluigi sim, R.O.B. ainda nao");
        CHECK(s25.cc_unlocked & (1u << MKDS_CC_MIRROR),
              "Mirror ouro Special+Lightning 150");
        CHECK(s25.kart_appear_level == 3 &&
              (s25.karts_unlocked & (1ull << 2)),
              "kart nivel 3 e 3o kart proprio aberto");
        s25.trophy[MKDS_CC_MIRROR][7] = 3; /* R.O.B. (Lightning) */
        save_recompute_unlocks(&s25);
        CHECK(s25.chars_unlocked & (1u << 11),
              "R.O.B. ouro Lightning Mirror");
        /* roundtrip preserva by_cc/nivel */
        n = save_serialize(&s25, buf, sizeof(buf));
        CHECK(save_deserialize(&back, buf, (u32)n) == 0 &&
              back.cups_unlocked_by_cc[MKDS_CC_50] ==
                  s25.cups_unlocked_by_cc[MKDS_CC_50] &&
              back.kart_appear_level == 3,
              "roundtrip copas por classe + nivel de kart");
        /* save antigo sem marca: folga zerada, mascara legada da
         * ultima classe; migra derivando dos trofeus */
        buf[996] = buf[997] = buf[998] = buf[999] = 0;
        buf[1000] = 0; buf[1001] = 0;
        buf[12] = 0x33; /* legado: so as 4 iniciais */
        {
            u32 sum = 0;
            for (u32 i = 0; i < MKDS_SAVE_V2_SIZE - 4; i++)
                sum = sum * 33u + buf[i];
            memcpy(buf + MKDS_SAVE_V2_SIZE - 4, &sum, 4);
        }
        CHECK(save_deserialize(&back, buf, MKDS_SAVE_V2_SIZE) == 0 &&
              (back.cups_unlocked_by_cc[MKDS_CC_50] & (1u << 2)) &&
              !(back.cups_unlocked_by_cc[MKDS_CC_100] & (1u << 2)) &&
              (back.chars_unlocked & (1u << 8)),
              "migracao save antigo deriva copas/personagens");
        /* saneamento: valores fora da faixa nao quebram o menu */
        s25.trophy[0][0] = 200;
        s25.stars[0][0] = 200;
        s25.mission_rank[0] = 200;
        s25.tt_char[0] = 200;
        s25.tt_kart[0] = 200;
        s25.best_total_ms[0] = 0;
        save_recompute_unlocks(&s25);
        CHECK(s25.trophy[0][0] == 3 && s25.stars[0][0] == 3 &&
              s25.mission_rank[0] == 6 && s25.tt_char[0] == 0xFF &&
              s25.tt_kart[0] == 0xFF,
              "saneamento trophy/stars/mission/tt");
        /* missao: cadeados do menu */
        MkdsSave ms;
        save_defaults(&ms);
        CHECK(menu_mission_level_unlocked(&ms, 0) &&
              !menu_mission_level_unlocked(&ms, 1) &&
              menu_mission_unlocked(&ms, 0, 7) &&
              !menu_mission_unlocked(&ms, 0, 8),
              "missao: fase1 livre, chefe/fase2 travados");
        for (int l = 0; l < 6; l++)
            for (int i = 0; i < 9; i++) ms.mission_rank[l * 9 + i] = 4;
        CHECK(menu_mission_level_unlocked(&ms, 6),
              "missao: fase 7 com 1 estrela em tudo");
        /* ultima selecao bloqueada nao comeca a navegacao */
        MkdsSave ls;
        save_defaults(&ls);
        ls.last_cc = MKDS_CC_MIRROR;
        ls.last_char = 11; /* R.O.B. bloqueado */
        ls.last_kart = 35;
        MenuState lst;
        menu_init(&lst, &ls);
        CHECK(lst.config.cc == MKDS_CC_50 &&
              lst.config.character == 0 && lst.config.kart == 0,
              "ultima selecao bloqueada cai p/ Mario/50cc");
    }

    /* ---- BNLL/BMG sinteticos (font.c, fase 7 frente B) ---- */
    {
        static u8 fb[1024];
        memset(fb, 0, sizeof(fb));
        memcpy(fb, "MK2F", 4);
        fb[4] = 1; fb[6] = 1;                 /* ver, n_fonts */
        fb[8] = 1; fb[12] = 2;                /* strings, labels */
        fb[16] = 64; fb[20] = 128; fb[24] = 160; /* offsets */
        u8 *str = fb + 128;                   /* BMG rule[0] */
        memcpy(str, "rule", 5);
        str[16] = 0; str[18] = 6;
        str[20] = 600 & 0xFF; str[21] = 600 >> 8;
        memcpy(fb + 600, "Engine", 7);
        for (int i = 0; i < 2; i++) {         /* BNLL regras 0 e 5 */
            u8 *lb = fb + 160 + i * 48;
            memcpy(lb, "select_race_rule_s", 19);
            int x = i ? 140 : 16, y = i ? 40 : 40;
            lb[24] = x & 0xFF; lb[25] = x >> 8;
            lb[26] = y & 0xFF; lb[27] = y >> 8;
            lb[28] = 1; lb[29] = 2;           /* flags */
            lb[30] = 0x34; lb[31] = 0x12;     /* f3 = 0x1234 */
            lb[32] = 0x78; lb[33] = 0x56;     /* f4 = 0x5678 */
            lb[34] = i ? 5 : 0;               /* idx */
            lb[36] = 1;                       /* len utf16 */
            int ofs = 700 + i * 8;
            lb[38] = ofs & 0xFF; lb[39] = ofs >> 8;
            fb[ofs] = 'A';
        }
        /* entrada de fonte valida (validacao fps30 do atlas) */
        {
            u8 *e = fb + 64;
            e[16] = 12; e[17] = 13; e[21] = 16;   /* celula/cols */
            e[24] = 8; e[26] = 8;                 /* atlas 8x8 */
            e[30] = 800 & 0xFF; e[31] = 800 >> 8; /* ofs atlas */
            e[34] = 64;                           /* atlas_sz */
            e[38] = 900 & 0xFF; e[39] = 900 >> 8; /* metricas */
            e[42] = 900 & 0xFF; e[43] = 900 >> 8; /* cmap (0) */
        }
        CHECK(font_load_mem(fb, sizeof(fb)) == 0,
              "MK2F sintetico carrega");
        const char *rule0 = font_bmg_string("rule", 0);
        CHECK(rule0 && strcmp(rule0, "Engine") == 0,
              "BMG rule[0] lido");
        FontLabelInfo info;
        CHECK(font_label_ex("select_race_rule_s", 5, &info) == 0 &&
              info.x == 140 && info.y == 40 &&
              info.xflags == 1 && info.yflags == 2 &&
              info.f3 == 0x1234 && info.f4 == 0x5678 &&
              info.text_utf16 != NULL,
              "BNLL select_race_rule_s[5] completo (x/y/flags/f3/f4)");
        CHECK(font_label_count("select_race_rule_s") == 2 &&
              font_label_count("nao_existe") == 0,
              "font_label_count conta por arquivo");
        int lx = 0, ly = 0;
        CHECK(font_label("select_race_rule_s", 0, &lx, &ly, NULL) == 0
              && lx == 16 && ly == 40,
              "font_label antigo continua funcionando");
    }

    /* ---- BNLL fase 9: mapa DS->tela + provas de colisao ----
     * Coordenadas DS lidas do font.mk2f da ROM europeia (assets
     * fase 8); frente 23: PAR sx=2,1875, sy=2,0417, origem
     * (40,28), centro x=320 (mesmo mapa do ui_draw_image_ds). */
    {
        float x, y;
        CHECK(menu_bnll_map(128, 124, &x, &y) == 1 &&
              x > 319 && x < 321 && y > 280 && y < 283,
              "BNLL (128,124) -> (%.0f,%.0f) ~ (320,281)", x, y);
        /* PAR: cantos da tela DS dentro da area segura e centro
         * alinhado com botoes/rodape (x=320) */
        menu_bnll_map(0, 0, &x, &y);
        CHECK(x > 39.9f && x < 40.1f && y > 27.9f && y < 28.1f,
              "BNLL origem DS -> (%.0f,%.0f) = (40,28)", x, y);
        menu_bnll_map(255, 191, &x, &y);
        CHECK(x < 600.0f && y < 420.0f,
              "BNLL canto DS -> (%.0f,%.0f) dentro da area segura",
              x, y);
        CHECK(menu_bnll_map(78, 213, &x, &y) == 0,
              "BNLL VS pista y=213 fora da tela DS 192 (nao cabe)");
        CHECK(menu_bnll_map(132, 12, &x, &y) == 1 &&
              x > 328 && x < 330 && y > 51 && y < 54,
              "BNLL recorde tempo0 -> (%.0f,%.0f) ~ (329,53)", x, y);
        /* Cup: rotulos (5,91) -> (61,213) sobre a lista Nitro
         * (x52..332, y112..250): colide. */
        menu_bnll_map(5, 91, &x, &y);
        CHECK(menu_rect_overlap(x, y, 200, 24, 52, 112, 280, 138),
              "BNLL copa colidia com lista antiga (prova fase 9)");
        /* Kart: stats (7,133) -> (65,302) e (7,53) -> (65,133)
         * sobre itens de kart (x40..360, y116..242): colide. */
        menu_bnll_map(7, 53, &x, &y);
        CHECK(menu_rect_overlap(x, y, 120, 20, 40, 116, 320, 126),
              "BNLL stats colidiam com itens antigos (prova fase 9)");
        /* GP results: 4 cursos a 44 px nao viram 8 linhas na
         * area segura (bot 426). */
        CHECK(171 + 7 * 44 > 426,
              "BNLL results_gp 8 linhas estouram a area segura");
        /* Aplicados cabem: bloco TA abaixo da lista comprimida
         * (lista termina y=100+3*44+36=268; rotulo total 283). */
        menu_bnll_map(128, 124, &x, &y);
        CHECK(!menu_rect_overlap(x - 90, y, 180, 20,
                                 110, 100, 420, 168),
              "BNLL bloco TA nao colide com a lista de pistas");
        /* Arena (28,186) -> (110,413): abaixo da grade battle
         * (termina 116+2*62+36=276) e do kind (372). */
        menu_bnll_map(28, 186, &x, &y);
        CHECK(y > 400 && y < 426,
              "BNLL arena em y=%.0f dentro da area segura", y);
        /* Recordes: 4/pagina x 8 paginas = 32 pistas. */
        CHECK(MENU_RECORDS_PER_PAGE == 4 &&
              menu_records_pages() == 8 &&
              menu_records_pages() * MENU_RECORDS_PER_PAGE == 32,
              "recordes BNLL: 4/pagina, 8 paginas, 32 pistas");
        st.screen = MENU_ST_RECORDS;
        st.records_page = 7;
        tap(&st, MENU_BTN_R1);
        CHECK(st.records_page == 0,
              "recordes: R1 da ultima pagina volta p/ 0");
        tap(&st, MENU_BTN_L1);
        CHECK(st.records_page == 7,
              "recordes: L1 da primeira vai p/ ultima (7)");
        /* ---- BNLL fase 11: redesenho fiel + provas ---- */
        {
            float rx, ry, rw, rh, qx, qy, qw, qh;
            int ok = 1;
            /* Kart: faixa de itens nao colide com stats BNLL
             * (rotulos x65..151, barras x190..340, y133..318),
             * com o preview (372,96,228,216) nem entre si, e
             * fica na area segura; OK (320,386) entre as dicas. */
            for (int i = 0; i < 3; i++) {
                ok &= menu_kart_item_rect(i, &rx, &ry, &rw, &rh);
                ok &= rx >= 32 && rx + rw <= 600 && ry + rh <= 386;
                ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                         65, 133, 275, 185);
                ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                         372, 96, 228, 216);
                for (int j = i + 1; j < 3; j++) {
                    menu_kart_item_rect(j, &qx, &qy, &qw, &qh);
                    ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                             qx, qy, qw, qh);
                }
            }
            menu_bnll_map(124, 29, &x, &y);   /* nome do kart */
            ok &= x > 310 && x < 313 && y > 86 && y < 89;
            menu_bnll_map(7, 53, &x, &y);     /* 1o stat */
            ok &= x > 54 && x < 57 && y > 135 && y < 138;
            menu_bnll_map(128, 173, &x, &y);  /* OK */
            ok &= x > 319 && x < 321 && y > 380 && y < 383;
            CHECK(ok, "BNLL kart literal: stats/nome/OK sem colisao");
            /* Copa: grade 4x2 nao colide com a picture
             * (434,159,153,180 com PAR), com as barras BNLL
             * (51,214,343,122) nem entre si. */
            ok = 1;
            for (int i = 0; i < 8; i++) {
                ok &= menu_cup_item_rect(i, &rx, &ry, &rw, &rh);
                ok &= rx >= 32 && rx + rw <= 600 && ry >= 102;
                ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                         434, 159, 153, 180);
                ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                         51, 214, 343, 122);
                for (int j = i + 1; j < 8; j++) {
                    menu_cup_item_rect(j, &qx, &qy, &qw, &qh);
                    ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                             qx, qy, qw, qh);
                }
            }
            menu_bnll_map(5, 151, &x, &y);    /* 4a pista */
            ok &= x > 50 && x < 52 && y > 335 && y < 338 &&
                  x + 343 < 434;
            CHECK(ok, "BNLL copa literal: grade sem colisao c/ picture/barras");
            /* Pista: nome TT (320,222) abaixo da lista
             * comprimida (ultima caixa termina y218) e acima do
             * total BNLL (283); nome VS (320,348) acima do
             * recorde (372) e do rodape (398). */
            menu_bnll_map(128, 95, &x, &y);
            ok = y > 218 && y + 16 < 283;
            menu_bnll_map(128, 155, &x, &y);
            ok &= y > 340 && y + 16 < 372;
            CHECK(ok, "BNLL nome da pista TT/VS cabe sem colisao");
            /* Missoes: paineis proporcionais dentro da area
             * segura, caixas sem colisao entre si, numero/nota
             * BNLL dentro da caixa da missao. */
            ok = 1;
            for (int i = 0; i < 7; i++) {
                ok &= menu_mission_level_rect(i, &rx, &ry, &rw, &rh);
                ok &= rx >= 32 && rx + rw <= 600 &&
                      ry >= 102 && ry + rh <= 398;
                for (int j = i + 1; j < 7; j++) {
                    menu_mission_level_rect(j, &qx, &qy, &qw, &qh);
                    ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                             qx, qy, qw, qh);
                }
            }
            static const int num_x[8] = {44,128,212,44,212,44,128,212};
            static const int num_y[8] = {20,20,20,72,72,124,124,124};
            static const int rank_x[9] =
                {64,148,230,64,230,64,148,230,148};
            static const int rank_y[9] =
                {39,39,39,91,91,143,143,143,91};
            for (int m = 0; m < 9; m++) {
                ok &= menu_mission_rect(m, &rx, &ry, &rw, &rh);
                ok &= rx >= 32 && rx + rw <= 600 &&
                      ry >= 102 && ry + rh <= 398;
                menu_bnll_transform(rank_x[m], rank_y[m],
                                    101, 90, 1.66f, &x, &y);
                ok &= x > rx && x < rx + rw && y > ry && y < ry + rh;
                if (m < 8) {
                    menu_bnll_transform(num_x[m], num_y[m],
                                        101, 90, 1.66f, &x, &y);
                    ok &= x > rx && x < rx + rw &&
                          y >= ry && y < ry + rh;
                }
                for (int j = m + 1; j < 9; j++) {
                    menu_mission_rect(j, &qx, &qy, &qw, &qh);
                    ok &= !menu_rect_overlap(rx, ry, rw, rh,
                                             qx, qy, qw, qh);
                }
            }
            CHECK(ok, "BNLL missoes proporcional: caixas/notas sem colisao");
            /* Fluxo fase->missao: fase 3, chefe no centro.
             * Frente 25: fase 3/chefe exigem progresso -- preenche
             * fases 1-2 e as 8 missoes da fase 3 no save. */
            for (int i = 0; i < 26; i++) save.mission_rank[i] = 3;
            st.screen = MENU_ST_MISSION;
            st.mission_step = 0;
            st.cursor = 2;
            tap(&st, MENU_BTN_CIRCLE);
            ok = st.mission_step == 1 && st.mission_level == 2 &&
                 st.cursor == 0;
            tap(&st, MENU_BTN_RIGHT);   /* missao 2 */
            tap(&st, MENU_BTN_DOWN);    /* chefe (centro) */
            ok &= st.cursor == 8;
            tap(&st, MENU_BTN_CROSS); /* volta p/ fases */
            ok &= st.mission_step == 0 && st.cursor == 2;
            tap(&st, MENU_BTN_CIRCLE);
            tap(&st, MENU_BTN_RIGHT);
            tap(&st, MENU_BTN_DOWN);
            MenuAction ma = tap(&st, MENU_BTN_CIRCLE);
            ok &= ma == MENU_ACTION_START_RACE &&
                  st.config.cup == 2 && st.config.track == 8;
            CHECK(ok, "missoes: fase->missao, chefe no centro, volta");
            /* Desenho dos dois passos sem travar. */
            st.screen = MENU_ST_MISSION;
            st.mission_step = 0; st.cursor = 6;
            prim_count = text_count = 0;
            menu_draw(&gs, &font, &st, NULL);
            ok = prim_count > 10 && text_count > 7;
            st.mission_step = 1; st.cursor = 8;
            prim_count = text_count = 0;
            menu_draw(&gs, &font, &st, NULL);
            ok &= prim_count > 10 && text_count > 8;
            CHECK(ok, "missoes: desenho LVsel/MSsel ok");
            /* Provas de impossivel/sem tela (coordenadas):
             * title_s sobre press_a; Option no meio sobre a
             * lista de opcoes; emblema dentro da grade;
             * select_game_m sobre grade/rodape de batalha;
             * Record_T_att_m sobre Record_T_att_s; descricao
             * MSsel_m sobre a grade de missoes. */
            menu_bnll_map(82, 164, &x, &y);
            ok = menu_rect_overlap(x - 40, y, 80, 16,
                                   50, 359, 539, 34);
            menu_bnll_map(203, 164, &x, &y);
            ok &= menu_rect_overlap(x - 40, y, 80, 16,
                                    50, 359, 539, 34);
            menu_bnll_map(131, 98, &x, &y);
            ok &= menu_rect_overlap(x - 60, y, 120, 16,
                                    120, 112, 400, 190);
            menu_bnll_map(128, 101, &x, &y);
            ok &= menu_rect_overlap(x - 60, y, 120, 16,
                                    64, 88, 288, 288);
            menu_bnll_map(8, 115, &x, &y);
            ok &= menu_rect_overlap(x, y, 300, 48,
                                    60, 112, 540, 164);
            menu_bnll_map(128, 41, &x, &y);
            ok &= menu_rect_overlap(x - 90, y, 180, 16,
                                    61, 47, 480, 300);
            menu_bnll_map(23, 112, &x, &y);
            menu_mission_rect(3, &rx, &ry, &rw, &rh);
            ok &= menu_rect_overlap(x, y, 300, 64, rx, ry, rw, rh);
            CHECK(ok, "BNLL impossiveis: colisoes provadas c/ coordenadas");
            /* Rotulos fora da tela DS no original (posicao
             * escondida/variante nao usada): nao aplicar. */
            ok = menu_bnll_map(78, 225, &x, &y) == 0 &&   /* VS tempos */
                 menu_bnll_map(209, 228, &x, &y) == 0 &&  /* LVsel_6 */
                 menu_bnll_map(204, 221, &x, &y) == 0 &&  /* chefe num */
                 menu_bnll_map(281, 251, &x, &y) == 0 &&  /* regra multi */
                 menu_bnll_map(17, 205, &x, &y) == 0 &&   /* ghost lista */
                 menu_bnll_map(35, 218, &x, &y) == 0;     /* WiFi lista */
            CHECK(ok, "BNLL fora da tela DS: posicao escondida, nao aplicar");
        }
    }

    /* ---- Fase 12: nota de missao original (letra/estrelas) ----
     * Mapeamento: save grade-1 (1..6) -> C,B,A,1*,2*,3*;
     * sprite RANK das celulas LVsel 14..17 / MSsel 5..8.
     * Exibicao: sem bundle UI no host, draw_mission_grade cai
     * p/ texto "RANK <nota>" - captura prova que as telas de
     * fase, missao e resultado mostram a nota (no EE vai o
     * sprite original + letra NFTR). */
    {
        static const char *labels[6] = {"C", "B", "A",
                                        "1*", "2*", "3*"};
        static const char *lv_spr[4] = {"mission_lv_s14",
            "mission_lv_s15", "mission_lv_s16", "mission_lv_s17"};
        static const char *ms_spr[4] = {"mission_ms_s05",
            "mission_ms_s06", "mission_ms_s07", "mission_ms_s08"};
        int ok = 1, i;
        for (i = 0; i < 6; i++) {
            int grade = menu_mission_grade_from_save(i + 1);
            if (grade != i + 2 ||
                strcmp(menu_mission_grade_label(grade), labels[i]))
                ok = 0;
        }
        for (i = 0; i < 4; i++) {
            int grade = i == 0 ? 4 : i + 4; /* A=placa, 5/6/7 */
            if (strcmp(menu_mission_grade_sprite(1, grade),
                       lv_spr[i]) ||
                strcmp(menu_mission_grade_sprite(0, grade),
                       ms_spr[i]))
                ok = 0;
        }
        ok &= menu_mission_grade_label(0) &&
              !strcmp(menu_mission_grade_label(0), "E") &&
              menu_mission_grade_sprite(0, 0) == NULL &&
              menu_mission_grade_sprite(1, 8) == NULL &&
              menu_mission_grade_from_save(0) == 0;
        CHECK(ok, "nota missao: save->C/B/A/1*/2*/3* + sprite RANK");
        /* Save sintetico: fase 1 toda A (slot 3), fase 2 com
         * chefe 3* mas uma missao C -> nota da fase = C. */
        memset(save.mission_rank, 0, sizeof(save.mission_rank));
        for (i = 0; i < 9; i++) {
            save.mission_rank[i] = 3;        /* fase 1: A */
            save.mission_rank[9 + i] = 6;    /* fase 2: 3* */
        }
        save.mission_rank[9 + 4] = 1;        /* uma C */
        CHECK(menu_mission_level_grade(&save, 0) == 4 &&
              menu_mission_level_grade(&save, 1) == 2 &&
              menu_mission_level_grade(&save, 2) == 0,
              "LVsel: nota da fase = minimo original (A/C/sem)");
        st.screen = MENU_ST_MISSION;
        st.mission_step = 0; st.cursor = 0;
        drawn_reset();
        menu_draw(&gs, &font, &st, NULL);
        CHECK(drawn_contains("RANK A") && drawn_contains("RANK C"),
              "LVsel desenha RANK A (fase1) e RANK C (fase2)");
        st.mission_step = 1; st.mission_level = 1; st.cursor = 0;
        drawn_reset();
        menu_draw(&gs, &font, &st, NULL);
        CHECK(drawn_contains("RANK 3*") && drawn_contains("RANK C"),
              "MSsel desenha RANK 3* e RANK C por missao");
        /* Resultado da missao: nota + score, sem trofeu. */
        {
            MenuResultEntry e = {0, 0, 61000, 0, 0, 0};
            menu_show_mission_result(&st, &e, 1, 0, 4, 55);
            drawn_reset();
            menu_draw(&gs, &font, &st, NULL);
            CHECK(st.screen == MENU_ST_RESULTS &&
                  st.result_mission_grade == 4 &&
                  st.result_trophy == 0 &&
                  drawn_contains("RANK A") &&
                  drawn_contains("Score 55") &&
                  !drawn_contains("Trofeu"),
                  "resultado missao: RANK A + Score 55, sem trofeu");
            menu_show_mission_result(&st, &e, 1, 0, 7, 120);
            drawn_reset();
            menu_draw(&gs, &font, &st, NULL);
            CHECK(drawn_contains("RANK 3*") &&
                  drawn_contains("Score 120"),
                  "resultado missao: RANK 3* + Score 120");
            /* Compat. main atual: stars como trophy em missao
             * vira nota de estrela, nao trofeu de copa. */
            st.config.mode = MENU_MODE_MISSION;
            menu_show_results(&st, &e, 1, 0, 2);
            drawn_reset();
            menu_draw(&gs, &font, &st, NULL);
            CHECK(st.result_mission_grade == 6 &&
                  st.result_trophy == 0 &&
                  drawn_contains("RANK 2*") &&
                  !drawn_contains("Trofeu") &&
                  !drawn_contains("Score"),
                  "compat: stars=2 em missao = RANK 2*, sem trofeu");
            st.config.mode = MENU_MODE_GRAND_PRIX;
            menu_show_results(&st, &e, 1, 0, 3);
            CHECK(st.result_mission_grade == 0 &&
                  st.result_trophy == 3,
                  "resultado comum limpa nota de missao");
        }
        /* ---- fase 13: sprite race_goal_mr_m + piscar ---- */
        {
            int ok = 1, f, r, g, b;
            static const char *spr[8] = {"goal_mr07", "goal_mr06",
                "goal_mr05", "goal_mr04", "goal_mr03", "goal_mr02",
                "goal_mr01", "goal_mr00"};
            for (i = 0; i < 8; i++)
                ok &= menu_mission_result_sprite(i) &&
                      !strcmp(menu_mission_result_sprite(i), spr[i]);
            ok &= menu_mission_result_sprite(-1) == NULL &&
                  menu_mission_result_sprite(8) == NULL;
            CHECK(ok, "goal_mr: celula 7-grade (E..3*)");
            CHECK(menu_mission_grade_slide_offset_ds(0) == -128 &&
                  menu_mission_grade_slide_offset_ds(10) == -64 &&
                  menu_mission_grade_slide_offset_ds(20) == 0 &&
                  menu_mission_grade_slide_offset_ds(99) == 0 &&
                  menu_mission_grade_slide_offset_ds(-5) == -128,
                  "slide nota: cosseno -128->0 em 20f");
            ok = 1;
            for (f = 1; f <= 20; f++)
                ok &= menu_mission_grade_slide_offset_ds(f) >=
                      menu_mission_grade_slide_offset_ds(f - 1);
            CHECK(ok, "slide nota monotonico");
            /* Novo recorde missao: prev B(3) -> A(4). Visivel
             * ate 29, some 30..33, volta 34..41, some 42..45,
             * ... ultimo some 90..93, firme de 94 em diante. */
            CHECK(menu_mission_grade_blink_visible(0, 3, 4) &&
                  menu_mission_grade_blink_visible(29, 3, 4) &&
                  !menu_mission_grade_blink_visible(30, 3, 4) &&
                  !menu_mission_grade_blink_visible(33, 3, 4) &&
                  menu_mission_grade_blink_visible(34, 3, 4) &&
                  menu_mission_grade_blink_visible(41, 3, 4) &&
                  !menu_mission_grade_blink_visible(42, 3, 4) &&
                  !menu_mission_grade_blink_visible(93, 3, 4) &&
                  menu_mission_grade_blink_visible(94, 3, 4) &&
                  menu_mission_grade_blink_visible(500, 3, 4),
                  "piscar nota: periodo 12, some 4, frames 30..93");
            ok = 1;
            for (f = 0; f < 200; f++)
                ok &= menu_mission_grade_blink_visible(f, 0, 7) &&
                      menu_mission_grade_blink_visible(f, 4, 4) &&
                      menu_mission_grade_blink_visible(f, 5, 4);
            CHECK(ok, "sem recorde anterior/melhora nao pisca");
            /* TT: tabela pisca 24f (16/8), tempos ciclam cor
             * 16f em quartos branco/amarelo/vermelho/amarelo. */
            CHECK(menu_tt_new_record_visible(0) &&
                  menu_tt_new_record_visible(15) &&
                  !menu_tt_new_record_visible(16) &&
                  !menu_tt_new_record_visible(23) &&
                  menu_tt_new_record_visible(24) &&
                  !menu_tt_new_record_visible(40),
                  "piscar TT: periodo 24, visivel 16, some 8");
            menu_tt_record_cycle_rgb(0, &r, &g, &b);
            ok = r == 255 && g == 255 && b == 255;
            menu_tt_record_cycle_rgb(4, &r, &g, &b);
            ok &= r == 255 && g == 198 && b == 0;
            menu_tt_record_cycle_rgb(8, &r, &g, &b);
            ok &= r == 255 && g == 90 && b == 90;
            menu_tt_record_cycle_rgb(12, &r, &g, &b);
            ok &= r == 255 && g == 198 && b == 0;
            menu_tt_record_cycle_rgb(16, &r, &g, &b);
            ok &= r == 255 && g == 255 && b == 255;
            CHECK(ok, "ciclo cor TT: branco/amarelo/vermelho 4f");
            /* Desenho: nota some no frame do piscar (fallback
             * de texto no host) e volta depois. */
            {
                MenuResultEntry e = {0, 0, 61000, 0, 0, 0};
                menu_show_mission_result_ex(&st, &e, 1, 0,
                                            4, 55, 3);
                drawn_reset();
                menu_draw(&gs, &font, &st, NULL);
                CHECK(drawn_contains("RANK A"),
                      "resultado missao novo recorde: nota visivel");
                st.frame += 30;
                drawn_reset();
                menu_draw(&gs, &font, &st, NULL);
                CHECK(!drawn_contains("RANK A") &&
                      drawn_contains("Score 55"),
                      "frame 30: nota some (piscar), score fica");
                st.frame += 4;
                drawn_reset();
                menu_draw(&gs, &font, &st, NULL);
                CHECK(drawn_contains("RANK A"),
                      "frame 34: nota volta");
                /* TT novo recorde: cabecalho + Best Lap piscando. */
                menu_show_tt_result(&st, &e, 1, 0, 1, 1, 59000);
                drawn_reset();
                menu_draw(&gs, &font, &st, NULL);
                CHECK(st.result_tt && st.result_tt_new_total &&
                      drawn_contains("NEW RECORD") &&
                      drawn_contains("Best Lap"),
                      "TT novo recorde: cabecalho + Best Lap");
                st.frame += 16;
                drawn_reset();
                menu_draw(&gs, &font, &st, NULL);
                CHECK(!drawn_contains("Best Lap") &&
                      drawn_contains("NEW RECORD"),
                      "TT frame 16: Best Lap some, cabecalho fica");
                st.frame += 8;
                drawn_reset();
                menu_draw(&gs, &font, &st, NULL);
                CHECK(drawn_contains("Best Lap"),
                      "TT frame 24: Best Lap volta");
                menu_show_results(&st, &e, 1, 0, 0);
                CHECK(!st.result_tt && !st.result_tt_new_total &&
                      !st.result_mission_prev_grade,
                      "resultado comum limpa flags fase 13");
            }
        }
        /* ---- fase 14 frente B: rotulos de stats originais ----
         * BMG kart_select 0..5 (font.mk2f da ROM europeia,
         * conferido no asset fase 13); sem esse BMG no MK2F
         * sintetico, cai p/ o fallback com o mesmo texto. */
        {
            static const char *lab[6] = {"SPEED", "ACCELERATION",
                "WEIGHT", "HANDLING", "DRIFT", "ITEMS"};
            int ok = 1;
            for (i = 0; i < 6; i++)
                ok &= menu_stat_label(i) &&
                      !strcmp(menu_stat_label(i), lab[i]);
            ok &= menu_stat_label(-1) == NULL &&
                  menu_stat_label(6) == NULL;
            CHECK(ok, "stats: rotulos BMG kart_select 0..5");
            st.screen = MENU_ST_KART;
            st.config.character = 0;
            st.cursor = 0;
            drawn_reset();
            menu_draw(&gs, &font, &st, NULL);
            CHECK(drawn_contains("SPEED") &&
                  drawn_contains("ACCELERATION") &&
                  drawn_contains("ITEMS") &&
                  !drawn_contains("Velocidade") &&
                  !drawn_contains("Aceleracao"),
                  "tela kart desenha rotulos originais, sem pt-BR");
            st.screen = MENU_ST_CHARACTER;
            st.cursor = 0;
            drawn_reset();
            menu_draw(&gs, &font, &st, NULL);
            CHECK(drawn_contains("ACCELERATION") &&
                  !drawn_contains("Manuseio"),
                  "tela personagem idem");
        }
    }

    /* Fase 20: sprite 2D com PAR 4:3 (centro preservado, area segura) */
    {
        float sx, nx;
        /* botao 208x32 em escala 1,6, centrado em x=320 (origem 0) */
        float x0 = 320.0f - 208 * 1.6f * 0.5f;
        nx = menu_par_anchor_x(x0, 0, 208, 1.6f, &sx);
        CHECK(sx > 1.7142f && sx < 1.7143f, "PAR: sx = 1,6*1,0714");
        CHECK(nx + 208 * sx > 319.9f + 208 * sx * 0.5f - 0.2f &&
              nx + 208 * sx * 0.5f > 319.8f &&
              nx + 208 * sx * 0.5f < 320.2f,
              "PAR: centro visivel preservado (%.1f)",
              nx + 208 * sx * 0.5f);
        /* origem negativa (ancora no centro do sprite) tambem */
        nx = menu_par_anchor_x(320.0f, -104, 208, 1.6f, &sx);
        CHECK(nx + (-104 + 104) * sx > 319.8f &&
              nx + (-104 + 104) * sx < 320.2f,
              "PAR: origem negativa, centro em 320");
        /* sprite colado na borda direita da area segura: empurra */
        float w = 263, xr = MKDS_SAFE_RIGHT - w;
        nx = menu_par_anchor_x(xr, 0, w, 1.0f, &sx);
        CHECK(nx + w * sx <= MKDS_SAFE_RIGHT + 0.01f,
              "PAR: borda direita <= area segura (%.1f)", nx + w * sx);
        /* ... e na esquerda */
        nx = menu_par_anchor_x(MKDS_SAFE_LEFT, 0, w, 1.0f, &sx);
        CHECK(nx >= MKDS_SAFE_LEFT - 0.01f, "PAR: borda esquerda >= area segura");
        /* sprite que ja vazava da area segura: nao e' empurrado */
        nx = menu_par_anchor_x(-20.0f, 0, 300, 1.0f, &sx);
        CHECK(nx < MKDS_SAFE_LEFT, "PAR: vazamento intencional preservado");
        /* botoes de batalha reais: balloon 263 ox-131, shine 264
         * ox-132, ancoras nos centros dos rects (x~600 a direita):
         * alargados nao se encostam nem saem da area segura */
        float bx, by, bw, bh, l1, r1, l2, r2;
        menu_battle_kind_rect(0, &bx, &by, &bw, &bh);
        nx = menu_par_anchor_x(bx + bw * 0.5f, -131, 263, 1.0f, &sx);
        l1 = nx - 131 * sx; r1 = l1 + 263 * sx;
        menu_battle_kind_rect(1, &bx, &by, &bw, &bh);
        nx = menu_par_anchor_x(bx + bw * 0.5f, -132, 264, 1.0f, &sx);
        l2 = nx - 132 * sx; r2 = l2 + 264 * sx;
        CHECK(l1 >= MKDS_SAFE_LEFT && r2 <= MKDS_SAFE_RIGHT + 0.01f,
              "PAR batalha: dentro da area segura (%.1f..%.1f)", l1, r2);
        CHECK(r1 < l2, "PAR batalha: botoes nao encostam (gap %.1f)",
              l2 - r1);
        /* icone personagem 40x40 ox-20 na celula 76: cabe alargado */
        float cx, cy, cw, ch;
        menu_char_cell_rect(0, &cx, &cy, &cw, &ch);
        nx = menu_par_anchor_x(cx + 38, -20, 40, 1.0f, &sx);
        CHECK(nx - 20 * sx >= cx && nx - 20 * sx + 40 * sx <= cx + cw,
              "PAR: icone personagem cabe na celula");
        /* nomes: texto FontM aprox 26*0,58*escala por caractere;
         * personagem 0,42 na celula 76, copa 0,48 na celula 92
         * (Lightning Cup e' o maior; NFTR real e' mais estreita) */
        CHECK(26 * 0.58f * 0.42f * 11 <= 76,
              "nome personagem maior (Donkey Kong) cabe na celula");
        CHECK(26 * 0.58f * 0.42f * 3 <= 92,
              "estrelas copa (***) cabem na celula");
    }

    printf(fails ? "RESULTADO: %d FALHAS\n" : "RESULTADO: TUDO OK\n",
           fails);
    return fails ? 1 : 0;
}
