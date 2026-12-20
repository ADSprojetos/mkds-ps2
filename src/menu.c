/* menu.c - maquina de estados de menus estilo MKDS + desenho gsKit.
 * Logica pura e host-testavel (tests/menu_host_test.c); o desenho
 * segue o padrao do hud.c: primitivas gsKit, FontM ASCII (sem
 * acentos), area segura CRT x=[32,600] y=[22,426], Z 65200+.
 * Nomes de copas/pistas/personagens/karts sao os reais do Mario
 * Kart DS; atributos sao aproximacoes de tabela publica (0..100),
 * NAO dados da ROM - a fisica usa o kartphysicalparam convertido. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "mkds_font.h"

/* ================= dados ================= */
const char *const menu_cup_names[MENU_CUPS] = {
    "Mushroom Cup", "Flower Cup", "Star Cup", "Special Cup",   /* Nitro */
    "Shell Cup", "Banana Cup", "Leaf Cup", "Lightning Cup"     /* Retro */
};
const char *const menu_track_names[MENU_TRACKS] = {
    "Figure-8 Circuit", "Yoshi Falls", "Cheep Cheep Beach",
    "Luigi's Mansion",
    "Desert Hills", "Delfino Square", "Waluigi Pinball", "Shroom Ridge",
    "DK Pass", "Tick-Tock Clock", "Mario Circuit", "Airship Fortress",
    "Wario Stadium", "Peach Gardens", "Bowser Castle", "Rainbow Road",
    "SNES Mario Circuit 1", "N64 Moo Moo Farm", "GBA Peach Circuit",
    "GCN Luigi Circuit",
    "SNES Donut Plains 1", "N64 Frappe Snowland", "GBA Bowser Castle 2",
    "GCN Baby Park",
    "SNES Koopa Beach 2", "N64 Choco Mountain", "GBA Luigi Circuit",
    "GCN Mushroom Bridge",
    "SNES Choco Island 2", "N64 Banshee Boardwalk", "GBA Sky Garden",
    "GCN Yoshi Circuit"
};
const char *const menu_battle_names[MENU_BATTLE_ARENAS] = {
    "Nintendo DS", "Twilight House", "Palm Shore", "Tart Top",
    "N64 Block Fort", "GCN Pipe Plaza"
};
/* Rotulos originais do BMG kart_select.bmg (indices 0..5, ROM
 * europeia; conferidos no font.mk2f da fase 13). Sao o fallback
 * sem asset; com asset, menu_stat_label le o texto da ROM. */
const char *const menu_stat_names[MENU_STAT_COUNT] = {
    "SPEED", "ACCELERATION", "WEIGHT", "HANDLING", "DRIFT", "ITEMS"
};
const char *menu_stat_label(int i)
{
    const char *s;
    if (i < 0 || i >= MENU_STAT_COUNT) return NULL;
    s = font_bmg_string("kart_select", i);
    return (s && s[0] && !strchr(s, '\x01')) ? s : menu_stat_names[i];
}
/* stats: velocidade, aceleracao, peso, manuseio, drift, itens */
const MenuCharInfo menu_chars[MENU_CHARS] = {
    { "Mario",       {65,70,55,60,55,65}, 1 },
    { "Luigi",       {68,72,52,70,35,65}, 1 },
    { "Peach",       {45,72,35,50,95,65}, 0 },
    { "Yoshi",       {52,88,38,82,40,65}, 0 },
    { "Toad",        {38,85,30,65,65,65}, 0 },
    { "Donkey Kong", {78,45,85,35,75,65}, 2 },
    { "Wario",       {86,48,88,48,48,65}, 2 },
    { "Bowser",      {95,28,100,28,66,65}, 2 },
    { "Daisy",       {63,64,50,42,86,65}, 1 },
    { "Dry Bones",   {30,98,25,95,47,65}, 0 },
    { "Waluigi",     {70,62,55,57,58,65}, 1 },
    { "R.O.B.",      {95,52,92,65,27,65}, 2 }
};
const MenuKartInfo menu_karts[MENU_KARTS] = {
    { "Standard MR", 0, {66,73,55,56,57,67} },
    { "B Dasher", 0, {59,68,55,53,56,100} },
    { "Shooting Star", 0, {67,75,50,60,59,33} },
    { "Standard LG", 1, {71,74,52,73,31,67} },
    { "Poltergust 4000", 1, {75,76,55,77,32,33} },
    { "Streamliner", 1, {65,71,48,68,30,100} },
    { "Standard PC", 2, {47,73,35,48,98,67} },
    { "Royale", 2, {41,69,40,43,95,100} },
    { "Light Tripper", 2, {50,75,30,50,100,33} },
    { "Standard YS", 3, {55,90,38,85,39,67} },
    { "Egg 1", 3, {58,92,35,89,41,33} },
    { "Cucumber", 3, {49,88,40,80,36,100} },
    { "Standard TD", 4, {39,85,30,64,67,67} },
    { "Mushmellow", 4, {43,87,32,70,70,33} },
    { "4-Wheel Cradle", 4, {33,85,28,61,65,100} },
    { "Standard DK", 5, {80,47,85,34,78,67} },
    { "Rambi Rider", 5, {75,44,90,30,75,100} },
    { "Wildlife", 5, {83,49,82,37,79,33} },
    { "Standard WR", 6, {88,49,88,47,48,67} },
    { "Brute", 6, {93,53,92,50,49,33} },
    { "Dragonfly", 6, {83,46,85,45,45,100} },
    { "Standard BW", 7, {97,29,100,28,68,67} },
    { "Tyrant", 7, {90,25,100,25,65,100} },
    { "Hurricane", 7, {100,34,95,31,69,33} },
    { "Standard DS", 8, {65,65,50,39,88,67} },
    { "Power Flower", 8, {60,70,48,45,85,100} },
    { "Light Dancer", 8, {67,66,45,43,89,33} },
    { "Standard DB", 9, {30,99,25,97,47,67} },
    { "Banisher", 9, {25,97,28,92,45,100} },
    { "Dry Bomber", 9, {34,100,22,100,49,33} },
    { "Standard WL", 10, {71,63,55,56,58,67} },
    { "Gold Mantis", 10, {76,66,60,60,59,33} },
    { "Zipper", 10, {80,60,52,55,62,100} },
    { "Standard RB", 11, {97,53,92,66,26,67} },
    { "ROB-BLS", 11, {100,55,95,69,28,33} },
    { "ROB-LGS", 11, {92,58,90,63,24,100} }
};
/* Paleta estilo editor do MKDS (0 = transparente). */
const u8 menu_emblem_palette[16][3] = {
    {0,0,0},       {255,255,255}, {0,0,0},       {128,128,128},
    {255,0,0},     {255,128,0},   {255,220,0},   {0,200,0},
    {0,160,255},   {0,0,220},     {160,0,255},   {255,0,160},
    {255,180,200}, {160,100,40},  {255,220,180}, {0,220,200}
};

/* ================= helpers de desbloqueio ================= */
int menu_char_unlocked(const MenuState *st, int c)
{ return c >= 0 && c < MENU_CHARS && (st->save->chars_unlocked >> c & 1); }
int menu_cup_unlocked(const MenuState *st, int cup)
{ return cup >= 0 && cup < MENU_CUPS && (st->save->cups_unlocked >> cup & 1); }
int menu_cc_unlocked(const MenuState *st, int cc)
{ return cc >= 0 && cc < MKDS_CC_COUNT && (st->save->cc_unlocked >> cc & 1); }
int menu_kart_unlocked(const MenuState *st, int k)
{ return k >= 0 && k < MENU_KARTS && (st->save->karts_unlocked >> k & 1ull); }

/* ================= emblema (copia de trabalho) ================= */
int menu_emblem_get(const MenuState *st, int x, int y)
{
    if (x < 0 || x > 31 || y < 0 || y > 31) return 0;
    return st->emb_pixels[y * 32 + x] & 0x0F;
}
void menu_emblem_set(MenuState *st, int x, int y, int color)
{
    if (x < 0 || x > 31 || y < 0 || y > 31) return;
    st->emb_pixels[y * 32 + x] = (u8)(color & 0x0F);
}
void menu_emblem_pack(const MenuState *st, u8 out[32 * 32 / 2])
{
    for (int i = 0; i < 32 * 32; i += 2)
        out[i / 2] = (u8)((st->emb_pixels[i] << 4) |
                          (st->emb_pixels[i + 1] & 0x0F));
}
void menu_emblem_unpack(MenuState *st, const u8 in[32 * 32 / 2])
{
    for (int i = 0; i < 32 * 32; i += 2) {
        st->emb_pixels[i] = (u8)(in[i / 2] >> 4);
        st->emb_pixels[i + 1] = (u8)(in[i / 2] & 0x0F);
    }
}

/* Descricoes de modo em pt-BR (texto proprio, documentado):
 * PROVA (fase 8 frente C, ROM europeia): a tela original
 * single_play_select_mode NAO tem descricao nenhuma - nem
 * sprite, nem BMG, nem BNLL. Inventario completo dos arquivos
 * da tela: Menu_us/common/single_play_select_mode_{m,s}.bncl,
 * .nce.{ncer,ncgr}, _s.bnbl e Menu/common/.._o.NCLR; nao existe
 * .bnll da tela em nenhum .carc da ROM. A celula unica da tela
 * de cima (mode_m00, 256x40) e' so o titulo "SELECT MODE"; a
 * tela de baixo tem 11 celulas: 5 botoes on/off (btn_*_on/off)
 * + a sombra preta (mode_s10). Na decompilacao (mkds-main,
 * src/Main/Menu/menu.c) InitLayoutTable recebe bnll=NULL nas
 * duas telas. Logo nao ha sprite original de descricao p/
 * usar: a linha pt-BR abaixo e' ajuda propria (adaptacao de
 * tela unica), nao substituicao de texto original. */
static const char *const mode_desc[5] = {
    "4 pistas por copa, pontos e trofeu",
    "Corra contra o relogio e bata recordes",
    "Serie de corridas: regras, CPU e equipes",
    "Balloon Battle e Shine Runners",
    "7 fases de missoes e chefes"
};
const char *menu_mode_description(int mode)
{
    return (mode >= 0 && mode < 5) ? mode_desc[mode] : NULL;
}

/* Mesmas faixas de f6_vs_rules_valid() (fase6.c). */
int menu_vs_rules_valid(const MenuRaceConfig *cfg)
{
    if (!cfg) return 0;
    if (!(cfg->cc_value == 50 || cfg->cc_value == 100 ||
          cfg->cc_value == 150)) return 0;
    if (cfg->vs_cpu < 0 || cfg->vs_cpu > 3) return 0;
    if (cfg->vs_track_list < 0 || cfg->vs_track_list > 2) return 0;
    if (cfg->vs_rule == MENU_VS_RULE_WIN) {
        if (cfg->vs_rule_count < 1 || cfg->vs_rule_count > 10)
            return 0;
    } else if (cfg->vs_rule == MENU_VS_RULE_RACE) {
        if (cfg->vs_rule_count < 1 || cfg->vs_rule_count > 32)
            return 0;
    } else if (cfg->vs_rule == MENU_VS_RULE_FREE) {
        if (cfg->vs_rule_count != 0) return 0;
    } else return 0;
    if (cfg->vs_teams < 0 || cfg->vs_teams > 2) return 0;
    if (cfg->track < 0 || cfg->track > 31) return 0;
    if (cfg->vs_player_team < 0 || cfg->vs_player_team > 1) return 0;
    return 1;
}

/* ================= inicializacao ================= */
static int clampi(int v, int lo, int hi)
{ return v < lo ? lo : (v > hi ? hi : v); }

void menu_init(MenuState *st, MkdsSave *save)
{
    memset(st, 0, sizeof(*st));
    if (!save) {
        save_defaults(&st->dummy_save);
        save = &st->dummy_save;
    }
    st->save = save;
    st->screen = MENU_ST_TITLE;
    st->config.mode = clampi(save->last_mode, 0, 4);
    st->config.cc = clampi(save->last_cc, 0, MKDS_CC_COUNT - 1);
    st->config.character = clampi(save->last_char, 0, MENU_CHARS - 1);
    st->config.kart = clampi(save->last_kart, 0, MENU_KARTS - 1);
    st->config.cup = 0;
    st->config.track = 0;
    /* VS: defaults = serie que o main fixava antes da fase 7
     * (Normal/ordenada/Race Count 4/sem equipes), p/ confirmar
     * direto nao mudar o comportamento. Win Count comeca em 3. */
    st->config.vs_cpu = MENU_VS_CPU_NORMAL;
    st->config.vs_track_list = MENU_VS_LIST_ORDERED;
    st->config.vs_rule = MENU_VS_RULE_RACE;
    st->config.vs_teams = MENU_VS_TEAMS_OFF;
    st->config.vs_player_team = 0;
    st->vs_win_count = 3;
    st->vs_race_count = 4;
    st->config.vs_rule_count = st->vs_race_count;
    st->emb_color = 4; /* vermelho */
    menu_emblem_unpack(st, save->emblem);
}

void menu_reset_to_title(MenuState *st)
{
    st->screen = MENU_ST_TITLE;
    st->stack_depth = 0;
    st->cursor = 0;
}

void menu_show_results(MenuState *st, const MenuResultEntry *entries,
                       int count, int player_idx, int trophy)
{
    st->result_count = clampi(count, 0, 8);
    for (int i = 0; i < st->result_count; i++)
        st->results[i] = entries[i];
    st->result_player = player_idx;
    st->result_trophy = clampi(trophy, 0, 3);
    st->result_mission_grade = 0;
    st->result_mission_score = 0;
    st->result_mission_has_score = 0;
    st->result_start_frame = st->frame; /* fase 13: idade=0 */
    st->result_mission_prev_grade = 0;
    st->result_tt = 0;
    st->result_tt_new_total = 0;
    st->result_tt_new_lap = 0;
    st->result_tt_best_lap_ms = 0;
    /* Compatibilidade com o main atual (fase 12): ele chama
     * menu_show_results(..., mission.stars) apos a missao, e
     * stars agora e' 0..3 (grade 5/6/7) - sem isto viraria
     * "Trofeu de Bronze/Prata/Ouro". Com config.mode=missao,
     * trophy 1..3 e' lido como estrelas (grade = trophy+4).
     * Letra (grade 2..4, stars=0) nao da p/ distinguir de
     * falha por este caminho: precisa menu_show_mission_result. */
    if (st->config.mode == MENU_MODE_MISSION &&
        st->result_count == 1 && st->result_trophy >= 1) {
        st->result_mission_grade = st->result_trophy + 4;
        st->result_trophy = 0;
    }
    st->screen = MENU_ST_RESULTS;
    st->stack_depth = 0;
    st->cursor = 0;
}

void menu_show_mission_result(MenuState *st,
                              const MenuResultEntry *entries,
                              int count, int player_idx,
                              int grade, int score)
{
    menu_show_mission_result_ex(st, entries, count, player_idx,
                                grade, score, 0);
}

void menu_show_mission_result_ex(MenuState *st,
                                 const MenuResultEntry *entries,
                                 int count, int player_idx,
                                 int grade, int score,
                                 int prev_grade)
{
    menu_show_results(st, entries, count, player_idx, 0);
    if (grade >= 2 && grade <= 7) {
        st->result_mission_grade = grade;
        st->result_mission_score = score;
        st->result_mission_has_score = 1;
        st->result_mission_prev_grade =
            prev_grade >= 2 && prev_grade <= 7 ? prev_grade : 0;
    }
}

void menu_show_tt_result(MenuState *st,
                         const MenuResultEntry *entries,
                         int count, int player_idx,
                         int new_total, int new_lap,
                         u32 best_lap_ms)
{
    menu_show_results(st, entries, count, player_idx, 0);
    st->result_tt = 1;
    st->result_tt_new_total = new_total != 0;
    st->result_tt_new_lap = new_lap != 0;
    st->result_tt_best_lap_ms = best_lap_ms;
}

/* ================= nota de missao (fase 12) =================
 * Tabela original (decompilacao): ComputeMissionRecordValue
 * (cup_records.c) grade 2..7 por score; GradeStrings[grade] =
 * E,D,C,B,A nas telas LVsel/MSsel p/ grade <=4 (missao so
 * alcanca C/B/A) e sprite RANK+1/2/3 estrelas p/ 5/6/7.
 * Celulas conferidas no BNCL da ROM europeia
 * (Menu_us.carc:mr/Mission_run_LVsel_s_7.bncl entrada
 * [nivel][7..10] -> celulas 14,15,16,17; MSsel_s.bncl entrada
 * [missao][5..8] -> celulas 5,6,7,8; a celula e' a placa
 * "RANK" e as de estrela tem 30/60/76 px amarelos = 1/2/3
 * estrelas). Imagens ja estao no bundle select2 dos assets
 * fase 11 (mission_lv_s14..17 / mission_ms_s05..08), entao
 * nao precisa regenerar assets. */
const char *menu_mission_grade_label(int grade)
{
    static const char *n[8] = {"E", "D", "C", "B", "A",
                               "1*", "2*", "3*"};
    return grade >= 0 && grade <= 7 ? n[grade] : NULL;
}
const char *menu_mission_grade_sprite(int level_screen, int grade)
{
    static const char *lv[4] = {"mission_lv_s14", "mission_lv_s15",
                                "mission_lv_s16", "mission_lv_s17"};
    static const char *ms[4] = {"mission_ms_s05", "mission_ms_s06",
                                "mission_ms_s07", "mission_ms_s08"};
    int i = grade <= 4 ? 0 : grade - 4; /* letra=placa, 5/6/7=1/2/3* */
    if (grade < 2 || grade > 7) return NULL;
    return level_screen ? lv[i] : ms[i];
}
int menu_mission_grade_from_save(int slot)
{
    return slot >= 1 && slot <= 6 ? slot + 1 : 0;
}
int menu_mission_level_grade(const MkdsSave *save, int level)
{
    /* GetMissionRunLVselMinRecordValue fiel (ver fase6.h). */
    int result = 8, i;
    if (!save || level < 0 || level >= MENU_MISSION_LEVELS)
        return 0;
    for (i = 0; i < MENU_MISSIONS_PER_LEVEL; i++) {
        int grade = menu_mission_grade_from_save(
            save->mission_rank[level * MENU_MISSIONS_PER_LEVEL + i]);
        if (grade) {
            if (grade < result) result = grade;
        } else {
            result = 9;
        }
    }
    return result >= 2 && result <= 7 ? result : 0;
}

/* ================= resultado original (fase 13) =================
 * Sprite race_goal_mr_m (celula 7-grade) + slide/piscar de
 * DrawRaceGoalMMissionRun (race_goal_m.c) e novo recorde do TT
 * (race_goal_times.c tela de cima, race_new_record_ta.c tabela
 * da tela de baixo). Numeros conferidos na decompilacao; a
 * tela de recordes do menu nao pisca no original. */
const char *menu_mission_result_sprite(int grade)
{
    static const char *n[8] = {"goal_mr07", "goal_mr06",
                               "goal_mr05", "goal_mr04",
                               "goal_mr03", "goal_mr02",
                               "goal_mr01", "goal_mr00"};
    return grade >= 0 && grade <= 7 ? n[grade] : NULL;
}
int menu_mission_grade_slide_offset_ds(int frame)
{
    /* InterpolateS16(1=cosseno, -128, 0, frame, 20) tabelado:
     * -128 + 64*(1-cos(pi*frame/20)) arredondado. */
    static const int off[21] = {-128, -127, -125, -121, -116,
                                -109, -102, -93,  -84,  -74,
                                -64,  -54,  -44,  -35,  -26,
                                -19,  -12,  -7,   -3,   -1, 0};
    if (frame <= 0) return -128;
    if (frame >= 20) return 0;
    return off[frame];
}
int menu_mission_grade_blink_visible(int frame, int prev_grade,
                                     int grade)
{
    int blink;
    if (prev_grade < 2 || prev_grade > 7 || grade <= prev_grade)
        return 1; /* sem recorde anterior/melhora: nao pisca */
    if (frame < 0x1e) return 1;
    blink = frame - 10;
    if (blink < 0x54 && blink % 12 >= 8) return 0;
    return 1;
}
int menu_tt_new_record_visible(int frame)
{
    /* DrawRaceNewRecordTaRow: some com cycleFrames >= 0x10,
     * ciclo de 0x18 frames (mCycleFrames). */
    int f = frame % 24;
    if (f < 0) f += 24;
    return f < 16;
}
void menu_tt_record_cycle_rgb(int frame, int *r, int *g, int *b)
{
    /* UpdateRaceGoalTimes: ciclo 16, quartos de 4, conjuntos
     * +0 (branco), +13 (amarelo), +26 (vermelho), +13. */
    static const int rgb[4][3] = {{255, 255, 255},
                                  {255, 198, 0},
                                  {255, 90, 90},
                                  {255, 198, 0}};
    int f = frame % 16, set;
    if (f < 0) f += 16;
    set = f / 4;
    if (r) *r = rgb[set][0];
    if (g) *g = rgb[set][1];
    if (b) *b = rgb[set][2];
}

/* ================= navegacao ================= */
static void go(MenuState *st, MenuScreen next, int cursor)
{
    if (st->stack_depth < 10)
        st->stack[st->stack_depth++] = st->screen;
    st->screen = next;
    st->cursor = cursor;
    st->rep_dir = 0;
    st->rep_timer = 0;
}
static void back(MenuState *st)
{
    st->screen = st->stack_depth > 0 ? st->stack[--st->stack_depth]
                                     : MENU_ST_MAIN;
    st->cursor = 0;
    /* Reposiciona o cursor no item que levou ate aqui, quando da. */
    switch (st->screen) {
    case MENU_ST_MAIN: st->cursor = 0; break;
    case MENU_ST_MODE: st->cursor = st->config.mode; break;
    case MENU_ST_CC: st->cursor = st->config.cc; break;
    case MENU_ST_CHARACTER: st->cursor = st->config.character; break;
    case MENU_ST_KART: st->cursor = st->config.kart % 3; break;
    case MENU_ST_CUP: st->cursor = st->config.cup; break;
    case MENU_ST_TRACK: st->cursor = st->config.track % 4; break;
    case MENU_ST_VS_RULES: st->cursor = 5; break; /* volta no OK */
    default: break;
    }
    st->rep_dir = 0;
    st->rep_timer = 0;
}

/* Direcao com repeticao: dispara na borda, repete apos ~18 frames
 * a cada 5 (emblema: 12/3 p/ desenhar sem arrastar). Retorna bits
 * MENU_BTN_UP/DOWN/LEFT/RIGHT que "dispararam" neste frame. */
static u16 dir_fired(MenuState *st, u16 held, float lx, float ly)
{
    int dir = 0;
    if ((held & MENU_BTN_UP) || ly < -0.5f) dir |= MENU_BTN_UP;
    if ((held & MENU_BTN_DOWN) || ly > 0.5f) dir |= MENU_BTN_DOWN;
    if ((held & MENU_BTN_LEFT) || lx < -0.5f) dir |= MENU_BTN_LEFT;
    if ((held & MENU_BTN_RIGHT) || lx > 0.5f) dir |= MENU_BTN_RIGHT;
    if (!dir) { st->rep_dir = 0; st->rep_timer = 0; return 0; }
    if (dir != st->rep_dir) {
        st->rep_dir = dir;
        st->rep_timer = (st->screen == MENU_ST_EMBLEM) ? 12 : 18;
        return (u16)dir;
    }
    if (--st->rep_timer <= 0) {
        st->rep_timer = (st->screen == MENU_ST_EMBLEM) ? 3 : 5;
        return (u16)dir;
    }
    return 0;
}

/* Move cursor em lista vertical (wrap) ou grade (cols>1, sem wrap
 * horizontal p/ nao pular de linha sem querer). */
static void move_cursor(MenuState *st, u16 dir, int count, int cols)
{
    int c = st->cursor;
    if (cols <= 1) {
        if (dir & MENU_BTN_UP) c--;
        if (dir & MENU_BTN_DOWN) c++;
        c = (c % count + count) % count;
    } else {
        int rows = (count + cols - 1) / cols;
        int x = c % cols, y = c / cols;
        if (dir & MENU_BTN_LEFT) x = (x + cols - 1) % cols;
        if (dir & MENU_BTN_RIGHT) x = (x + 1) % cols;
        if (dir & MENU_BTN_UP) y = (y + rows - 1) % rows;
        if (dir & MENU_BTN_DOWN) y = (y + 1) % rows;
        c = y * cols + x;
        if (c >= count) c = count - 1;
    }
    st->cursor = c;
}

/* Resolve vs_rule_count a partir das contagens guardadas
 * (Win/Race separados, como mWinCount/mRaceCount originais) e
 * clampa os campos vs_* nas faixas de f6_vs_rules_valid(). */
static void vs_sync(MenuState *st)
{
    MenuRaceConfig *cfg = &st->config;
    st->vs_win_count = clampi(st->vs_win_count, 1, 10);
    st->vs_race_count = clampi(st->vs_race_count, 1, 32);
    cfg->vs_cpu = clampi(cfg->vs_cpu, 0, 3);
    cfg->vs_track_list = clampi(cfg->vs_track_list, 0, 2);
    cfg->vs_rule = clampi(cfg->vs_rule, 0, 2);
    cfg->vs_teams = clampi(cfg->vs_teams, 0, 2);
    cfg->vs_player_team = clampi(cfg->vs_player_team, 0, 1);
    cfg->vs_rule_count = cfg->vs_rule == MENU_VS_RULE_WIN
        ? st->vs_win_count
        : cfg->vs_rule == MENU_VS_RULE_RACE ? st->vs_race_count : 0;
}

/* Esquerda/Direita numa linha das regras: gira com wrap, como o
 * original (MoveSelectRaceRuleValueNext/Previous). Mirror
 * bloqueado e pulado (IsSelectRaceRuleValueAllowed). Nota de
 * adaptacao: no DS single-player CPU=Off e Teams=Choose sao
 * proibidos (so multiplayer); aqui expomos todos os valores
 * que a logica fase6 suporta, senao sem-CPU/escolher-equipe
 * ficariam inalcancaveis no offline. */
static void vs_adjust(MenuState *st, int delta)
{
    MenuRaceConfig *cfg = &st->config;
    switch (st->cursor) {
    case 0: /* motor */
        do {
            cfg->cc = (cfg->cc + delta + 4) % 4;
        } while (cfg->cc == MKDS_CC_MIRROR &&
                 !menu_cc_unlocked(st, cfg->cc));
        break;
    case 1: cfg->vs_cpu = (cfg->vs_cpu + delta + 4) % 4; break;
    case 2:
        cfg->vs_track_list = (cfg->vs_track_list + delta + 3) % 3;
        break;
    case 3: cfg->vs_rule = (cfg->vs_rule + delta + 3) % 3; break;
    case 4: cfg->vs_teams = (cfg->vs_teams + delta + 3) % 3; break;
    default: break; /* OK */
    }
    vs_sync(st);
}

static MenuAction start_race(MenuState *st)
{
    MenuRaceConfig *cfg = &st->config;
    static const int cc_values[4] = {50, 100, 150, 150};
    cfg->cc_value = cc_values[clampi(cfg->cc, 0, 3)];
    cfg->mirror = (cfg->cc == MKDS_CC_MIRROR);
    vs_sync(st);
    st->save->last_mode = (u8)cfg->mode;
    st->save->last_cc = (u8)cfg->cc;
    st->save->last_char = (u8)cfg->character;
    st->save->last_kart = (u8)cfg->kart;
    return MENU_ACTION_START_RACE;
}

MenuAction menu_update_ex(MenuState *st, u16 pressed, u16 held,
                          float lx, float ly)
{
    st->frame++;
    u16 dir = dir_fired(st, held, lx, ly);
    int confirm = (pressed & MENU_BTN_CROSS) != 0;
    int confirm_start = confirm || (pressed & MENU_BTN_START);
    int cancel = (pressed & (MENU_BTN_TRIANGLE | MENU_BTN_CIRCLE)) != 0;

    switch (st->screen) {
    case MENU_ST_TITLE:
        if (confirm_start) go(st, MENU_ST_MAIN, 0);
        break;

    case MENU_ST_MAIN:
        move_cursor(st, dir, 4, 1);
        if (cancel) { st->screen = MENU_ST_TITLE; st->stack_depth = 0; }
        else if (confirm_start) {
            if (st->cursor == 0) go(st, MENU_ST_MODE, st->config.mode);
            else if (st->cursor == 1) { st->records_page = 0;
                                        go(st, MENU_ST_RECORDS, 0); }
            else if (st->cursor == 2) go(st, MENU_ST_OPTIONS, 0);
            else { menu_emblem_unpack(st, st->save->emblem);
                   st->emb_x = st->emb_y = 0;
                   go(st, MENU_ST_EMBLEM, 0); }
        }
        break;

    case MENU_ST_MODE:
        move_cursor(st, dir, 5, 1);
        if (cancel) back(st);
        else if (confirm_start) {
            st->config.mode = st->cursor;
            if (st->cursor == MENU_MODE_TIME_TRIAL ||
                st->cursor == MENU_MODE_MISSION) {
                st->config.cc = MKDS_CC_150; /* sem cilindrada */
                go(st, MENU_ST_CHARACTER, st->config.character);
            } else if (st->cursor == MENU_MODE_VS) {
                /* Motor e a 1a linha das regras (tela original);
                 * nao passa pela tela de cilindrada. */
                vs_sync(st);
                go(st, MENU_ST_VS_RULES, 0);
            } else
                go(st, MENU_ST_CC, st->config.cc);
        }
        break;

    case MENU_ST_CC:
        move_cursor(st, dir, 4, 1);
        if (cancel) back(st);
        else if (confirm_start) {
            if (!menu_cc_unlocked(st, st->cursor))
                return MENU_ACTION_DENIED;
            st->config.cc = st->cursor;
            go(st, MENU_ST_CHARACTER, st->config.character);
        }
        break;

    case MENU_ST_VS_RULES: {
        /* 5 linhas (motor/CPU/lista/regra/equipes) + OK, como o
         * mRow/mOnButton original. Cima/Baixo linha, Esq/Dir
         * valor, L1/R1 contagem (Win/Race) ou equipe (Choose),
         * X proxima linha/OK, START confirma de qualquer linha. */
        move_cursor(st, dir & (MENU_BTN_UP | MENU_BTN_DOWN), 6, 1);
        if (dir & MENU_BTN_LEFT) vs_adjust(st, -1);
        if (dir & MENU_BTN_RIGHT) vs_adjust(st, +1);
        int count_delta = 0;
        if (pressed & MENU_BTN_R1) count_delta = +1;
        if (pressed & MENU_BTN_L1) count_delta = -1;
        if (!count_delta && (held & (MENU_BTN_L1 | MENU_BTN_R1)) &&
            st->frame % 6 == 0)
            count_delta = (held & MENU_BTN_R1) ? +1 : -1;
        if (count_delta && st->cursor == 3 &&
            st->config.vs_rule != MENU_VS_RULE_FREE) {
            if (st->config.vs_rule == MENU_VS_RULE_WIN)
                st->vs_win_count += count_delta;
            else
                st->vs_race_count += count_delta;
            vs_sync(st);
        } else if ((pressed & (MENU_BTN_L1 | MENU_BTN_R1)) &&
                   st->cursor == 4 &&
                   st->config.vs_teams == MENU_VS_TEAMS_CHOOSE) {
            st->config.vs_player_team ^= 1;
            vs_sync(st);
        }
        if (cancel) back(st);
        else if ((pressed & MENU_BTN_START) ||
                 (confirm && st->cursor == 5)) {
            if (!menu_cc_unlocked(st, st->config.cc))
                return MENU_ACTION_DENIED;
            vs_sync(st);
            go(st, MENU_ST_CHARACTER, st->config.character);
        } else if (confirm) {
            st->cursor++;
        }
        break;
    }

    case MENU_ST_CHARACTER:
        move_cursor(st, dir, MENU_CHARS, 4);
        if (cancel) back(st);
        else if (confirm_start) {
            if (!menu_char_unlocked(st, st->cursor))
                return MENU_ACTION_DENIED;
            st->config.character = st->cursor;
            int slot = (st->config.kart / 3 == st->cursor)
                       ? st->config.kart % 3 : 0;
            go(st, MENU_ST_KART, slot);
        }
        break;

    case MENU_ST_KART: {
        /* Fase 11: os 3 karts viraram faixa horizontal embaixo
         * (stats BNLL ocupam a esquerda); Esq/Cima e Dir/Baixo
         * andam na faixa, com wrap. */
        if (dir & (MENU_BTN_LEFT | MENU_BTN_UP))
            st->cursor = (st->cursor + MENU_KARTS_PER_CHAR - 1) %
                         MENU_KARTS_PER_CHAR;
        if (dir & (MENU_BTN_RIGHT | MENU_BTN_DOWN))
            st->cursor = (st->cursor + 1) % MENU_KARTS_PER_CHAR;
        if (cancel) back(st);
        else if (confirm_start) {
            int kart = st->config.character * 3 + st->cursor;
            if (!menu_kart_unlocked(st, kart))
                return MENU_ACTION_DENIED;
            st->config.kart = kart;
            if (st->config.mode == MENU_MODE_BATTLE)
                go(st, MENU_ST_BATTLE, 0);
            else if (st->config.mode == MENU_MODE_MISSION) {
                st->mission_step = 0;   /* comeca na escolha de fase */
                st->mission_level = 0;
                go(st, MENU_ST_MISSION, 0);
            }
            else
                go(st, MENU_ST_CUP, st->config.cup);
        }
        break;
    }

    case MENU_ST_CUP: {
        /* Fase 11: grade 4 colunas x 2 linhas (linha 0 = Nitro,
         * linha 1 = Retro) na faixa livre acima das barras de
         * pista BNLL; Esq/Dir anda na linha, Cima/Baixo troca
         * de linha. cursor = indice da copa. */
        int group = st->cursor / 4, row = st->cursor % 4;
        if (dir & MENU_BTN_LEFT) row = (row + 3) % 4;
        if (dir & MENU_BTN_RIGHT) row = (row + 1) % 4;
        if (dir & (MENU_BTN_UP | MENU_BTN_DOWN)) group ^= 1;
        st->cursor = group * 4 + row;
        if (cancel) back(st);
        else if (confirm_start) {
            if (!menu_cup_unlocked(st, st->cursor))
                return MENU_ACTION_DENIED;
            st->config.cup = st->cursor;
            if (st->config.mode == MENU_MODE_GRAND_PRIX) {
                st->config.track = st->cursor * 4;
                return start_race(st);
            }
            go(st, MENU_ST_TRACK, 0);
        }
        break;
    }

    case MENU_ST_TRACK:
        move_cursor(st, dir, 4, 1);
        if (cancel) back(st);
        else if (confirm_start) {
            st->config.track = st->config.cup * 4 + st->cursor;
            return start_race(st);
        }
        break;

    case MENU_ST_BATTLE:
        if (pressed & (MENU_BTN_L1 | MENU_BTN_R1))
            st->config.battle_kind ^= 1; /* Balloon <-> Shine Runners */
        move_cursor(st, dir, MENU_BATTLE_ARENAS, 2);
        if (cancel) back(st);
        else if (confirm_start) {
            st->config.cup = -1;
            st->config.track = st->cursor;
            return start_race(st);
        }
        break;

    case MENU_ST_MISSION:
        /* Fase 11: fluxo original em 2 passos (LVsel -> MSsel).
         * Passo 0: grade 3x3 de fases (7a centrada embaixo,
         * como o Mission_run_LVsel_s_7); passo 1: grade 3x3 de
         * missoes com o chefe no centro (Mission_run_MSsel_s:
         * numeros 1-8 ao redor, chefe sem numero no meio).
         * cursor = fase (passo 0) ou missao 0..8 (passo 1). */
        if (st->mission_step == 0) {
            move_cursor(st, dir, MENU_MISSION_LEVELS, 3);
            if (cancel) back(st);
            else if (confirm_start) {
                st->mission_level = st->cursor;
                st->mission_step = 1;
                st->cursor = 0;
            }
        } else {
            /* missao -> celula visual (col,linha) da grade 3x3 */
            static const int cell_col[9] = {0,1,2,0,2,0,1,2,1};
            static const int cell_row[9] = {0,0,0,1,1,2,2,2,1};
            static const int cell_mission[9] = {0,1,2,3,8,4,5,6,7};
            if (st->cursor < 0 || st->cursor > 8) st->cursor = 0;
            int col = cell_col[st->cursor];
            int row = cell_row[st->cursor];
            if (dir & MENU_BTN_LEFT) col = (col + 2) % 3;
            if (dir & MENU_BTN_RIGHT) col = (col + 1) % 3;
            if (dir & MENU_BTN_UP) row = (row + 2) % 3;
            if (dir & MENU_BTN_DOWN) row = (row + 1) % 3;
            st->cursor = cell_mission[row * 3 + col];
            if (cancel) {
                st->mission_step = 0;
                st->cursor = st->mission_level;
            } else if (confirm_start) {
                st->config.cup = st->mission_level; /* fase 0..6 */
                st->config.track = st->cursor;      /* missao 0..8 */
                return start_race(st);
            }
        }
        break;

    case MENU_ST_RESULTS:
        if (confirm_start || cancel) {
            st->screen = MENU_ST_MAIN;
            st->stack_depth = 0;
            st->cursor = 0;
        }
        break;

    case MENU_ST_RECORDS:
        if ((dir & MENU_BTN_DOWN) || (pressed & MENU_BTN_R1))
            st->records_page = (st->records_page + 1) %
                               menu_records_pages();
        if ((dir & MENU_BTN_UP) || (pressed & MENU_BTN_L1))
            st->records_page = (st->records_page +
                                menu_records_pages() - 1) %
                               menu_records_pages();
        if (cancel || confirm) back(st);
        break;

    case MENU_ST_OPTIONS: {
        move_cursor(st, dir & (MENU_BTN_UP | MENU_BTN_DOWN), 4, 1);
        int delta = (dir & MENU_BTN_RIGHT) ? 1 :
                    (dir & MENU_BTN_LEFT) ? -1 : 0;
        if (delta) {
            u8 *opt = &st->save->options[st->cursor];
            int max = (st->cursor <= 1) ? 10 :
                      (st->cursor == 2) ? 2 : 1;
            *opt = (u8)clampi(*opt + delta, 0, max);
        }
        if (cancel || confirm) { back(st); return MENU_ACTION_SAVE; }
        break;
    }

    case MENU_ST_EMBLEM: {
        if (dir & MENU_BTN_LEFT) st->emb_x = clampi(st->emb_x - 1, 0, 31);
        if (dir & MENU_BTN_RIGHT) st->emb_x = clampi(st->emb_x + 1, 0, 31);
        if (dir & MENU_BTN_UP) st->emb_y = clampi(st->emb_y - 1, 0, 31);
        if (dir & MENU_BTN_DOWN) st->emb_y = clampi(st->emb_y + 1, 0, 31);
        if (pressed & MENU_BTN_L1)
            st->emb_color = (st->emb_color + 15) % 16;
        if (pressed & MENU_BTN_R1)
            st->emb_color = (st->emb_color + 1) % 16;
        if (pressed & MENU_BTN_SELECT)
            memset(st->emb_pixels, 0, sizeof(st->emb_pixels));
        if (held & MENU_BTN_CROSS)
            menu_emblem_set(st, st->emb_x, st->emb_y, st->emb_color);
        if (held & MENU_BTN_SQUARE)
            menu_emblem_set(st, st->emb_x, st->emb_y, 0);
        if (pressed & MENU_BTN_START) {
            menu_emblem_pack(st, st->save->emblem);
            back(st);
            return MENU_ACTION_SAVE;
        }
        if (cancel) back(st); /* descarta: copia recarrega na entrada */
        break;
    }
    }
    return MENU_ACTION_NONE;
}

MenuAction menu_update(MenuState *st, u16 pressed, float lx, float ly)
{
    return menu_update_ex(st, pressed, pressed, lx, ly);
}

/* ================= desenho (padrao hud.c) ================= */
#define COL(r, g, b, a) GS_SETREG_RGBAQ((r), (g), (b), (a), 0x00)
#define Z_MENU 65200
#define CHAR_W(scale) (26.0f * 0.58f * (scale))

static void rect(GSGLOBAL *gs, float x1, float y1, float x2, float y2,
                 int z, u64 c)
{ gsKit_prim_sprite(gs, x1, y1, x2, y2, z, c); }
static void frame(GSGLOBAL *gs, float x1, float y1, float x2, float y2,
                  int z, u64 c)
{
    rect(gs, x1, y1, x2, y1 + 3, z, c); rect(gs, x1, y2 - 3, x2, y2, z, c);
    rect(gs, x1, y1, x1 + 3, y2, z, c); rect(gs, x2 - 3, y1, x2, y2, z, c);
}
/* Fase 6B: texto dinamico na fonte original NFTR (marioFont) quando
 * font.mk2f existe; FontM e' fallback (assets antigos/host test).
 * Escala: FontM 1.0 ~= 26 px de altura, celula marioFont = 13 px. */
static void text(GSGLOBAL *gs, GSFONTM *font, float x, float y,
                 float scale, u64 color, const char *s)
{
#ifndef MKDS_HOST_TEST
    if (font_available()) {
        float fs = scale * 2.0f;
        font_draw(gs, FONT_MARIO, x + 2, y + 2, fs, Z_MENU + 1,
                  COL(0x00, 0x00, 0x00, 0x80), s);
        if (font_draw(gs, FONT_MARIO, x, y, fs, Z_MENU + 2,
                      color, s) > 0 || !s[0])
            return;
        /* Fonte NFTR nao subiu (VRAM): FontM em vez de nada. */
    }
#endif
    gsKit_fontm_print_scaled(gs, font, x + 2, y + 2, Z_MENU + 1, scale,
                             COL(0x00, 0x00, 0x00, 0x80), s);
    gsKit_fontm_print_scaled(gs, font, x, y, Z_MENU + 2, scale, color, s);
}
static float text_w(float scale, const char *s)
{
#ifndef MKDS_HOST_TEST
    if (font_available())
        return font_text_width(FONT_MARIO, s) * scale * 2.0f;
#endif
    return CHAR_W(scale) * (float)strlen(s);
}
static void text_c(GSGLOBAL *gs, GSFONTM *font, float cx, float y,
                   float scale, u64 color, const char *s)
{
    text(gs, font, cx - text_w(scale, s) / 2.0f, y, scale, color, s);
}
/* Nome original do BMG common (personagem 20+, copa 37+, pista 45+),
 * NULL sem asset: chamador usa o nome embutido. */
static const char *bmg_name(int idx, const char *fallback)
{
#ifndef MKDS_HOST_TEST
    const char *s = font_bmg_string("common", idx);
    if (s && s[0]) return s;
#else
    (void)idx;
#endif
    return fallback;
}
/* Rotulos de stats: BMG kart_select 0..5 via menu_stat_label
 * (fase 14 frente B; antes texto pt-BR proprio nas posicoes
 * BNLL select_kart_s). Valores das barras seguem aproximacao
 * de tabela publica - derivacao original nao esta na decomp. */
/* Texto original do BMG rule.bmg (tela de regras, indices da
 * decompilacao select_race_rule_state.c); fallback pt-BR sem
 * asset ou se o texto tiver escape BMG nao expandido. */
static const char *bmg_rule(int idx, const char *fallback)
{
#ifndef MKDS_HOST_TEST
    const char *s = font_bmg_string("rule", idx);
    if (s && s[0] && !strchr(s, '\x01')) return s;
#else
    (void)idx;
#endif
    return fallback;
}
/* Auditoria BNLL tela a tela (fases 8/9 + reavaliacao fase 11
 * frente C; ROM europeia, font.mk2f com 364 rotulos em 46
 * arquivos; coordenadas DS mapeadas por menu_bnll_map: escala
 * 2,104, origem (50,7; 22); provas em tests/menu_host_test.c).
 * A fase 11 redesenhou as telas em vez de so mover o texto:
 * onde o BNLL cabe literal, os OUTROS elementos sairam do
 * caminho; onde as duas telas DS viram uma, o painel BNLL
 * entra proporcional (menu_bnll_transform), sem inventar
 * posicao relativa nova.
 *  APLICADO literal: select_race_rule_s (VS Rules, fase 7),
 *    Record_T_att_s (Recordes 4/pagina x 8, fase 9),
 *    select_cup_course_ta_m idx 0-5 (pista TT: nome (128,95)
 *    -> (320,222) com a lista comprimida p/ passo 32, total/
 *    volta idx 2-5 como na fase 9; idx 1 e a sombra do idx 0,
 *    text() ja desenha sombra), select_cup_course_vs_m idx
 *    0/1 (nome (128,155) -> (320,348), recorde desce p/ 372;
 *    idx 2-5 em y DS 213..227 estao FORA da tela 192 no
 *    original - posicao escondida, nao aplicar),
 *    select_battle_stage_m idx 0 (arena (28,186) -> (110,413);
 *    idx 1 e a sombra), select_kart_s inteiro (nome idx 7
 *    (124,29) -> (311,83), stats idx 5..0 (7,53..133) ->
 *    (65,133..302) com barras a direita ate x340 < preview
 *    372, OK idx 6 (128,173) -> (320,386); os 3 karts viraram
 *    faixa horizontal y330..370, abaixo dos stats e do
 *    preview 96..312), select_cup_m inteiro (nomes das 4
 *    pistas idx 3..0 (5,91..151) -> (61,213..340), largura de
 *    rotulo 163 px DS = 343 de tela, termina x404 < picture
 *    x429..576/y157..342; as 8 copas viraram grade 4x2
 *    Nitro/Retro y158..212, acima da 1a barra e a esquerda
 *    da picture).
 *  APLICADO proporcional: Mission_run_LVsel_s_7 (notas das 7
 *    fases) + Mission_run_MSsel_s (numeros 1-8 + notas, chefe
 *    no centro) com o fluxo original fase->missao em 2
 *    passos; painel origem (101,90) escala 1,66 (literal
 *    estouraria titulo y35..102 + rodape y398: grade literal
 *    y64..382 com caixas de 80 px passaria de 426). Fase 12:
 *    a nota e' a original - placa RANK + letra C/B/A (NFTR)
 *    ou sprite de 1/2/3 estrelas, do mission_rank (grade-1);
 *    na fase vale o minimo original das 9 missoes.
 *    LVsel_s_6 e a variante de 6 fases (idx 6 em y228, fora
 *    da tela) e MSsel idx 17 (204,221) e o numero do chefe
 *    escondido: nao usados, como no original com 7 fases.
 *  SEM BNLL: single_play_select_mode (prova em mode_desc),
 *    personagem e cilindrada (so BNCL na ROM), HUD de corrida
 *    (nenhum .bnll de corrida no font.mk2f; rotulos do HUD sao
 *    sprites race_m/race_s ja aplicados).
 *  NAO CABE / SEM TELA / SEM DADO (prova com coordenadas ou
 *    ausencia no host test; aplicar exigiria inventar layout,
 *    fluxo ou dado que o save nao tem):
 *    title_s (Records/Options (82,164)/(203,164) -> (223,367)/
 *    (478,367) sobre o sprite press_a x50..590/y359..393; e
 *    no titulo nao ha esses botoes selecionaveis - ficam no
 *    menu principal), select_game_m (descricoes VS/Balloon/
 *    Shine multilinha (8,63/115/171) sobre a grade de arenas
 *    e o rodape; texto inclui soprar no microfone, sem
 *    equivalente no DualShock; sem BMG em ingles p/ elas),
 *    Option_select_menu_s/m (3 rotulos: som, busca de amigos
 *    online e OK, contra as 4 opcoes daqui - musica/efeitos/
 *    minimapa/vibracao; o rotulo do meio (131,98)->(326,228)
 *    e online, fora do offline), Option_embrem_select_s
 *    ("YOUR EMBLEM" (128,101)->(320,235) dentro da grade do
 *    editor x64..352/y88..376; e tela de selecao, nao o
 *    editor), results_gp_s/m + Results_battle_* (4 cursos/
 *    tempos da copa e nomes de vencedores/perdedores, nao a
 *    classificacao de 8: MenuResultEntry so tem total/pontos
 *    por piloto, sem tempo por curso; 8 linhas no passo BNLL
 *    estouram 426), Record_T_att_m (painel de cima do TT
 *    sobre o Record_T_att_s ja aplicado - as duas telas DS
 *    nao cabem literais juntas), Record_Gpx_m/s (copa + 4
 *    tempos/pontos/nota por curso: save nao guarda),
 *    Record_top_menu_m/Record_VS_* (vitorias VS/batalha/Wi-Fi
 *    e lista de amigos: save nao guarda, Wi-Fi e online),
 *    TimeAttack_ghost_get/send_* (troca de ghost, sem tela;
 *    listas com y -13/205 fora da tela), Keyboard_s/10key
 *    (nome do jogador: save nao guarda nome, sem tela),
 *    select_menu_etc_m/download (lista de jogadores do
 *    multiplayer, decompilacao player_entry_list.c),
 *    multi_ e WiFi_ (online/multiplayer, fora do offline),
 *    select_race_rule_multi_s (variante multiplayer da tela
 *    ja aplicada; rotulos em x250..305/y250 fora da tela),
 *    ending_thanks_00/01 (creditos: nao ha tela de creditos
 *    no MenuScreen; fase 17 conferiu o asset -- _01 "Thanks
 *    for playing!" em (128,23) -> (320,70) caberia na tela de
 *    creditos do main, mas o momento/tela original nao esta
 *    na decompilacao disponivel e o roll daqui e' layout
 *    proprio: aplicar inventaria o quando), Mission_run_MSsel_m
 *    (descricao da
 *    missao (23,112)->(98,258) sobre a grade; o BMG mission
 *    0..62 existe mas termina em escape nao expandido
 *    (contagem/objeto da missao), mostrar cortado ou
 *    inventar o resto seria infiel).
 * Posicao BNLL mapeada p/ a tela com a MESMA escala/origem de
 * ui_draw_image_ds (ui_assets.c). Retorna 1 se o rotulo existe
 * e cai dentro da tela DS; 0 = usar layout fixo de fallback
 * (assets antigos/host test). */
int menu_bnll_map(int ds_x, int ds_y, float *sx, float *sy)
{
    if (ds_x < 0 || ds_x > 255 || ds_y < 0 || ds_y > 191) return 0;
    float scx = (MKDS_SAFE_RIGHT - MKDS_SAFE_LEFT) / 256.0f;
    float scy = (MKDS_SAFE_BOT - MKDS_SAFE_TOP) / 192.0f;
    float s = scx < scy ? scx : scy;
    if (sx) *sx = (MKDS_SCREEN_W - 256.0f * s) * 0.5f + ds_x * s;
    if (sy) *sy = (MKDS_SCREEN_H - 192.0f * s) * 0.5f + ds_y * s;
    return 1;
}
int menu_rect_overlap(float ax, float ay, float aw, float ah,
                      float bx, float by, float bw, float bh)
{
    return ax < bx + bw && bx < ax + aw &&
           ay < by + bh && by < ay + ah;
}
int menu_records_pages(void)
{ return MENU_TRACKS / MENU_RECORDS_PER_PAGE; }
int menu_bnll_transform(int ds_x, int ds_y, float origin_x,
                        float origin_y, float scale,
                        float *sx, float *sy)
{
    if (ds_x < 0 || ds_x > 255 || ds_y < 0 || ds_y > 191 ||
        scale <= 0) return 0;
    if (sx) *sx = origin_x + ds_x * scale;
    if (sy) *sy = origin_y + ds_y * scale;
    return 1;
}
/* Geometria dos itens redesenhados na fase 11 (uma fonte so
 * p/ desenho + host test). */
static int set_rect(float *x, float *y, float *w, float *h,
                    float rx, float ry, float rw, float rh)
{
    if (x) *x = rx;
    if (y) *y = ry;
    if (w) *w = rw;
    if (h) *h = rh;
    return 1;
}
int menu_kart_item_rect(int i, float *x, float *y, float *w, float *h)
{   /* faixa horizontal abaixo de stats/preview, acima do OK */
    if (i < 0 || i >= MENU_KARTS_PER_CHAR) return 0;
    return set_rect(x, y, w, h, 40.0f + i * 192.0f, 330, 176, 40);
}
int menu_cup_item_rect(int i, float *x, float *y, float *w, float *h)
{   /* grade 4x2 (Nitro/Retro) acima das barras BNLL e a
     * esquerda da picture (x429..576, y157..342) */
    if (i < 0 || i >= MENU_CUPS) return 0;
    return set_rect(x, y, w, h, 36.0f + (i % 4) * 96.0f,
                    158.0f + (i / 4) * 28.0f, 92, 26);
}
int menu_mission_level_rect(int i, float *x, float *y,
                            float *w, float *h)
{   /* painel LVsel_s_7: origem (101,90), escala 1,66; centro
     * da caixa = nota BNLL menos o deslocamento original
     * nota->centro do botao (13,6) px DS */
    static const int grade_x[7] = {61,145,229,61,145,229,145};
    static const int grade_y[7] = {38,38,38,89,89,89,141};
    float gx = 0, gy = 0;
    if (i < 0 || i >= MENU_MISSION_LEVELS) return 0;
    menu_bnll_transform(grade_x[i], grade_y[i], 101, 90, 1.66f,
                        &gx, &gy);
    return set_rect(x, y, w, h, gx - 13 * 1.66f - 66,
                    gy - 6 * 1.66f - 40, 132, 80);
}
int menu_mission_rect(int mission, float *x, float *y,
                      float *w, float *h)
{   /* painel MSsel_s: mesma origem/escala; centro da celula
     * DS (64+84*col, 48+52*linha), chefe (8) no centro */
    static const int cell_col[9] = {0,1,2,0,2,0,1,2,1};
    static const int cell_row[9] = {0,0,0,1,1,2,2,2,1};
    float cx = 0, cy = 0;
    if (mission < 0 || mission >= MENU_MISSIONS_PER_LEVEL) return 0;
    menu_bnll_transform(64 + 84 * cell_col[mission],
                        48 + 52 * cell_row[mission],
                        101, 90, 1.66f, &cx, &cy);
    /* Caixa deslocada 12 px p/ cima do centro da celula: o
     * numero BNLL fica 28 px DS acima do centro e precisa
     * cair dentro da caixa (a celula original 96x64 se
     * sobrepoe a vizinha, a caixa opaca nao pode). */
    return set_rect(x, y, w, h, cx - 66, cy - 52, 132, 80);
}
static int bnll_pos(const char *file, int idx, float *sx, float *sy)
{
#ifndef MKDS_HOST_TEST
    FontLabelInfo info;
    if (font_label_ex(file, idx, &info) != 0) return 0;
    return menu_bnll_map(info.x, info.y, sx, sy);
#else
    (void)file; (void)idx; (void)sx; (void)sy;
    return 0;
#endif
}
/* BNLL em painel proporcional (missoes, fase 11): le a posicao
 * DS crua do font.mk2f e aplica origem/escala do painel; sem
 * asset, usa a coordenada DS conhecida (fallback_x/y). */
static void bnll_panel_pos(const char *file, int idx,
                           int fallback_x, int fallback_y,
                           float origin_x, float origin_y,
                           float scale, float *sx, float *sy)
{
    int ds_x = fallback_x, ds_y = fallback_y;
#ifndef MKDS_HOST_TEST
    FontLabelInfo info;
    if (font_label_ex(file, idx, &info) == 0) {
        ds_x = info.x;
        ds_y = info.y;
    }
#else
    (void)file; (void)idx;
#endif
    if (!menu_bnll_transform(ds_x, ds_y, origin_x, origin_y,
                             scale, sx, sy))
        menu_bnll_transform(fallback_x, fallback_y, origin_x,
                            origin_y, scale, sx, sy);
}

/* ---- Fase 5: graficos ORIGINAIS da ROM (assets ui mk2u) ----
 * Sem bundle (assets antigos), tudo retorna 0 e o desenho da
 * fase 4 continua como fallback. Host test nao linka ui_assets. */
#ifndef MKDS_HOST_TEST
#include "ui_assets.h"
enum { UI_TITLE, UI_MENU, UI_ENGINE, UI_CHAR, UI_KART, UI_CUP,
       UI_SELECT2, UI_RECORD, UI_OPTION, UI_EMBLEM, UI_RESULT,
       UI_COUNT };
static UiBundle ui_bundles[UI_COUNT];
static int ui_tried[UI_COUNT];
static const char *const ui_files[UI_COUNT] = {
    "ui/title.mk2u", "ui/menu.mk2u", "ui/engine.mk2u", "ui/char.mk2u",
    "ui/kart.mk2u", "ui/cup.mk2u", "ui/select2.mk2u", "ui/record.mk2u",
    "ui/option.mk2u", "ui/emblem.mk2u", "ui/result.mk2u"
};
static UiBundle *ui_get(int idx)
{
    if (!ui_tried[idx]) {
        ui_tried[idx] = 1;
        ui_assets_load_alloc(&ui_bundles[idx], ui_files[idx],
                             1024 * 1024);
    }
    return ui_assets_valid(&ui_bundles[idx]) ? &ui_bundles[idx] : NULL;
}
static int ui_ds(GSGLOBAL *gs, int idx, const char *name,
                 float ds_x, float ds_y, int z)
{
    UiBundle *b = ui_get(idx);
    return b ? ui_draw_image_ds(gs, b, name, ds_x, ds_y, z) : 0;
}
/* Fase 15 frente E: fundo sangrando ate as bordas (sem moldura
 * azul solida da cor de clear, foto fase 14) e arte do titulo
 * na proporcao de exibicao 4:3 (ver ui_assets.h). */
static int ui_full(GSGLOBAL *gs, int idx, const char *name, int z)
{
    UiBundle *b = ui_get(idx);
    return b ? ui_draw_image_full(gs, b, name, z) : 0;
}
static int ui_xy(GSGLOBAL *gs, int idx, const char *name,
                 float x, float y, float sx, float sy, int z)
{
    UiBundle *b = ui_get(idx);
    return b ? ui_draw_image_xy(gs, b, name, x, y, sx, sy, z) : 0;
}
/* Imagem original em pixels de tela com escala propria
 * (icone de kart na faixa redesenhada, fase 11). */
static int ui_img(GSGLOBAL *gs, int idx, const char *name,
                  float x, float y, float scale, int z)
{
    UiBundle *b = ui_get(idx);
    return b ? ui_draw_image(gs, b, name, x, y, scale, z) : 0;
}
void menu_ui_invalidate(void)
{
    for (int i = 0; i < UI_COUNT; i++)
        if (ui_tried[i]) ui_assets_invalidate(&ui_bundles[i]);
}
#else
static int ui_ds(GSGLOBAL *gs, int idx, const char *name,
                 float ds_x, float ds_y, int z)
{ (void)gs; (void)idx; (void)name; (void)ds_x; (void)ds_y; (void)z;
  return 0; }
static int ui_full(GSGLOBAL *gs, int idx, const char *name, int z)
{ (void)gs; (void)idx; (void)name; (void)z; return 0; }
static int ui_xy(GSGLOBAL *gs, int idx, const char *name,
                 float x, float y, float sx, float sy, int z)
{ (void)gs; (void)idx; (void)name; (void)x; (void)y;
  (void)sx; (void)sy; (void)z; return 0; }
static int ui_img(GSGLOBAL *gs, int idx, const char *name,
                  float x, float y, float scale, int z)
{ (void)gs; (void)idx; (void)name; (void)x; (void)y; (void)scale;
  (void)z; return 0; }
void menu_ui_invalidate(void) {}
enum { UI_TITLE, UI_MENU, UI_ENGINE, UI_CHAR, UI_KART, UI_CUP,
       UI_SELECT2, UI_RECORD, UI_OPTION, UI_EMBLEM, UI_RESULT };
#define gsKit_set_scissor(gs, v) ((void)0)
#define GS_SETREG_SCISSOR(a, b, c, d) 0
#define GS_SCISSOR_RESET 0
#endif

/* Fundo de carregamento (fase 14 frente C, foto do Rhuan fase 13):
 * so o xadrez azul original back_s, como na transicao do DS -- sem
 * faixa vermelha, sem titulo inventado, sem texto grande. */
int menu_draw_loading_bg(GSGLOBAL *gs)
{
    /* Fase 15E: sangra ate as bordas (antes so a area DS mapeada,
     * com moldura da cor de clear ao redor). */
    return ui_full(gs, UI_MENU, "back_s", Z_MENU - 10);
}

void menu_title_art_rect(float *x, float *y, float *w, float *h)
{
    /* Faixa inferior de 32 px (diagnostico) + 16 px em cima;
     * largura segue a proporcao do framebuffer p/ exibir 4:3. */
    float hh = (float)MKDS_SCREEN_H - 48.0f;
    float ww = hh * (float)MKDS_SCREEN_W / (float)MKDS_SCREEN_H;
    if (x) *x = ((float)MKDS_SCREEN_W - ww) * 0.5f;
    if (y) *y = 16.0f;
    if (w) *w = ww;
    if (h) *h = hh;
}

/* Nota de missao original (fase 12): placa "RANK" (+ estrelas)
 * do sprite original e, p/ grade <=4, a letra em fonte NFTR
 * (text() usa marioFont do font.mk2f), como o
 * PrintLabelLayoutTextNoFixedAdvance original. (bnll_x,bnll_y)
 * = posicao de tela do rotulo BNLL da letra; scale = px de
 * tela por px DS do painel. Ancora BNCL da placa em relacao ao
 * rotulo: LVsel -10 px DS, MSsel -13; sprite de estrela desloca
 * a ancora (LV +1/-3/-5, MS +2/-4/-5 p/ 1/2/3 estrelas, do
 * BNCL da ROM). Sem sprite (assets antigos/host test), cai p/
 * texto "RANK <letra/estrelas>" na mesma posicao. */
static void draw_mission_grade(GSGLOBAL *gs, GSFONTM *font,
                               int level_screen, int grade,
                               float bnll_x, float bnll_y,
                               float scale, u64 letter_color)
{
    static const int star_off_lv[3] = {1, -3, -5};
    static const int star_off_ms[3] = {2, -4, -5};
    const char *sprite = menu_mission_grade_sprite(level_screen,
                                                   grade);
    const char *label = menu_mission_grade_label(grade);
    float anchor_x;
    if (!sprite || !label) return;
    anchor_x = bnll_x + (level_screen ? -10.0f : -13.0f) * scale;
    if (grade >= 5)
        anchor_x += (level_screen ? star_off_lv[grade - 5]
                                  : star_off_ms[grade - 5]) * scale;
    if (!ui_img(gs, UI_SELECT2, sprite, anchor_x, bnll_y, scale,
                Z_MENU + 1)) {
        char buf[16];
        snprintf(buf, sizeof(buf), "RANK %s", label);
        text_c(gs, font, bnll_x + 7.0f * scale, bnll_y - 5.0f * scale,
               0.42f * scale, letter_color, buf);
        return;
    }
    if (grade <= 4)
        text_c(gs, font, bnll_x + 7.0f * scale, bnll_y - 5.0f * scale,
               0.42f * scale, letter_color, label);
}

/* Fundo estilo MKDS: ceu em faixas + xadrez de bandeira em cima e
 * embaixo. Com preview 3D, deixa o retangulo MENU_PREVIEW_* livre. */
static void draw_bg(GSGLOBAL *gs, int with_preview, MenuScreen screen)
{
    /* Fundo original da ROM por tela; preview 3D fica livre via
     * scissor (o modelo foi desenhado antes, em main.c). Fase
     * 15E: fundo sangra ate as bordas do framebuffer (ui_full) --
     * antes era so a area DS mapeada (539x404) e o resto era a
     * cor de clear chapada: a "moldura azul solida" da foto do
     * titulo fase 14, presente em TODOS os menus. Botoes/texto
     * seguem na area segura (ui_ds). */
    int idx = UI_MENU; const char *bg = "back_s";
    if (screen == MENU_ST_TITLE) { idx = UI_TITLE; bg = "title_sub_bg"; }
    else if (screen == MENU_ST_CC) { idx = UI_MENU; bg = "back_m"; }
    else if (screen == MENU_ST_CUP || screen == MENU_ST_TRACK ||
             screen == MENU_ST_RESULTS) { idx = UI_MENU; bg = "back_m"; }
    else if (screen == MENU_ST_EMBLEM) { idx = UI_EMBLEM; bg = "emblem_m_bg"; }
    if (with_preview) {
        /* Quatro faixas fora do retangulo do preview. */
        int ok = 0;
        gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, MKDS_SCREEN_W, 0,
                                                (int)MENU_PREVIEW_Y));
        ok |= ui_full(gs, idx, bg, Z_MENU - 10);
        gsKit_set_scissor(gs, GS_SETREG_SCISSOR(
            0, MKDS_SCREEN_W, (int)(MENU_PREVIEW_Y + MENU_PREVIEW_H),
            MKDS_SCREEN_H));
        ok |= ui_full(gs, idx, bg, Z_MENU - 10);
        gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, (int)MENU_PREVIEW_X,
            (int)MENU_PREVIEW_Y, (int)(MENU_PREVIEW_Y + MENU_PREVIEW_H)));
        ok |= ui_full(gs, idx, bg, Z_MENU - 10);
        gsKit_set_scissor(gs, GS_SETREG_SCISSOR(
            (int)(MENU_PREVIEW_X + MENU_PREVIEW_W), MKDS_SCREEN_W,
            (int)MENU_PREVIEW_Y, (int)(MENU_PREVIEW_Y + MENU_PREVIEW_H)));
        ok |= ui_full(gs, idx, bg, Z_MENU - 10);
        gsKit_set_scissor(gs, GS_SCISSOR_RESET);
        if (ok) {
            frame(gs, MENU_PREVIEW_X, MENU_PREVIEW_Y,
                  MENU_PREVIEW_X + MENU_PREVIEW_W,
                  MENU_PREVIEW_Y + MENU_PREVIEW_H, Z_MENU,
                  COL(0xFF, 0xFF, 0xFF, 0x80));
            return;
        }
    } else if (ui_full(gs, idx, bg, Z_MENU - 10)) {
        return;
    }
    static const u8 sky[6][3] = {
        {0x18,0x48,0xA8}, {0x20,0x60,0xC0}, {0x30,0x80,0xD8},
        {0x48,0xA0,0xE8}, {0x70,0xC0,0xF0}, {0xA0,0xDC,0xF8}
    };
    for (int i = 0; i < 6; i++) {
        float y1 = i * (MKDS_SCREEN_H / 6.0f);
        float y2 = y1 + MKDS_SCREEN_H / 6.0f + 1;
        u64 c = COL(sky[i][0], sky[i][1], sky[i][2], 0x80);
        if (!with_preview || y2 < MENU_PREVIEW_Y ||
            y1 > MENU_PREVIEW_Y + MENU_PREVIEW_H) {
            rect(gs, 0, y1, MKDS_SCREEN_W, y2, Z_MENU - 10, c);
        } else {
            rect(gs, 0, y1, MENU_PREVIEW_X, y2, Z_MENU - 10, c);
            rect(gs, MENU_PREVIEW_X + MENU_PREVIEW_W, y1,
                 MKDS_SCREEN_W, y2, Z_MENU - 10, c);
            if (y1 < MENU_PREVIEW_Y)
                rect(gs, MENU_PREVIEW_X, y1,
                     MENU_PREVIEW_X + MENU_PREVIEW_W, MENU_PREVIEW_Y,
                     Z_MENU - 10, c);
            if (y2 > MENU_PREVIEW_Y + MENU_PREVIEW_H)
                rect(gs, MENU_PREVIEW_X, MENU_PREVIEW_Y + MENU_PREVIEW_H,
                     MENU_PREVIEW_X + MENU_PREVIEW_W, y2,
                     Z_MENU - 10, c);
        }
    }
    /* Xadrez (bandeira) nas bordas; fora da area segura de proposito,
     * e decoracao - nenhum texto encosta aqui. */
    for (int row = 0; row < 2; row++)
        for (int i = 0; i < 40; i++) {
            u64 c = ((i + row) & 1) ? COL(0x10,0x10,0x10,0x80)
                                    : COL(0xFF,0xFF,0xFF,0x80);
            rect(gs, i * 16.0f, row * 12.0f, i * 16.0f + 16,
                 row * 12.0f + 12, Z_MENU - 9, c);
            rect(gs, i * 16.0f, MKDS_SCREEN_H - 24 + row * 12.0f,
                 i * 16.0f + 16, MKDS_SCREEN_H - 12 + row * 12.0f,
                 Z_MENU - 9, c);
        }
    if (with_preview)
        frame(gs, MENU_PREVIEW_X, MENU_PREVIEW_Y,
              MENU_PREVIEW_X + MENU_PREVIEW_W,
              MENU_PREVIEW_Y + MENU_PREVIEW_H, Z_MENU,
              COL(0xFF, 0xFF, 0xFF, 0x80));
}

static void draw_header(GSGLOBAL *gs, GSFONTM *font, const char *title)
{
    /* painel azul escuro do xadrez original (sem faixa vermelha
     * inventada, feedback do Rhuan na fase 13) */
    rect(gs, MKDS_SAFE_LEFT, 30, MKDS_SAFE_RIGHT, 74, Z_MENU,
         COL(66, 90, 140, 0x80));
    frame(gs, MKDS_SAFE_LEFT, 30, MKDS_SAFE_RIGHT, 74, Z_MENU,
          COL(0xFF, 0xFF, 0xFF, 0x80));
    text_c(gs, font, 320, 38, 1.05f, COL(0xFF, 0xFF, 0xFF, 0x80), title);
}
static void draw_footer(GSGLOBAL *gs, GSFONTM *font, const char *hint,
                        const char *audio_diag)
{
    text_c(gs, font, 320, 398, 0.52f, COL(0xFF, 0xFF, 0xFF, 0x80), hint);
    if (audio_diag && audio_diag[0])
        text_c(gs, font, 320, 416, 0.44f, COL(0xB8, 0xE8, 0xB8, 0x80),
               audio_diag);
}
/* Item de lista com caixa de selecao pulsante. */
static void draw_item(GSGLOBAL *gs, GSFONTM *font, const MenuState *st,
                      float x, float y, float w, const char *label,
                      int selected, int locked)
{
    /* Painel sempre (fase 15E): sem ele, item nao selecionado era
     * texto branco sobre o painel branco do select_game_single
     * (invisivel) e o selecionado virava barra amarela solta.
     * Azul escuro igual aos botoes de modo; selecionado amarelo. */
    if (selected) {
        int pulse = (st->frame / 15) & 1;
        rect(gs, x, y - 4, x + w, y + 30, Z_MENU,
             pulse ? COL(0xFF, 0xC8, 0x20, 0x80)
                   : COL(0xFF, 0xE8, 0x60, 0x80));
    } else {
        rect(gs, x, y - 4, x + w, y + 30, Z_MENU,
             locked ? COL(0x30, 0x38, 0x58, 0x80)
                    : COL(0x18, 0x30, 0xA8, 0x80));
    }
    frame(gs, x, y - 4, x + w, y + 30, Z_MENU,
          COL(0xFF, 0xFF, 0xFF, 0x80));
    u64 c = locked ? COL(0x90, 0x90, 0x98, 0x80)
          : selected ? COL(0x20, 0x20, 0x60, 0x80)
                     : COL(0xFF, 0xFF, 0xFF, 0x80);
    text(gs, font, x + 14, y, 0.78f, c, label);
}
static void draw_stats(GSGLOBAL *gs, GSFONTM *font, float x, float y,
                       const u8 stats[MENU_STAT_COUNT])
{
    for (int i = 0; i < MENU_STAT_COUNT; i++) {
        float yy = y + i * 20.0f;
        text(gs, font, x, yy, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
             menu_stat_label(i));
        float bx = x + 118, bw = 150;
        rect(gs, bx, yy + 2, bx + bw, yy + 13, Z_MENU,
             COL(0x10, 0x18, 0x28, 0x70));
        float fill = bw * stats[i] / 100.0f;
        rect(gs, bx, yy + 2, bx + fill, yy + 13, Z_MENU + 1,
             COL(0x40, 0xE8, 0x60, 0x80));
        frame(gs, bx, yy + 2, bx + bw, yy + 13, Z_MENU + 1,
              COL(0xFF, 0xFF, 0xFF, 0x60));
    }
}
static void fmt_time(char *buf, int cap, u32 ms)
{
    if (!ms) { snprintf(buf, cap, "--:--.---"); return; }
    snprintf(buf, cap, "%u:%02u.%03u", ms / 60000,
             (ms / 1000) % 60, ms % 1000);
}

void menu_draw(GSGLOBAL *gs, GSFONTM *font, const MenuState *st,
               const char *audio_diag)
{
    char buf[96];
    int preview = (st->screen == MENU_ST_CHARACTER ||
                   st->screen == MENU_ST_KART);
    draw_bg(gs, preview, st->screen);

    switch (st->screen) {
    case MENU_ST_TITLE: {
        /* Fase 15E (foto fase 14: arte centralizada com moldura
         * azul solida): o fundo xadrez original (title_sub_bg,
         * draw_bg) agora sangra ate as bordas e a arte+logo
         * entram no retangulo de exibicao 4:3 exata
         * (menu_title_art_rect), sem espremer e sem cortar
         * copyright/logo no overscan. */
        float ax, ay, aw, ah;
        menu_title_art_rect(&ax, &ay, &aw, &ah);
        float asx = aw / 256.0f, asy = ah / 192.0f;
        int orig = ui_xy(gs, UI_TITLE, "title_top", ax, ay,
                         asx, asy, Z_MENU);
        if (!orig) {
            rect(gs, 70, 84, 570, 208, Z_MENU, COL(0xC8, 0x20, 0x20, 0x80));
            frame(gs, 70, 84, 570, 208, Z_MENU, COL(0xFF, 0xFF, 0xFF, 0x80));
            text_c(gs, font, 320, 104, 2.0f, COL(0xFF, 0xFF, 0xFF, 0x80),
                   "MARIO KART DS");
            text_c(gs, font, 320, 164, 0.85f, COL(0xFF, 0xE8, 0x60, 0x80),
                   "para PlayStation 2");
        }
        if ((st->frame / 30) & 1) {
            /* press_a na mesma posicao relativa da arte (ancora
             * DS 128,168 mapeada p/ o retangulo novo). */
            if (!ui_xy(gs, UI_TITLE, "press_a0",
                       ax + 128.0f * asx, ay + 168.0f * asy,
                       asx, asy, Z_MENU + 1))
                text_c(gs, font, 320, 268, 1.0f,
                       COL(0xFF, 0xFF, 0xFF, 0x80), "Pressione START");
            else
                text_c(gs, font, 320, ay + ah - 24.0f, 0.55f,
                       COL(0xFF, 0xFF, 0xFF, 0x80),
                       "START / X confirma   Triangulo volta");
        }
        /* Diagnostico de audio VISIVEL ja no titulo (fase 15E:
         * antes o titulo nao desenhava diag nenhum e o menu
         * escondia o "pronto" -- "musica e' um problema" sem
         * foto provar rota/estado). Faixa inferior sobre o
         * xadrez, abaixo da arte. */
        if (audio_diag && audio_diag[0]) {
            rect(gs, 0, ay + ah, MKDS_SCREEN_W, MKDS_SCREEN_H,
                 Z_MENU + 1, COL(16, 32, 72, 0x68));
            text_c(gs, font, 320, ay + ah + 8.0f, 0.44f,
                   COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        }
        /* Miniatura do emblema salvo, se houver desenho (faixa
         * inferior esquerda, fora da arte). */
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int p = menu_emblem_get(st, x, y);
                if (p)
                    rect(gs, 6 + (float)x, ay + ah + (float)y,
                         7 + (float)x, ay + ah + 1.0f + (float)y,
                         Z_MENU + 1,
                         COL(menu_emblem_palette[p][0],
                             menu_emblem_palette[p][1],
                             menu_emblem_palette[p][2], 0x80));
            }
        break;
    }
    case MENU_ST_MAIN: {
        static const char *items[4] = {
            "Single Player", "Recordes", "Opcoes", "Emblema"
        };
        static const char *desc[4] = {
            "Grand Prix, Time Trials, VS, Battle e Mission",
            "Melhores tempos de Time Trial por pista",
            "Musica, efeitos, minimapa e vibracao",
            "Desenhe seu emblema 32x32"
        };
        if (!ui_ds(gs, UI_MENU, "select_game_single", 0, 0, Z_MENU))
            draw_header(gs, font, "MENU PRINCIPAL");
        /* Botao SINGLE PLAYER original; demais itens sao adaptacao
         * offline (Recordes/Opcoes/Emblema nao tem botao no DS aqui). */
        if (!ui_ds(gs, UI_TITLE,
                   st->cursor == 0 ? "btn_single_on" : "btn_single_off",
                   128, 62, Z_MENU + 1))
            draw_item(gs, font, st, 150, 116, 340, items[0],
                      st->cursor == 0, 0);
        for (int i = 1; i < 4; i++)
            draw_item(gs, font, st, 150, 116 + i * 52.0f, 340,
                      items[i], st->cursor == i, 0);
        /* Descricao dentro do painel branco inferior do
         * select_game_single: texto escuro (amarelo/branco
         * sumia no branco, video fase 15). */
        text_c(gs, font, 320, 340, 0.55f, COL(0x18, 0x28, 0x78, 0x80),
               desc[st->cursor]);
        draw_footer(gs, font, "X: confirmar   Triangulo: titulo",
                    audio_diag);
        break;
    }

    case MENU_ST_MODE: {
        static const char *items[5] = {
            "Grand Prix", "Time Trials", "VS", "Battle", "Mission"
        };
        /* Original: titulo "SELECT MODE" (mode_m00, celula unica
         * da tela de cima) + botoes com sombra (mode_s10 atras,
         * deslocada +2/+2 como no BNCL single_play_select_mode_s:
         * sombra em (58,22+34i), botao em (56,20+34i), offset de
         * layout +72/+2). Espacamento comprimido p/ tela unica.
         * Descricao pt-BR e' ajuda propria (ver prova acima). */
        static const char *btn_on[5] = {"btn_gp_on", "btn_tt_on",
            "btn_vs2_on", "btn_battle_on", "btn_mission_on"};
        static const char *btn_off[5] = {"btn_gp_off", "btn_tt_off",
            "btn_vs2_off", "btn_battle_off", "btn_mission_off"};
        int orig = ui_ds(gs, UI_MENU, "mode_m00", 128, 16, Z_MENU);
        if (!orig) draw_header(gs, font, "MODO DE JOGO");
        for (int i = 0; i < 5; i++) {
            ui_ds(gs, UI_MENU, "mode_s10", 130, 50 + i * 27, Z_MENU);
            if (!ui_ds(gs, UI_MENU,
                       st->cursor == i ? btn_on[i] : btn_off[i],
                       128, 48 + i * 27, Z_MENU + 1))
                draw_item(gs, font, st, 150, 102 + i * 46.0f, 340,
                          items[i], st->cursor == i, 0);
        }
        text_c(gs, font, 320, 348, 0.55f, COL(0xFF, 0xE8, 0x60, 0x80),
               menu_mode_description(st->cursor));
        draw_footer(gs, font, "X: confirmar   Triangulo: voltar",
                    audio_diag);
        break;
    }

    case MENU_ST_VS_RULES: {
        /* Linhas/valores na ordem e com os indices BMG rule.bmg
         * da decompilacao (gSelectRaceRuleRowMessageIndices /
         * RowNValueMessageIndices); posicoes dos rotulos BNLL
         * select_race_rule_s (label idx = linha, valor idx
         * {5,6,7,9,11}, contagem 8, Free 10, equipes 12, OK 13 -
         * gSelectRaceRuleRowEntries). Sem font.mk2f, layout fixo
         * + textos pt-BR de fallback. */
        static const char *row_fb[5] = {
            "Motor", "CPU", "Lista de pistas", "Regra", "Equipes"
        };
        static const char *engine_fb[4] = {"50cc", "100cc", "150cc",
                                           "Mirror"};
        static const char *cpu_fb[4] = {"Sem CPU", "Facil", "Normal",
                                        "Dificil"};
        static const char *list_fb[3] = {"Em ordem", "Embaralhada",
                                         "Unica"};
        static const char *rule_fb[3] = {"Win Count", "Race Count",
                                         "Free"};
        static const char *teams_fb[3] = {"Desligadas", "Ligadas",
                                          "Escolher equipe"};
        static const int value_label[5] = {5, 6, 7, 9, 11};
        const MenuRaceConfig *cfg = &st->config;
        const char *value[5];
        int value_bmg[5];
        value[0] = engine_fb[cfg->cc & 3];
        value_bmg[0] = 5 + (cfg->cc & 3);
        value[1] = cpu_fb[cfg->vs_cpu & 3];
        value_bmg[1] = 10 + (cfg->vs_cpu & 3); /* 10=Off,11..13 */
        value[2] = list_fb[cfg->vs_track_list % 3];
        value_bmg[2] = 14 + cfg->vs_track_list % 3;
        value[3] = rule_fb[cfg->vs_rule % 3];
        value_bmg[3] = 17 + cfg->vs_rule % 3;
        value[4] = teams_fb[cfg->vs_teams % 3];
        /* rule[10]=Off, rule[9]=On; Choose mostra On + equipe,
         * como o original (celulas de troca de equipe). */
        value_bmg[4] = cfg->vs_teams == MENU_VS_TEAMS_OFF ? 10 : 9;
        draw_header(gs, font, "REGRAS DO VS");
        for (int i = 0; i < 5; i++) {
            float lx = 90, ly = 104 + i * 44.0f;
            float vx = 330, vy = ly;
            int bnll = bnll_pos("select_race_rule_s", i, &lx, &ly);
            int vlabel = (i == 3 &&
                          cfg->vs_rule == MENU_VS_RULE_FREE)
                         ? 10 : value_label[i];
            if (!bnll_pos("select_race_rule_s", vlabel, &vx, &vy))
                vy = ly;
            float scale = bnll ? 0.95f : 0.72f;
            if (st->cursor == i) {
                rect(gs, MKDS_SAFE_LEFT + 8, ly - 5,
                     MKDS_SAFE_RIGHT - 8, ly + 31, Z_MENU,
                     ((st->frame / 15) & 1)
                         ? COL(0xFF, 0xC8, 0x20, 0x80)
                         : COL(0xFF, 0xE8, 0x60, 0x80));
                frame(gs, MKDS_SAFE_LEFT + 8, ly - 5,
                      MKDS_SAFE_RIGHT - 8, ly + 31, Z_MENU,
                      COL(0xFF, 0xFF, 0xFF, 0x80));
            }
            u64 lc = st->cursor == i ? COL(0x20, 0x20, 0x60, 0x80)
                                     : COL(0xFF, 0xFF, 0xFF, 0x80);
            text(gs, font, lx, ly, scale, lc,
                 bmg_rule(i, row_fb[i]));
            const char *vtext = bmg_rule(value_bmg[i], value[i]);
            text(gs, font, vx - 30, vy, scale, lc, "<");
            text(gs, font, vx, vy, scale, lc, vtext);
            text(gs, font, vx + text_w(scale, vtext) + 12, vy,
                 scale, lc, ">");
            if (i == 0 && cfg->cc == MKDS_CC_MIRROR &&
                !menu_cc_unlocked(st, cfg->cc))
                text(gs, font, vx + text_w(scale, vtext) + 44, vy,
                     0.5f, lc, "(bloqueado)");
            if (i == 3 && cfg->vs_rule != MENU_VS_RULE_FREE) {
                float cx = vx + 190, cy = vy;
                bnll_pos("select_race_rule_s", 8, &cx, &cy);
                snprintf(buf, sizeof(buf), "x %d",
                         cfg->vs_rule == MENU_VS_RULE_WIN
                             ? st->vs_win_count : st->vs_race_count);
                text(gs, font, cx, cy, scale, lc, buf);
            }
            if (i == 4 &&
                cfg->vs_teams == MENU_VS_TEAMS_CHOOSE) {
                float ex = vx, ey = vy + 28;
                bnll_pos("select_race_rule_s", 12, &ex, &ey);
                text(gs, font, ex, ey, 0.55f, lc,
                     cfg->vs_player_team ? "Equipe Azul (L1/R1)"
                                         : "Equipe Vermelha (L1/R1)");
            }
        }
        {   /* OK (rotulo BNLL 13) */
            float ox = 320, oy = 104 + 5 * 44.0f;
            int bnll = bnll_pos("select_race_rule_s", 13, &ox, &oy);
            if (st->cursor == 5) {
                rect(gs, MKDS_SAFE_LEFT + 8, oy - 5,
                     MKDS_SAFE_RIGHT - 8, oy + 31, Z_MENU,
                     ((st->frame / 15) & 1)
                         ? COL(0xFF, 0xC8, 0x20, 0x80)
                         : COL(0xFF, 0xE8, 0x60, 0x80));
                frame(gs, MKDS_SAFE_LEFT + 8, oy - 5,
                      MKDS_SAFE_RIGHT - 8, oy + 31, Z_MENU,
                      COL(0xFF, 0xFF, 0xFF, 0x80));
            }
            u64 oc = st->cursor == 5 ? COL(0x20, 0x20, 0x60, 0x80)
                                     : COL(0xFF, 0xFF, 0xFF, 0x80);
            if (bnll)
                text(gs, font, ox, oy, 0.95f, oc, "OK");
            else
                text_c(gs, font, ox, oy, 0.72f, oc, "OK");
        }
        text_c(gs, font, 320, 372, 0.5f, COL(0xFF, 0xE8, 0x60, 0x80),
               "A pista inicial e escolhida depois (copa/pista)");
        draw_footer(gs, font,
                    "Esq/Dir valor  L1/R1 contagem/equipe  "
                    "X proxima/OK  START confirma",
                    audio_diag);
        break;
    }

    case MENU_ST_CC: {
        static const char *items[4] = {
            "50cc", "100cc", "150cc", "Mirror"
        };
        static const char *cc_img[4] = {"cc50", "cc100", "cc150",
                                        "cc150_mirror"};
        if (!ui_ds(gs, UI_ENGINE, "engine_title", 128, 26, Z_MENU))
            draw_header(gs, font, "CILINDRADA");
        ui_ds(gs, UI_ENGINE, "engine_m_bg", 0, 0, Z_MENU);
        for (int i = 0; i < 4; i++) {
            int locked = !menu_cc_unlocked(st, i);
            float cx = 150 + (i % 2) * 340.0f;
            float cy = 150 + (i / 2) * 130.0f;
            if (st->cursor == i)
                frame(gs, cx - 120, cy - 48, cx + 120, cy + 48,
                      Z_MENU + 1, COL(0xFF, 0xC8, 0x20, 0x80));
            if (!ui_ds(gs, UI_ENGINE, cc_img[i],
                       64 + (i % 2) * 128, 72 + (i / 2) * 62,
                       Z_MENU + 2)) {
                snprintf(buf, sizeof(buf), "%s%s", items[i],
                         locked ? "  (bloqueado)" : "");
                draw_item(gs, font, st, 180, 116 + i * 52.0f, 280,
                          buf, st->cursor == i, locked);
            } else if (locked) {
                text_c(gs, font, cx, cy + 34, 0.5f,
                       COL(0xFF, 0xFF, 0xFF, 0x80), "(bloqueado)");
            }
        }
        draw_footer(gs, font, "X: confirmar   Triangulo: voltar",
                    audio_diag);
        break;
    }

    case MENU_ST_CHARACTER: {
        if (!ui_ds(gs, UI_CHAR, "char_title", 128, 18, Z_MENU))
            draw_header(gs, font, "PERSONAGEM");
        for (int i = 0; i < MENU_CHARS; i++) {
            float x = 40 + (i % 4) * 82.0f;
            float y = 92 + (i / 4) * 62.0f;
            int locked = !menu_char_unlocked(st, i);
            rect(gs, x, y, x + 76, y + 56, Z_MENU,
                 locked ? COL(0x28, 0x34, 0x58, 0x80)
                        : COL(0xFF, 0xFF, 0xFF, 0x80));
            if (st->cursor == i)
                frame(gs, x - 3, y - 3, x + 79, y + 59, Z_MENU + 1,
                      COL(0xFF, 0xC8, 0x20, 0x80));
            static const char *icon[12] = {
                "icon_mario", "icon_luigi", "icon_peach", "icon_yoshi",
                "icon_toad", "icon_dk", "icon_wario", "icon_bowser",
                "icon_daisy", "icon_drybones", "icon_waluigi", "icon_rob"
            };
            /* Fase 15E: icon_* e' 40x40 DS; via ui_ds (escala
             * 2,104) virava 84x84 numa celula de 82x62: icones
             * sobrepostos invadindo a linha de baixo e o preview
             * (video fase 15). Escala propria 1,05 = 42 px,
             * centrado na celula, nome embaixo. */
            if (locked ||
                !ui_img(gs, UI_CHAR, icon[i], x + 38, y + 21, 1.05f,
                        Z_MENU + 2)) {
                char ini[2] = { locked ? '?' : menu_chars[i].name[0], 0 };
                text_c(gs, font, x + 38, y + 4, 1.1f,
                       locked ? COL(0xB8, 0xC8, 0xE8, 0x80)
                              : COL(0xC8, 0x20, 0x20, 0x80), ini);
            }
            text_c(gs, font, x + 38, y + 42, 0.42f,
                   locked ? COL(0xB8, 0xC8, 0xE8, 0x80)
                          : COL(0x20, 0x20, 0x60, 0x80),
                   locked ? "???" : menu_chars[i].name);
        }
        int c = st->cursor;
        text(gs, font, 40, 284, 0.85f, COL(0xFF, 0xE8, 0x60, 0x80),
             menu_char_unlocked(st, c) ? menu_chars[c].name
                                       : "Bloqueado");
        draw_stats(gs, font, 40, 314, menu_chars[c].stats);
        draw_footer(gs, font, "X: confirmar   Triangulo: voltar",
                    audio_diag);
        break;
    }

    case MENU_ST_KART: {
        /* Fase 11: BNLL select_kart_s literal - nome do kart
         * idx 7 (124,29)->(311,83) centrado, rotulos de stats
         * idx 5..0 (7,53..133)->(65,133..302) com a barra a
         * direita (x190..340, sem encostar no preview x372),
         * OK idx 6 (128,173)->(320,386). Os 3 karts sairam da
         * esquerda p/ a faixa horizontal y330..370 (abaixo dos
         * stats, que terminam ~318, e do preview, que termina
         * y312). idx 8 e a sombra do nome; text() ja sombreia. */
        draw_header(gs, font, "KART");
        int k = st->config.character * 3 + st->cursor;
        text(gs, font, 40, 84, 0.62f, COL(0xFF, 0xE8, 0x60, 0x80),
             menu_chars[st->config.character].name);
        {
            float nx, ny;
            if (!bnll_pos("select_kart_s", 7, &nx, &ny))
                menu_bnll_map(124, 29, &nx, &ny);
            text_c(gs, font, nx, ny, 0.58f,
                   COL(0xFF, 0xFF, 0xFF, 0x80), menu_karts[k].name);
        }
        for (int i = 0; i < MENU_STAT_COUNT; i++) {
            float lx, ly;
            if (!bnll_pos("select_kart_s", 5 - i, &lx, &ly))
                menu_bnll_map(7, 53 + i * 16, &lx, &ly);
            /* Escala 0,5: "ACCELERATION" na NFTR tem 114 px DS;
             * a 0,55 terminaria em x190, encostando na barra;
             * a 0,5 termina em x179 (barra comeca em x190). */
            text(gs, font, lx, ly, 0.5f,
                 COL(0xFF, 0xFF, 0xFF, 0x80), menu_stat_label(i));
            float bx = 190, bw = 150;
            rect(gs, bx, ly + 2, bx + bw, ly + 13, Z_MENU,
                 COL(0x10, 0x18, 0x28, 0x70));
            rect(gs, bx, ly + 2,
                 bx + bw * menu_karts[k].stats[i] / 100.0f,
                 ly + 13, Z_MENU + 1, COL(0x40, 0xE8, 0x60, 0x80));
            frame(gs, bx, ly + 2, bx + bw, ly + 13, Z_MENU + 1,
                  COL(0xFF, 0xFF, 0xFF, 0x60));
        }
        for (int i = 0; i < MENU_KARTS_PER_CHAR; i++) {
            int kk = st->config.character * 3 + i;
            int locked = !menu_kart_unlocked(st, kk);
            float x, y, w, h;
            menu_kart_item_rect(i, &x, &y, &w, &h);
            /* Painel sempre (fase 15E, igual draw_item). */
            rect(gs, x, y, x + w, y + h, Z_MENU,
                 st->cursor == i
                     ? (((st->frame / 15) & 1)
                            ? COL(0xFF, 0xC8, 0x20, 0x80)
                            : COL(0xFF, 0xE8, 0x60, 0x80))
                     : COL(0x18, 0x30, 0xA8, 0x80));
            frame(gs, x, y, x + w, y + h, Z_MENU,
                  COL(0xFF, 0xFF, 0xFF, 0x80));
            snprintf(buf, sizeof(buf), "kart_icon%c%02d",
                     'a' + i, kk);
            ui_img(gs, UI_KART, buf, x + 24, y + 20, 1.0f,
                   Z_MENU + 3);
            u64 c = locked ? COL(0x90, 0x90, 0x98, 0x80)
                  : st->cursor == i ? COL(0x20, 0x20, 0x60, 0x80)
                                    : COL(0xFF, 0xFF, 0xFF, 0x80);
            text(gs, font, x + 48, y + 4, 0.5f, c,
                 menu_karts[kk].name);
            if (locked)
                text(gs, font, x + 48, y + 22, 0.4f, c,
                     "(bloqueado)");
        }
        {
            float ox, oy;
            if (!bnll_pos("select_kart_s", 6, &ox, &oy))
                menu_bnll_map(128, 173, &ox, &oy);
            text_c(gs, font, ox, oy, 0.6f,
                   COL(0xFF, 0xE8, 0x60, 0x80), "OK");
        }
        /* Rodape dividido: o OK BNLL ocupa o centro em y386. */
        text(gs, font, 40, 398, 0.45f, COL(0xFF, 0xFF, 0xFF, 0x80),
             "X: confirmar");
        text(gs, font, 452, 398, 0.45f,
             COL(0xFF, 0xFF, 0xFF, 0x80), "Triangulo: voltar");
        if (audio_diag && audio_diag[0])
            text_c(gs, font, 320, 416, 0.44f,
                   COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        break;
    }

    case MENU_ST_CUP: {
        static const char *trophy_name[4] = {"", "Bronze", "Prata",
                                             "Ouro"};
        ui_ds(gs, UI_CUP, "cup_panel", 0, 0, Z_MENU);
        if (!ui_ds(gs, UI_CUP, "cup_title", 128, 24, Z_MENU + 1))
            draw_header(gs, font, "COPA");
        {   /* nome + marca + picture da copa selecionada (originais) */
            char nm[24];
            snprintf(nm, sizeof(nm), "cup_name%d", st->cursor);
            ui_ds(gs, UI_CUP, nm, 128, 46, Z_MENU + 2);
            snprintf(nm, sizeof(nm), "cup_mark%02d", st->cursor);
            ui_ds(gs, UI_CUP, nm, 24, 46, Z_MENU + 2);
            snprintf(nm, sizeof(nm), "pic_%s%02d",
                     st->cursor < 4 ? "nitro" : "retro",
                     (st->cursor % 4) * 4 + 1);
            ui_ds(gs, UI_CUP, nm, 0, 0, Z_MENU + 1);
        }
        /* Fase 11: as 8 copas em grade 4x2 (linha 0 Nitro,
         * linha 1 Retro) na faixa livre y158..212, a esquerda
         * da picture (x429..576); assim as barras de pista
         * BNLL abaixo ficam livres, como no painel original. */
        for (int i = 0; i < MENU_CUPS; i++) {
            float x, y, w, h;
            int locked = !menu_cup_unlocked(st, i);
            menu_cup_item_rect(i, &x, &y, &w, &h);
            rect(gs, x, y, x + w, y + h, Z_MENU,
                 st->cursor == i
                     ? (((st->frame / 15) & 1)
                            ? COL(0xFF, 0xC8, 0x20, 0x80)
                            : COL(0xFF, 0xE8, 0x60, 0x80))
                     : COL(0x18, 0x30, 0xA8, 0x80));
            frame(gs, x, y, x + w, y + h, Z_MENU,
                  COL(0xFF, 0xFF, 0xFF, 0x80));
            u64 c = locked ? COL(0x90, 0x90, 0x98, 0x80)
                  : st->cursor == i ? COL(0x20, 0x20, 0x60, 0x80)
                                    : COL(0xFF, 0xFF, 0xFF, 0x80);
            text_c(gs, font, x + w / 2, y + 1, 0.42f, c,
                   locked ? "???" : menu_cup_names[i]);
            int sr = st->save->stars[st->config.cc][i];
            if (sr)
                text_c(gs, font, x + w / 2, y + 14, 0.38f,
                       COL(0xFF, 0xE8, 0x60, 0x80),
                       sr == 3 ? "***" : sr == 2 ? "**" : "*");
        }
        /* Pistas da copa selecionada no BNLL select_cup_m
         * literal: idx 3,2,1,0 de cima p/ baixo (ordem da
         * decompilacao gSelectCupMCourseLabels), (5,91..151)
         * -> (61,213..340); nomes do BMG common 45+. A largura
         * do rotulo original e 163 px DS (gSelectCupM
         * LabelWidths) = 343 de tela: termina x404, antes da
         * picture x429. */
        int cup = st->cursor;
        for (int i = 0; i < 4; i++) {
            float lx, ly;
            if (!bnll_pos("select_cup_m", 3 - i, &lx, &ly))
                menu_bnll_map(5, 91 + i * 20, &lx, &ly);
            snprintf(buf, sizeof(buf), "%d. %s", i + 1,
                     bmg_name(45 + cup * 4 + i,
                              menu_track_names[cup * 4 + i]));
            text(gs, font, lx, ly, 0.55f,
                 COL(0xFF, 0xFF, 0xFF, 0x80), buf);
        }
        /* Trofeu/estrelas da copa selecionada abaixo da
         * picture (que termina y342), acima do rodape. */
        {
            int tr = st->save->trophy[st->config.cc][cup];
            int sr = st->save->stars[st->config.cc][cup];
            if (tr || sr) {
                snprintf(buf, sizeof(buf), "%s %s", trophy_name[tr],
                         sr == 3 ? "***" : sr == 2 ? "**" :
                         sr == 1 ? "*" : "");
                text_c(gs, font, 500, 356, 0.55f,
                       COL(0xFF, 0xE8, 0x60, 0x80), buf);
            }
        }
        draw_footer(gs, font, "X: confirmar   Triangulo: voltar",
                    audio_diag);
        break;
    }

    case MENU_ST_TRACK: {
        draw_header(gs, font, menu_cup_names[st->config.cup]);
        /* Lista comprimida (passo 32, y92..188) p/ caber o
         * nome da pista BNLL embaixo no TT (y222) e o bloco de
         * recordes BNLL (y283..395). */
        for (int i = 0; i < 4; i++)
            draw_item(gs, font, st, 110, 92 + i * 32.0f, 420,
                      bmg_name(45 + st->config.cup * 4 + i,
                               menu_track_names[st->config.cup * 4 + i]),
                      st->cursor == i, 0);
        int t = st->config.cup * 4 + st->cursor;
        if (st->config.mode == MENU_MODE_TIME_TRIAL) {
            /* BNLL select_cup_course_ta_m: nome da pista idx 0
             * (128,95)->(320,222) centrado (idx 1 e a sombra) e
             * rotulo/tempo total e melhor volta idx 2-5 nas
             * posicoes originais (common BMG 0x73/0x74 = rotulos;
             * fallback pt-BR). Sem asset, coordenadas mapeadas
             * equivalentes. */
            float lx, ly, tx, ty;
            char tb[16];
            if (!bnll_pos("select_cup_course_ta_m", 0, &lx, &ly))
                menu_bnll_map(128, 95, &lx, &ly);
            text_c(gs, font, lx, ly, 0.62f,
                   COL(0xFF, 0xFF, 0xFF, 0x80),
                   bmg_name(45 + t, menu_track_names[t]));
            if (!bnll_pos("select_cup_course_ta_m", 2, &lx, &ly))
                menu_bnll_map(128, 124, &lx, &ly);
            if (!bnll_pos("select_cup_course_ta_m", 3, &tx, &ty))
                menu_bnll_map(168, 136, &tx, &ty);
            text_c(gs, font, lx, ly, 0.55f,
                   COL(0xFF, 0xE8, 0x60, 0x80),
                   bmg_name(0x73, "Tempo total"));
            fmt_time(tb, sizeof(tb), st->save->best_total_ms[t]);
            text(gs, font, tx, ty, 0.62f,
                 COL(0xFF, 0xFF, 0xFF, 0x80), tb);
            if (!bnll_pos("select_cup_course_ta_m", 4, &lx, &ly))
                menu_bnll_map(128, 165, &lx, &ly);
            if (!bnll_pos("select_cup_course_ta_m", 5, &tx, &ty))
                menu_bnll_map(168, 177, &tx, &ty);
            text_c(gs, font, lx, ly, 0.55f,
                   COL(0xFF, 0xE8, 0x60, 0x80),
                   bmg_name(0x74, "Melhor volta"));
            fmt_time(tb, sizeof(tb), st->save->best_lap_ms[t]);
            text(gs, font, tx, ty, 0.62f,
                 COL(0xFF, 0xFF, 0xFF, 0x80), tb);
            /* Rodape deslocado p/ esquerda: o tempo da volta
             * BNLL fica em (404,395) e colidiria com o hint
             * centralizado em y=398. */
            text_c(gs, font, 180, 398, 0.52f,
                   COL(0xFF, 0xFF, 0xFF, 0x80),
                   "X: largar   Triangulo: voltar");
            if (audio_diag && audio_diag[0])
                text_c(gs, font, 180, 416, 0.44f,
                       COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        } else {
            /* VS: nome da pista no BNLL select_cup_course_vs_m
             * idx 0 (128,155)->(320,348) centrado (idx 1 e a
             * sombra); idx 2-5 (tempos) estao em y DS 213..227,
             * fora da tela no original - nao aplicar. O recorde
             * desce p/ y372, entre o nome e o rodape y398. */
            float lx, ly;
            char tb[16];
            if (!bnll_pos("select_cup_course_vs_m", 0, &lx, &ly))
                menu_bnll_map(128, 155, &lx, &ly);
            text_c(gs, font, lx, ly, 0.62f,
                   COL(0xFF, 0xFF, 0xFF, 0x80),
                   bmg_name(45 + t, menu_track_names[t]));
            fmt_time(tb, sizeof(tb), st->save->best_total_ms[t]);
            snprintf(buf, sizeof(buf), "Recorde: %s", tb);
            text_c(gs, font, 320, 372, 0.55f,
                   COL(0xFF, 0xE8, 0x60, 0x80), buf);
            draw_footer(gs, font, "X: largar   Triangulo: voltar",
                        audio_diag);
        }
        break;
    }

    case MENU_ST_BATTLE:
        ui_ds(gs, UI_SELECT2, "battle_stage_bg0", 0, 0, Z_MENU);
        if (!ui_ds(gs, UI_MENU, "btn_battle_on", 128, 24, Z_MENU + 1))
            draw_header(gs, font, "ARENA DE BATALHA");
        ui_ds(gs, UI_MENU,
              st->config.battle_kind ? "btn_balloon_off" : "btn_balloon_on",
              64, 170, Z_MENU + 1);
        ui_ds(gs, UI_MENU,
              st->config.battle_kind ? "btn_shine_on" : "btn_shine_off",
              192, 170, Z_MENU + 1);
        text_c(gs, font, 320, 372, 0.55f, COL(0xFF, 0xE8, 0x60, 0x80),
               st->config.battle_kind
                   ? "SHINE RUNNERS (L1/R1 troca)"
                   : "BALLOON BATTLE (L1/R1 troca)");
        for (int i = 0; i < MENU_BATTLE_ARENAS; i++)
            draw_item(gs, font, st, 60 + (i % 2) * 280.0f,
                      116 + (i / 2) * 62.0f, 260,
                      menu_battle_names[i], st->cursor == i, 0);
        /* BNLL select_battle_stage_m idx 0 (fase 9): nome da
         * arena selecionada no canto inferior esquerdo, posicao
         * original (28,186) -> (110,413); o par idx 0/1 e
         * sombra+texto. Rodape deslocado p/ direita. */
        {
            float ax, ay;
            if (!bnll_pos("select_battle_stage_m", 0, &ax, &ay))
                menu_bnll_map(28, 186, &ax, &ay);
            text(gs, font, ax, ay, 0.55f,
                 COL(0xFF, 0xFF, 0xFF, 0x80),
                 menu_battle_names[st->cursor]);
        }
        text_c(gs, font, 470, 398, 0.52f,
               COL(0xFF, 0xFF, 0xFF, 0x80),
               "X: largar   Triangulo: voltar");
        if (audio_diag && audio_diag[0])
            text_c(gs, font, 470, 416, 0.44f,
                   COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        break;

    case MENU_ST_MISSION: {
        /* Fase 11: fluxo original em 2 passos com BNLL
         * proporcional (painel origem (101,90), escala 1,66 -
         * literal estouraria titulo/rodape da tela unica).
         * Passo 0 = Mission_run_LVsel_s_7: 7 fases em grade
         * 3x3 com a 7a centrada; a nota BNLL de cada fase
         * (61/145/229, 38/89/141) e' a nota original da fase
         * (minimo das 9 missoes, menu_mission_level_grade).
         * Passo 1 = Mission_run_MSsel_s: missoes 1-8 ao redor
         * e chefe no centro; numero BNLL idx 9..16 e nota idx
         * 0..8 (chefe idx 8, sem numero - o idx 17 esta fora
         * da tela). Fase 12: nota original nas duas telas -
         * placa RANK + letra C/B/A (NFTR) ou sprite de 1/2/3
         * estrelas, do mission_rank (grade-1). A contagem
         * n/9 fica pequena sob "Fase N" (ajuda, fora da
         * posicao da nota). */
        static const int grade_x[7] = {61,145,229,61,145,229,145};
        static const int grade_y[7] = {38,38,38,89,89,89,141};
        static const int num_x[8] = {44,128,212,44,212,44,128,212};
        static const int num_y[8] = {20,20,20,72,72,124,124,124};
        static const int rank_x[9] = {64,148,230,64,230,64,148,230,148};
        static const int rank_y[9] = {39,39,39,91,91,143,143,143,91};
        if (st->mission_step == 0) {
            if (!ui_ds(gs, UI_SELECT2, "mission_lv_m", 0, 0, Z_MENU))
                draw_header(gs, font, "MISSOES");
            for (int lvl = 0; lvl < MENU_MISSION_LEVELS; lvl++) {
                float x, y, w, h, gx, gy;
                menu_mission_level_rect(lvl, &x, &y, &w, &h);
                rect(gs, x, y, x + w, y + h, Z_MENU,
                     COL(0xFF, 0xFF, 0xFF, 0x80));
                if (st->cursor == lvl)
                    frame(gs, x - 3, y - 3, x + w + 3, y + h + 3,
                          Z_MENU + 1, COL(0xFF, 0xC8, 0x20, 0x80));
                snprintf(buf, sizeof(buf), "Fase %d", lvl + 1);
                text_c(gs, font, x + w / 2, y + 12, 0.62f,
                       COL(0x20, 0x20, 0x60, 0x80), buf);
                int done = 0;
                for (int m = 0; m < MENU_MISSIONS_PER_LEVEL; m++)
                    if (st->save->mission_rank[lvl * 9 + m]) done++;
                snprintf(buf, sizeof(buf), "%d/9", done);
                text_c(gs, font, x + w / 2, y + 32, 0.42f,
                       COL(0xC8, 0x90, 0x00, 0x80), buf);
                bnll_panel_pos("Mission_run_LVsel_s_7", lvl,
                               grade_x[lvl], grade_y[lvl],
                               101, 90, 1.66f, &gx, &gy);
                draw_mission_grade(gs, font, 1,
                                   menu_mission_level_grade(
                                       st->save, lvl),
                                   gx, gy, 1.66f,
                                   COL(0x20, 0x20, 0x60, 0x80));
            }
            draw_footer(gs, font,
                        "X: escolher fase   Triangulo: voltar",
                        audio_diag);
        } else {
            if (!ui_ds(gs, UI_SELECT2, "mission_ms_m", 0, 0, Z_MENU))
                draw_header(gs, font, "MISSOES");
            snprintf(buf, sizeof(buf), "Fase %d",
                     st->mission_level + 1);
            text_c(gs, font, 320, 104, 0.55f,
                   COL(0xFF, 0xE8, 0x60, 0x80), buf);
            for (int m = 0; m < MENU_MISSIONS_PER_LEVEL; m++) {
                float x, y, w, h, nx, ny;
                menu_mission_rect(m, &x, &y, &w, &h);
                rect(gs, x, y, x + w, y + h, Z_MENU,
                     m == 8 ? COL(0xC8, 0x20, 0x20, 0x80)
                            : COL(0xFF, 0xFF, 0xFF, 0x80));
                if (st->cursor == m)
                    frame(gs, x - 3, y - 3, x + w + 3, y + h + 3,
                          Z_MENU + 1, COL(0xFF, 0xC8, 0x20, 0x80));
                if (m == 8) {
                    text_c(gs, font, x + w / 2, y + 12, 0.55f,
                           COL(0xFF, 0xFF, 0xFF, 0x80), "CHEFE");
                } else {
                    bnll_panel_pos("Mission_run_MSsel_s", 9 + m,
                                   num_x[m], num_y[m],
                                   101, 90, 1.66f, &nx, &ny);
                    snprintf(buf, sizeof(buf), "%d-%d",
                             st->mission_level + 1, m + 1);
                    text_c(gs, font, nx, ny, 0.55f,
                           COL(0x20, 0x20, 0x60, 0x80), buf);
                }
                int grade = menu_mission_grade_from_save(
                    st->save->mission_rank[st->mission_level * 9 + m]);
                if (grade) {
                    bnll_panel_pos("Mission_run_MSsel_s", m,
                                   rank_x[m], rank_y[m],
                                   101, 90, 1.66f, &nx, &ny);
                    draw_mission_grade(gs, font, 0, grade, nx, ny,
                                       1.66f,
                                       m == 8
                                           ? COL(0xFF, 0xFF, 0xFF, 0x80)
                                           : COL(0x20, 0x20, 0x60, 0x80));
                }
            }
            draw_footer(gs, font,
                        "X: largar   Triangulo: fases", audio_diag);
        }
        break;
    }

    case MENU_ST_RESULTS: {
        static const char *pos_name[8] = {"1st","2nd","3rd","4th",
                                          "5th","6th","7th","8th"};
        static const char *trophy_name[4] = {"", "Trofeu de Bronze",
                                             "Trofeu de Prata",
                                             "Trofeu de Ouro"};
        int age = st->frame - st->result_start_frame;
        int tt_new = st->result_tt &&
                     (st->result_tt_new_total ||
                      st->result_tt_new_lap);
        if (age < 0) age = 0;
        ui_ds(gs, UI_RESULT, "result_m1", 0, 0, Z_MENU);
        if (tt_new) {
            /* Fase 13: cabecalho NEW RECORD original
             * (race_new_record_ta_s celula 0, ancora DS
             * (128,12) na tela de baixo; aqui (128,30) p/ nao
             * colidir com a lista). Ele nao pisca no original:
             * quem pisca/cicla sao os tempos (abaixo). */
            if (!ui_ds(gs, UI_RESULT, "new_record00",
                       128, 30, Z_MENU + 1))
                text_c(gs, font, 320, 64, 0.8f,
                       COL(0xFF, 0xE8, 0x00, 0x80), "NEW RECORD");
        } else if (st->result_tt) {
            draw_header(gs, font, "RESULTADOS");
        } else if (!ui_ds(gs, UI_RESULT,
                   st->result_trophy || st->result_mission_grade
                       ? "congrats" : "try_trophy",
                   128, 24, Z_MENU + 1))
            draw_header(gs, font, "RESULTADOS");
        if (st->result_mission_grade) {
            /* Fase 13: sprite original race_goal_mr_m (celula
             * 7-grade, bundle result) na posicao original:
             * ancora DS (128+slide,96), slide cosseno de -128
             * em 20 frames, repouso com canto em DS (8,152).
             * Novo recorde (melhorou a nota salva) pisca como
             * DrawRaceGoalMMissionRun. Asset antigo sem
             * goal_mrNN: placa RANK das selecoes (fase 12),
             * com o mesmo piscar. Score ao lado, sem trofeu. */
            if (menu_mission_grade_blink_visible(
                    age, st->result_mission_prev_grade,
                    st->result_mission_grade) &&
                !ui_ds(gs, UI_RESULT,
                       menu_mission_result_sprite(
                           st->result_mission_grade),
                       128.0f +
                           menu_mission_grade_slide_offset_ds(age),
                       96, Z_MENU + 1))
                draw_mission_grade(gs, font, 0,
                                   st->result_mission_grade,
                                   320.0f + 6.0f * 2.2f, 92.0f,
                                   2.2f,
                                   COL(0xFF, 0xFF, 0xFF, 0x80));
            if (st->result_mission_has_score) {
                snprintf(buf, sizeof(buf), "Score %d",
                         st->result_mission_score);
                text_c(gs, font, 470, 84, 0.55f,
                       COL(0xFF, 0xE8, 0x60, 0x80), buf);
            }
        } else if (st->result_trophy)
            text_c(gs, font, 320, 80, 0.8f, COL(0xFF, 0xE8, 0x60, 0x80),
                   trophy_name[st->result_trophy]);
        for (int i = 0; i < st->result_count; i++) {
            float y = 112 + i * 30.0f;
            /* Fase 13: tempo total novo recorde cicla a cor
             * como os digitos originais (sem o destaque
             * amarelo, p/ a cor do ciclo ser a do original). */
            int tt_cycle = st->result_tt &&
                           st->result_tt_new_total &&
                           i == st->result_player;
            if (i == st->result_player && !tt_cycle)
                rect(gs, 110, y - 3, 530, y + 24, Z_MENU,
                     COL(0xFF, 0xC8, 0x20, 0x80));
            char tb[16];
            fmt_time(tb, sizeof(tb), st->results[i].total_ms);
            if (st->result_mission_grade &&
                i == st->result_player)
                /* A nota vai no sprite goal_mr (ou placa
                 * fallback); a linha fica pos/nome/tempo. */
                snprintf(buf, sizeof(buf), "%s  %-14s %s",
                         pos_name[i],
                         menu_chars[st->results[i].character].name,
                         tb);
            else
                snprintf(buf, sizeof(buf), "%s  %-14s %3d pts  %s",
                         pos_name[i],
                         menu_chars[st->results[i].character].name,
                         st->results[i].points, tb);
            if (tt_cycle) {
                int r, g, b;
                menu_tt_record_cycle_rgb(age, &r, &g, &b);
                text(gs, font, 130, y, 0.62f, COL(r, g, b, 0x80),
                     buf);
            } else
                text(gs, font, 130, y, 0.62f,
                     i == st->result_player
                         ? COL(0x20, 0x20, 0x60, 0x80)
                         : COL(0xFF, 0xFF, 0xFF, 0x80),
                     buf);
        }
        if (st->result_tt && st->result_tt_best_lap_ms) {
            /* Melhor volta: no original ela cicla a cor na
             * tela de cima e pisca (24f, 16 visivel/8 some)
             * na tabela da tela de baixo; tela unica junta os
             * dois quando e' novo recorde. */
            if (!st->result_tt_new_lap ||
                menu_tt_new_record_visible(age)) {
                char lb[16];
                fmt_time(lb, sizeof(lb),
                         st->result_tt_best_lap_ms);
                snprintf(buf, sizeof(buf), "Best Lap  %s", lb);
                if (st->result_tt_new_lap) {
                    int r, g, b;
                    menu_tt_record_cycle_rgb(age, &r, &g, &b);
                    text(gs, font, 130,
                         112 + st->result_count * 30.0f, 0.62f,
                         COL(r, g, b, 0x80), buf);
                } else
                    text(gs, font, 130,
                         112 + st->result_count * 30.0f, 0.62f,
                         COL(0xFF, 0xFF, 0xFF, 0x80), buf);
            }
        }
        /* Podio 2-1-3 embaixo. */
        static const int podium_order[3] = {1, 0, 2};
        static const float podium_h[3] = {44, 66, 30};
        for (int i = 0; i < 3 && podium_order[i] < st->result_count;
             i++) {
            float x = 220 + i * 76.0f;
            float h = podium_h[i];
            rect(gs, x, 392 - h, x + 68, 392, Z_MENU,
                 COL(0xE8, 0xE8, 0xF0, 0x80));
            frame(gs, x, 392 - h, x + 68, 392, Z_MENU,
                  COL(0x20, 0x20, 0x60, 0x80));
            text_c(gs, font, x + 34, 392 - h + 4, 0.8f,
                   COL(0xC8, 0x20, 0x20, 0x80),
                   pos_name[podium_order[i]]);
            text_c(gs, font, x + 34, 392 - h - 20, 0.45f,
                   COL(0xFF, 0xFF, 0xFF, 0x80),
                   menu_chars[st->results[podium_order[i]].character]
                       .name);
        }
        if (st->result_mission_grade) {
            /* Nota original repousa no canto inferior esquerdo
             * (DS (8,152), ~200x67 na tela): rodape a direita,
             * como na selecao de arena. */
            text_c(gs, font, 470, 398, 0.52f,
                   COL(0xFF, 0xFF, 0xFF, 0x80), "X: continuar");
            if (audio_diag && audio_diag[0])
                text_c(gs, font, 470, 416, 0.44f,
                       COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        } else
            draw_footer(gs, font, "X: continuar", audio_diag);
        break;
    }

    case MENU_ST_RECORDS: {
        if (!ui_ds(gs, UI_RECORD, "record_top_m", 0, 0, Z_MENU))
            draw_header(gs, font, "RECORDES - TIME TRIALS");
        /* BNLL Record_T_att_s (fase 9): 4 pistas/pagina como o
         * original - tempo idx 0-3 em (132,12+40i), nome idx
         * 4-7 em (95,30+40i), rodape idx 8 em (177,173). O nome
         * original e do jogador; aqui vai o nome da pista +
         * personagem (adaptacao). Sem asset, coordenadas
         * mapeadas equivalentes. */
        for (int i = 0; i < MENU_RECORDS_PER_PAGE; i++) {
            int t = st->records_page * MENU_RECORDS_PER_PAGE + i;
            float tx, ty, nx, ny;
            if (!bnll_pos("Record_T_att_s", i, &tx, &ty))
                menu_bnll_map(132, 12 + i * 40, &tx, &ty);
            if (!bnll_pos("Record_T_att_s", 4 + i, &nx, &ny))
                menu_bnll_map(95, 30 + i * 40, &nx, &ny);
            char tot[16], lap[16];
            fmt_time(tot, sizeof(tot), st->save->best_total_ms[t]);
            fmt_time(lap, sizeof(lap), st->save->best_lap_ms[t]);
            snprintf(buf, sizeof(buf), "%s  volta %s", tot, lap);
            text(gs, font, tx, ty, 0.58f,
                 COL(0xB8, 0xE8, 0xFF, 0x80), buf);
            text_c(gs, font, nx, ny, 0.58f,
                   COL(0xFF, 0xFF, 0xFF, 0x80),
                   menu_track_names[t]);
            if (st->save->tt_char[t] < MENU_CHARS)
                text(gs, font, nx + 150, ny, 0.45f,
                     COL(0xFF, 0xE8, 0x60, 0x80),
                     menu_chars[st->save->tt_char[t]].name);
        }
        {
            float px, py;
            if (!bnll_pos("Record_T_att_s", 8, &px, &py))
                menu_bnll_map(177, 173, &px, &py);
            snprintf(buf, sizeof(buf), "Pagina %d/%d (L1/R1)",
                     st->records_page + 1, menu_records_pages());
            text_c(gs, font, px, py, 0.52f,
                   COL(0xFF, 0xE8, 0x60, 0x80), buf);
        }
        /* Rodape a esquerda: a pagina BNLL fica em (423,386). */
        text_c(gs, font, 150, 398, 0.52f,
               COL(0xFF, 0xFF, 0xFF, 0x80), "Triangulo: voltar");
        if (audio_diag && audio_diag[0])
            text_c(gs, font, 150, 416, 0.44f,
                   COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        break;
    }

    case MENU_ST_OPTIONS: {
        static const char *items[4] = {
            "Musica", "Efeitos sonoros", "Minimapa", "Vibracao"
        };
        static const char *map_name[3] = {"Normal", "Zoom", "Oculto"};
        if (!ui_ds(gs, UI_OPTION, "option_top_m", 0, 0, Z_MENU))
            draw_header(gs, font, "OPCOES");
        for (int i = 0; i < 4; i++) {
            draw_item(gs, font, st, 120, 116 + i * 52.0f, 400,
                      items[i], st->cursor == i, 0);
            if (i <= 1)
                snprintf(buf, sizeof(buf), "< %d >", st->save->options[i]);
            else if (i == 2)
                snprintf(buf, sizeof(buf), "< %s >",
                         map_name[st->save->options[2] % 3]);
            else
                snprintf(buf, sizeof(buf), "< %s >",
                         st->save->options[3] ? "Ligada" : "Desligada");
            text(gs, font, 400, 116 + i * 52.0f, 0.62f,
                 COL(0xFF, 0xE8, 0x60, 0x80), buf);
        }
        draw_footer(gs, font,
                    "Esquerda/Direita: ajustar   Triangulo: salvar e voltar",
                    audio_diag);
        break;
    }

    case MENU_ST_EMBLEM: {
        if (!ui_ds(gs, UI_EMBLEM, "emblem_tool", 128, 18, Z_MENU))
            draw_header(gs, font, "EDITOR DE EMBLEMA");
        float gx = 64, gy = 88, cell = 9.0f; /* 32x9 = 288 px */
        rect(gs, gx - 4, gy - 4, gx + 32 * cell + 4, gy + 32 * cell + 4,
             Z_MENU, COL(0xFF, 0xFF, 0xFF, 0x80));
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int p = menu_emblem_get(st, x, y);
                if (p)
                    rect(gs, gx + x * cell, gy + y * cell,
                         gx + (x + 1) * cell, gy + (y + 1) * cell,
                         Z_MENU + 1,
                         COL(menu_emblem_palette[p][0],
                             menu_emblem_palette[p][1],
                             menu_emblem_palette[p][2], 0x80));
            }
        if ((st->frame / 12) & 1)
            frame(gs, gx + st->emb_x * cell - 2, gy + st->emb_y * cell - 2,
                  gx + (st->emb_x + 1) * cell + 2,
                  gy + (st->emb_y + 1) * cell + 2, Z_MENU + 2,
                  COL(0xFF, 0x00, 0x00, 0x80));
        /* Paleta 16 cores (2 colunas) + cor atual. */
        text(gs, font, 392, 88, 0.55f, COL(0xFF, 0xFF, 0xFF, 0x80),
             "Cor (L1/R1)");
        for (int i = 0; i < 16; i++) {
            float x = 392 + (i % 2) * 44.0f, y = 116 + (i / 2) * 30.0f;
            rect(gs, x, y, x + 38, y + 24, Z_MENU,
                 COL(menu_emblem_palette[i][0],
                     menu_emblem_palette[i][1],
                     menu_emblem_palette[i][2], 0x80));
            frame(gs, x, y, x + 38, y + 24, Z_MENU,
                  i == st->emb_color ? COL(0xFF, 0xC8, 0x20, 0x80)
                                     : COL(0xFF, 0xFF, 0xFF, 0x60));
            if (i == 0)
                text(gs, font, x + 4, y + 3, 0.42f,
                     COL(0xFF, 0xFF, 0xFF, 0x80), "transp.");
        }
        /* Previa 1:1 ampliada 2x. */
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int p = menu_emblem_get(st, x, y);
                if (p)
                    rect(gs, 508 + x * 2.0f, 116 + y * 2.0f,
                         510 + x * 2.0f, 118 + y * 2.0f, Z_MENU,
                         COL(menu_emblem_palette[p][0],
                             menu_emblem_palette[p][1],
                             menu_emblem_palette[p][2], 0x80));
            }
        frame(gs, 506, 114, 574, 182, Z_MENU, COL(0xFF, 0xFF, 0xFF, 0x80));
        draw_footer(gs, font,
                    "X pinta  Quadrado apaga  SELECT limpa  START salva",
                    audio_diag);
        break;
    }
    }
}
