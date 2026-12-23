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
#include "asset_stream.h"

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
/* stats: speed, aceleracao, weight, manuseio, drift, items */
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
/* Ordem por personagem: Standard, tematico, desbloqueavel (unlock
 * inicial = 2 primeiros, save_mc.c). Nomes conferidos no
 * kart_select.bmg da ROM via gKartMessageIndexTable: o tematico
 * nem sempre e' a variante b do modelo (Mario/Peach/DK/Bowser/
 * Daisy/Dry Bones: tematico=c, desbloqueavel=b). Quem traduz
 * slot->arquivo kNN e' kart_map.h; NAO reordenar esta tabela sem
 * mexer la' (e no unlock). */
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
/* Paleta estilo editor do MKDS (0 = transparent). */
const u8 menu_emblem_palette[16][3] = {
    {0,0,0},       {255,255,255}, {0,0,0},       {128,128,128},
    {255,0,0},     {255,128,0},   {255,220,0},   {0,200,0},
    {0,160,255},   {0,0,220},     {160,0,255},   {255,0,160},
    {255,180,200}, {160,100,40},  {255,220,180}, {0,220,200}
};

/* ================= helpers of desbloqueio ================= */
int menu_char_unlocked(const MenuState *st, int c)
{ return c >= 0 && c < MENU_CHARS && (st->save->chars_unlocked >> c & 1); }
static int cup_mask_for_cc(const MenuState *st, int cc)
{
    int mask;
    if (cc < 0 || cc >= MKDS_CC_COUNT) return 0x33;
    mask = st->save->cups_unlocked_by_cc[cc];
    /* Struct montada a mao sem passar por defaults/deserialize
     * (by_cc zerado): cai na mascara legada em vez de trancar
     * tudo. Save de verdade sempre tem by_cc preenchido. */
    if (!mask) mask = st->save->cups_unlocked;
    return mask | 0x33; /* Mushroom/Flower/Shell/Banana always */
}
int menu_cup_unlocked(const MenuState *st, int cup)
{
    if (cup < 0 || cup >= MENU_CUPS) return 0;
    if (st->config.mode == MENU_MODE_TIME_TRIAL) {
        /* Original TT (SELECT_CUP_GRID_MODE_NO_RECORDS): copa
         * vale se aberta em qualquer cilindrada. */
        for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
            if (cup_mask_for_cc(st, cc) >> cup & 1) return 1;
        return 0;
    }
    return (cup_mask_for_cc(st, st->config.cc) >> cup) & 1;
}
int menu_mission_level_unlocked(const MkdsSave *save, int level)
{
    int reached = 0;
    if (!save || level < 0 || level >= MENU_MISSION_LEVELS)
        return 0;
    /* Replica RefreshMissionRunLVselReachedLevel da decompilacao,
     * inclusive o salto se uma fase posterior ja estiver completa
     * (save feito quando o menu nao conferia cadeado). */
    for (int lvl = 0; lvl < MENU_MISSION_LEVELS; lvl++) {
        int filled = 1, all_star = 1;
        for (int l = 0; l <= lvl && l < 6; l++)
            for (int m = 0; m < MENU_MISSIONS_PER_LEVEL; m++)
                if (save->mission_rank[l * 9 + m] < 4)
                    all_star = 0; /* slot 4 = 1 star */
        for (int m = 0; m < MENU_MISSIONS_PER_LEVEL; m++)
            if (!save->mission_rank[lvl * 9 + m]) filled = 0;
        if (!filled) continue;
        if (lvl == 5) {
            if (all_star) reached = 6; /* phase 7 */
        } else if (lvl < 6) {
            reached = lvl + 1;
        }
    }
    return level <= reached;
}
int menu_mission_unlocked(const MkdsSave *save, int level,
                          int mission)
{
    if (!menu_mission_level_unlocked(save, level) ||
        mission < 0 || mission >= MENU_MISSIONS_PER_LEVEL)
        return 0;
    if (mission < 8) return 1; /* 8 missions livres, qualquer order */
    if (save->mission_rank[level * 9 + 8]) return 1; /* boss done */
    for (int m = 0; m < 8; m++)
        if (!save->mission_rank[level * 9 + m]) return 0;
    return 1;
}
int menu_cc_unlocked(const MenuState *st, int cc)
{ return cc >= 0 && cc < MKDS_CC_COUNT && (st->save->cc_unlocked >> cc & 1); }
int menu_kart_unlocked(const MenuState *st, int k)
{ return k >= 0 && k < MENU_KARTS && (st->save->karts_unlocked >> k & 1ull); }

/* ================= emblem (copy of work) ================= */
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
    "4 tracks per cup, points and trophy",
    "Race the clock and beat records",
    "Race series: rules, CPU and teams",
    "Balloon Battle and Shine Runners",
    "7 mission levels and bosses"
};
const char *menu_mode_description(int mode)
{
    return (mode >= 0 && mode < 5) ? mode_desc[mode] : NULL;
}

/* Mesmas ranges of f6_vs_rules_valid() (fase6.c). */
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

/* ================= initialization ================= */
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
    /* Frente 25: ultima selecao pode apontar p/ item hoje
     * bloqueado (save editado/migrado): nao comeca a navegacao
     * num personagem/kart/cilindrada trancado. */
    if (!menu_cc_unlocked(st, st->config.cc))
        st->config.cc = MKDS_CC_50;
    if (!menu_char_unlocked(st, st->config.character))
        st->config.character = 0;
    if (st->config.kart / 3 != st->config.character ||
        !menu_kart_unlocked(st, st->config.kart))
        st->config.kart = st->config.character * 3;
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
    st->emb_color = 4; /* red */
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
    st->result_start_frame = st->frame; /* phase 13: idade=0 */
    st->result_mission_prev_grade = 0;
    memset(&st->result_info, 0, sizeof(st->result_info));
    st->result_info.grade = -1;
    st->result_tt = 0;
    st->result_tt_new_total = 0;
    st->result_tt_new_lap = 0;
    st->result_tt_best_lap_ms = 0;
    /* Compatibilidade com o main atual (fase 12): ele chama
     * menu_show_results(..., mission.stars) apos a missao, e
     * stars agora e' 0..3 (grade 5/6/7) - sem isto viraria
     * "Bronze/Silver/Gold Trophy". Com config.mode=missao,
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

void menu_show_results_info(MenuState *st,
                            const MenuResultEntry *entries,
                            int count, int player_idx, int trophy,
                            const MenuResultInfo *info)
{
    menu_show_results(st, entries, count, player_idx, trophy);
    if (info) st->result_info = *info;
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
    int i = grade <= 4 ? 0 : grade - 4; /* letter=placa, 5/6/7=1/2/3* */
    if (grade < 2 || grade > 7) return NULL;
    return level_screen ? lv[i] : ms[i];
}
int menu_mission_grade_from_save(int slot)
{
    return slot >= 1 && slot <= 6 ? slot + 1 : 0;
}
int menu_mission_level_grade(const MkdsSave *save, int level)
{
    /* GetMissionRunLVselMinRecordValue fiel (see fase6.h). */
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
        return 1; /* without record anterior/melhora: not pisca */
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

/* ================= navigation ================= */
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
    /* Reposiciona o cursor no item that levou until here, when da. */
    switch (st->screen) {
    case MENU_ST_MAIN: st->cursor = 0; break;
    case MENU_ST_MODE: st->cursor = st->config.mode; break;
    case MENU_ST_CC: st->cursor = st->config.cc; break;
    case MENU_ST_CHARACTER: st->cursor = st->config.character; break;
    case MENU_ST_KART: st->cursor = st->config.kart % 3; break;
    case MENU_ST_CUP: st->cursor = st->config.cup; break;
    case MENU_ST_TRACK: st->cursor = st->config.track % 4; break;
    case MENU_ST_VS_RULES: st->cursor = 5; break; /* lap no OK */
    default: break;
    }
    st->rep_dir = 0;
    st->rep_timer = 0;
}

/* Direcao com repeticao: dispara na borda, repete apos ~18 frames
 * a cada 5 (emblema: 12/3 p/ desenhar sem arrastar). Retorna bits
 * MENU_BTN_UP/DOWN/LEFT/RIGHT que "fired" neste frame. */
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
    case 0: /* engine */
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
    int confirm = (pressed & MENU_BTN_CIRCLE) != 0; /* DS A */
    int confirm_start = confirm || (pressed & MENU_BTN_START);
    int cancel = (pressed & MENU_BTN_CROSS) != 0; /* DS B */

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
                st->config.cc = MKDS_CC_150; /* without cilindrada */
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
        /* Fase 19: grade 2x2 como os botoes engine_s originais;
         * antes era lista vertical e Esq/Dir nao fazia nada. */
        move_cursor(st, dir, 4, 2);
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
                st->mission_step = 0;   /* starts in the choice of phase */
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
                if (!menu_mission_level_unlocked(st->save,
                                                 st->cursor))
                    return MENU_ACTION_DENIED;
                st->mission_level = st->cursor;
                st->mission_step = 1;
                st->cursor = 0;
            }
        } else {
            /* mission -> celula visual (col,line) of the grade 3x3 */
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
                if (!menu_mission_unlocked(st->save,
                                           st->mission_level,
                                           st->cursor))
                    return MENU_ACTION_DENIED;
                st->config.cup = st->mission_level; /* phase 0..6 */
                st->config.track = st->cursor;      /* mission 0..8 */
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
            /* Frente 15: minimapa tem 2 vistas (cabecinhas /
             * tracado limpo, SELECT alterna na corrida). */
            int max = (st->cursor <= 1) ? 10 : 1;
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
        if (held & MENU_BTN_CIRCLE) /* DS A paints */
            menu_emblem_set(st, st->emb_x, st->emb_y, st->emb_color);
        if (held & MENU_BTN_SQUARE)
            menu_emblem_set(st, st->emb_x, st->emb_y, 0);
        if (pressed & MENU_BTN_START) {
            menu_emblem_pack(st, st->save->emblem);
            back(st);
            return MENU_ACTION_SAVE;
        }
        if (cancel) back(st); /* descarta: copy recarrega in the entry */
        break;
    }
    }
    return MENU_ACTION_NONE;
}

MenuAction menu_update(MenuState *st, u16 pressed, float lx, float ly)
{
    return menu_update_ex(st, pressed, pressed, lx, ly);
}

/* ================= drawing (default hud.c) ================= */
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
        /* Font NFTR not uploaded (VRAM): FontM in time of nada. */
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
    /* Frente 23: MESMO mapa anisotropico de ui_draw_image_ds
     * (ui_assets.c): sx=2,1875, sy=2,0417, origem (40,28), centro
     * x=320. Texto BNLL e painel/picture tem que andar juntos. */
    float scx = 2.0f * (MKDS_SAFE_RIGHT - MKDS_SCREEN_W * 0.5f)
                / 256.0f;
    float scy = scx / 1.0714286f;
    if (sx) *sx = (MKDS_SCREEN_W - 256.0f * scx) * 0.5f + ds_x * scx;
    if (sy) *sy = (MKDS_SCREEN_H - 192.0f * scy) * 0.5f + ds_y * scy;
    return 1;
}
/* Fase 20 (UI): sprites 2D originais em escala uniforme saiam 6,7%
 * mais estreitos na CRT 4:3 (PAR 0,9333, mesmo erro que as fases 15/19B
 * ja corrigiram em fundo/titulo/minimapa/3D). Retorna a ancora x para
 * desenhar com sx = scale*1,0714 mantendo o CENTRO visivel; se o sprite
 * original cabia na area segura, o alargado tambem e' mantido dentro
 * dela (empurra, nunca corta). ox/w em px DS do sprite. */
float menu_par_anchor_x(float x, float ox, float w, float scale,
                        float *sx_out)
{
    float sx = scale * 1.0714286f;
    float l0 = x + ox * scale, r0 = l0 + w * scale;
    float vw = w * sx, vl = (l0 + r0) * 0.5f - vw * 0.5f;
    if (l0 >= MKDS_SAFE_LEFT - 0.5f && r0 <= MKDS_SAFE_RIGHT + 0.5f &&
        vw <= MKDS_SAFE_RIGHT - MKDS_SAFE_LEFT) {
        if (vl + vw > MKDS_SAFE_RIGHT) vl = MKDS_SAFE_RIGHT - vw;
        if (vl < MKDS_SAFE_LEFT) vl = MKDS_SAFE_LEFT;
    }
    if (sx_out) *sx_out = sx;
    return vl - ox * sx;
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
/* Geometria of the items redesenhados in the phase 11 (a font only
 * p/ drawing + host test). */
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
{   /* range horizontal below of stats/preview, above do OK */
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
/* Fase 19: geometria sem sobreposicao (ver menu.h). Os valores
 * sairam do render headless com os assets reais: cada retangulo
 * e' o tamanho VISIVEL do sprite/painel na escala desenhada. */
int menu_main_item_rect(int i, float *x, float *y, float *w, float *h)
{   /* 4 itens iguais 450x54: item 0 = btn_single original
     * 248x32 em escala 420/248=1,694 (visivel 450x54 com PAR);
     * itens 1..3 paineis da mesma caixa; titulo recortado
     * termina y104, itens terminam y332, descricao y348,
     * rodape y398 */
    if (i < 0 || i >= 4) return 0;
    return set_rect(x, y, w, h, 95, 104.0f + i * 58.0f, 450, 54);
}
int menu_mode_button_rect(int i, float *x, float *y, float *w, float *h)
{   /* botoes originais 208x32 em escala 1,75 = visivel 390x56
     * com PAR, passo 57 (titulo mode_m00 em escala 1,5 termina
     * y78; botoes terminam y368, descricao y376, rodape y398) */
    if (i < 0 || i >= 5) return 0;
    return set_rect(x, y, w, h, 125, 84.0f + i * 57.0f, 390, 56);
}
int menu_cc_item_rect(int i, float *x, float *y, float *w, float *h)
{   /* botoes engine_s originais 136x72 em escala 1,85 =
     * visivel 269x133 com PAR, grade 2x2 x46..315/326..595
     * (area segura 32..600), y106..375, rodape y398 */
    if (i < 0 || i >= 4) return 0;
    return set_rect(x, y, w, h, 46.0f + (i % 2) * 280.0f,
                    106.0f + (i / 2) * 136.0f, 269, 133);
}
int menu_char_cell_rect(int i, float *x, float *y, float *w, float *h)
{   /* grade 4x3 a esquerda do preview (x372); stats abaixo
     * terminam y390, antes do rodape y398 */
    if (i < 0 || i >= MENU_CHARS) return 0;
    return set_rect(x, y, w, h, 40.0f + (i % 4) * 82.0f,
                    88.0f + (i / 4) * 60.0f, 76, 56);
}
int menu_battle_item_rect(int i, float *x, float *y, float *w, float *h)
{   /* grade 2x3 of arenas; buttons of type below (kind) */
    if (i < 0 || i >= MENU_BATTLE_ARENAS) return 0;
    return set_rect(x, y, w, h, 60.0f + (i % 2) * 280.0f,
                    106.0f + (i / 2) * 54.0f, 260, 44);
}
int menu_battle_kind_rect(int i, float *x, float *y, float *w, float *h)
{   /* btn_balloon/btn_shine originais 263x48 em escala 1,0
     * (antes escala DS 2,104: 553 px cada, cortados nas bordas
     * e um sobre o outro/rodape) */
    if (i < 0 || i >= 2) return 0;
    return set_rect(x, y, w, h, 43.0f + i * 290.0f, 268, 263, 48);
}
int menu_record_row_rect(int i, float *x, float *y, float *w, float *h)
{   /* 4 linhas/pagina abaixo do titulo RECORDS recortado
     * (antes as linhas BNLL caiam sobre o titulo e as faixas
     * coloridas do record_top_m inteiro) */
    if (i < 0 || i >= MENU_RECORDS_PER_PAGE) return 0;
    return set_rect(x, y, w, h, 70, 118.0f + i * 62.0f, 500, 52);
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
#include <stdlib.h>
#include "ui_assets.h"
enum { UI_TITLE, UI_MENU, UI_ENGINE, UI_CHAR, UI_KART, UI_CUP,
       UI_SELECT2, UI_RECORD, UI_OPTION, UI_EMBLEM, UI_RESULT,
       UI_COUNT };
static UiBundle ui_bundles[UI_COUNT];
static int ui_block_active; /* block do menu resident in the arena */
static int ui_tried[UI_COUNT];
static int ui_ids[UI_COUNT] = { -1, -1, -1, -1, -1, -1,
                                -1, -1, -1, -1, -1 };
static const char *const ui_files[UI_COUNT] = {
    "ui/title.mk2u", "ui/menu.mk2u", "ui/engine.mk2u", "ui/char.mk2u",
    "ui/kart.mk2u", "ui/cup.mk2u", "ui/select2.mk2u", "ui/record.mk2u",
    "ui/option.mk2u", "ui/emblem.mk2u", "ui/result.mk2u"
};
/* Streaming: no maximo 4 bundles de menu residentes (title+menu
 * pinned + 2 rotativos da tela atual/proxima). Antes os 11 ficavam
 * residentes p/ sempre apos o boot_preload. Eviction so acontece
 * aqui, na entrada de uma tela nova (apos o vram_reset da troca de
 * tela no main.c): nenhuma textura do frame anterior e' referenciada
 * pela RAM liberada, e o bundle evictado recarrega sob demanda. */
#define UI_MAX_RESIDENT 4
static int ui_evict_cb(int id, void *ctx)
{
    (void)ctx;
    for (int i = 0; i < UI_COUNT; i++) {
        if (ui_ids[i] != id) continue;
        const AsEntry *e = as_entry(id);
        int bytes = e ? (int)e->bytes : 0;
        ui_assets_unload(&ui_bundles[i]);
        ui_tried[i] = 0; /* recarrega sob demanda */
        as_mark_evicted(id);
        return bytes > 0 ? bytes : 1;
    }
    return 0;
}
static int ui_register(int idx)
{
    if (ui_ids[idx] < 0) {
        ui_ids[idx] = as_register(ui_files[idx], AS_CAT_UI);
        if (idx == UI_TITLE || idx == UI_MENU)
            as_set_pinned(ui_ids[idx], 1);
    }
    return ui_ids[idx];
}
static void ui_evict_to_fit(int idx)
{
    /* Bloco residente: eviction NUNCA roda. Antes, uma falha de
     * outro bundle desfixava char/kart (set_selection_pinned(0))
     * e o LRU expulsava justamente os dois da arena -- selecao
     * recarregava fatiado disputando a musica (revisao 2026-12-22). */
    if (ui_block_active) return;
    while (as_resident_count(AS_CAT_UI) >= UI_MAX_RESIDENT) {
        if (!as_evict_lru(AS_CAT_UI, 1, 1, ui_ids[idx],
                          ui_evict_cb, NULL))
            break; /* tudo pinned/em uso: loads same assim */
    }
}
/* Carga SINCRONA: so no boot (title+menu, tela de loading com
 * progresso). Nas telas, bundle novo entra FATIADO (abaixo):
 * char.mk2u tem 343 KB e cup.mk2u 747 KB -- ler isso num frame
 * so, via mass:/USB, era a "freeze" ao entrar na escolha de
 * personagem (relato 2026-12-22). */
static UiBundle *ui_get_sync(int idx)
{
    ui_register(idx);
    if (ui_assets_valid(&ui_bundles[idx])) {
        as_touch(ui_ids[idx]);
        return &ui_bundles[idx];
    }
    if (!ui_tried[idx]) {
        ui_tried[idx] = 1;
        ui_evict_to_fit(idx);
        as_mark_loading(ui_ids[idx]);
        if (ui_assets_load_alloc(&ui_bundles[idx], ui_files[idx],
                                 1024 * 1024) == 0)
            as_mark_resident(ui_ids[idx], ui_bundles[idx].size);
        else
            as_mark_failed(ui_ids[idx]);
    }
    return ui_assets_valid(&ui_bundles[idx]) ? &ui_bundles[idx] : NULL;
}
/* Carga fatiada de bundle de tela: 32 KB/frame pelo leitor do
 * assets.c, avancada 1x por frame em menu_ui_tick() (main.c).
 * Enquanto carrega, ui_get devolve NULL e o desenho usa o
 * fallback de primitivas -- a tela responde ao pad desde o
 * primeiro frame e a arte original entra quando fica pronta
 * (~11 frames p/ char, ~24 p/ cup). Um bundle por vez; se o
 * leitor estiver ocupado (musica/preview fatiados), espera sem
 * marcar falha. */
static int ui_loading_idx = -1;
static void *ui_loading_buf = NULL;
static int ui_loading_frames = 0;
static int ui_loading_seen = -1;
static void ui_loading_finish(int bytes)
{
    int idx = ui_loading_idx;
    void *buf = ui_loading_buf;
    ui_loading_idx = -1;
    ui_loading_buf = NULL;
    if (idx < 0 || !buf) { free(buf); return; }
    if (bytes <= 0) {
        free(buf);
        as_mark_failed(ui_ids[idx]);
        return;
    }
    void *shrunk = realloc(buf, (size_t)bytes);
    if (shrunk) buf = shrunk;
    if (ui_assets_load_mem(&ui_bundles[idx], buf, (u32)bytes) == 0) {
        ui_bundles[idx].owned = buf;
        as_mark_resident(ui_ids[idx], ui_bundles[idx].size);
    } else {
        free(buf);
        as_mark_failed(ui_ids[idx]);
    }
}
static UiBundle *ui_get(int idx);
static void ui_loading_cancel(void)
{
    if (ui_loading_idx < 0) return;
    assets_read_cancel();
    free(ui_loading_buf);
    ui_loading_buf = NULL;
    ui_tried[ui_loading_idx] = 0; /* tries of new in the lap */
    ui_loading_idx = -1;
    /* Watchdog zera junto: antes os contadores eram static da
     * funcao e um cancelamento aos ~1700 frames fazia a proxima
     * carga estourar o teto de 1800 quase de imediato. */
    ui_loading_frames = 0;
    ui_loading_seen = -1;
}
void menu_ui_tick(void)
{
    if (ui_loading_idx < 0) return;
    /* Watchdog (2026-12-22, trava na selecao): bundle normal leva
     * ~11 frames (char) a ~24 (cup) + busca; 1800 frames (30 s)
     * sem terminar = espera circular/leitor preso. Cancela e
     * marca falhou: a tela segue no fallback de primitivas em
     * vez de congelar com o leitor ocupado p/ sempre (preview e
     * musica esperavam esse leitor). Reentrar na tela de selecao
     * limpa o falhou (menu_ui_set_selection_pinned). */
    if (ui_loading_seen != ui_loading_idx) {
        ui_loading_seen = ui_loading_idx;
        ui_loading_frames = 0;
    }
    if (++ui_loading_frames > 1800) {
        int idx = ui_loading_idx;
        assets_read_cancel();
        free(ui_loading_buf);
        ui_loading_buf = NULL;
        ui_loading_idx = -1;
        ui_loading_seen = -1;
        ui_loading_frames = 0;
        ui_tried[idx] = 1;
        as_mark_failed(ui_ids[idx]);
        return;
    }
    int rc = assets_read_step(32 * 1024);
    if (rc != 0) {
        ui_loading_seen = -1;
        ui_loading_frames = 0;
        ui_loading_finish(rc);
    }
}
static int ui_idx_for_screen(MenuScreen screen)
{
    return screen == MENU_ST_CHARACTER ? UI_CHAR
         : screen == MENU_ST_KART ? UI_KART
         : screen == MENU_ST_CUP ? UI_CUP
         : screen == MENU_ST_CC ? UI_ENGINE
         : screen == MENU_ST_TITLE ? UI_TITLE : UI_MENU;
}
static int ui_art_disabled_mask; /* watchdog fps30 */
int menu_ui_screen_bundle_state(MenuScreen screen)
{
    int idx = ui_idx_for_screen(screen);
    if (idx != UI_MENU && (ui_art_disabled_mask & (1 << idx)))
        return 3; /* off: loading conclui no fallback */
    if (ui_assets_valid(&ui_bundles[idx])) return 2;
    if (ui_loading_idx == idx) return 1;
    if (ui_tried[idx]) return 3;
    return 0;
}
void menu_ui_request(MenuScreen screen)
{
    (void)ui_get(ui_idx_for_screen(screen));
}
void menu_ui_disable_art_for_screen(MenuScreen screen)
{
    int idx = ui_idx_for_screen(screen);
    if (idx != UI_MENU) ui_art_disabled_mask |= (1 << idx);
    if (ui_loading_idx == idx) ui_loading_cancel();
}
/* Correcao2: watchdog desliga a arte SO naquela visita. Antes a
 * mascara nunca resetava: um estouro no titulo/selecao apagava
 * os bonequinhos/preview pelo resto da sessao. Chamar a cada
 * entrada de tela; bundle que estava desligado volta a poder
 * carregar (ui_tried limpo so p/ os que estavam na mascara). */
void menu_ui_reset_art_disabled(void)
{
    for (int i = 0; i < UI_COUNT; i++)
        if ((ui_art_disabled_mask & (1 << i)) &&
            ui_loading_idx != i)
            ui_tried[i] = 0;
    ui_art_disabled_mask = 0;
}
void menu_ui_upload_budget_reset(void)
{
    /* 192 KB/frame renderizado a 30 FPS = mesma taxa dos
     * 96 KB/frame a 60 FPS, dentro do orcamento de 33 ms. */
    ui_assets_upload_budget_reset(192 * 1024);
}
/* Bloco do menu residente na arena (ver menu.h). Enquanto
 * ativo, NENHUMA tela libera bundle: a arte inteira do menu
 * ja esta na RAM e navegar nao pode reler do pendrive. */
int menu_ui_block_count(void) { return UI_COUNT; }
const char *menu_ui_block_file(int i)
{
    return (i >= 0 && i < UI_COUNT) ? ui_files[i] : NULL;
}
int menu_ui_block_adopt(int i, void *buf, u32 bytes)
{
    if (i < 0 || i >= UI_COUNT || !buf || bytes == 0) return -1;
    ui_register(i);
    if (ui_loading_idx == i) ui_loading_cancel();
    if (ui_assets_load_mem(&ui_bundles[i], buf, bytes) != 0) {
        ui_tried[i] = 0; /* fallback fatiado can try do disco */
        as_mark_failed(ui_ids[i]);
        return -2;
    }
    /* Identidade: bundle valido mas ERRADO (variante basename de
     * outra pasta) nao pode ser adotado como o certo -- icones
     * sumiriam sem erro e sem retry. Nome interno esperado e o
     * basename sem .mk2u (conferido nos 12 assets reais); tamanho
     * lido tem que ser o total do header (leitura curta = falha). */
    {
        const char *base = ui_files[i] + 3; /* skips "ui/" */
        char want[28];
        size_t wl = strlen(base);
        if (wl > 5 && wl - 5 < sizeof(want)) {
            memcpy(want, base, wl - 5);
            want[wl - 5] = 0;
            if (strcmp(ui_bundles[i].bundle_name, want) != 0 ||
                ui_bundles[i].size != bytes) {
                ui_assets_unload(&ui_bundles[i]);
                ui_tried[i] = 0; /* idem: not condena a screen */
                as_mark_failed(ui_ids[i]);
                return -3;
            }
        }
    }
    ui_bundles[i].owned = NULL; /* memory e' of the arena */
    ui_tried[i] = 1;
    as_set_pinned(ui_ids[i], 1);
    as_mark_resident(ui_ids[i], ui_bundles[i].size);
    return 0;
}
void menu_ui_block_release_all(void)
{
    ui_loading_cancel();
    for (int i = 0; i < UI_COUNT; i++) {
        if (ui_assets_valid(&ui_bundles[i]))
            ui_assets_unload(&ui_bundles[i]); /* owned=NULL in the arena */
        ui_tried[i] = 0;
        if (ui_ids[i] >= 0) {
            as_set_pinned(ui_ids[i], i == UI_TITLE || i == UI_MENU);
            as_mark_evicted(ui_ids[i]);
        }
    }
    ui_block_active = 0;
}
int menu_ui_block_resident_count(void)
{
    int n = 0;
    for (int i = 0; i < UI_COUNT; i++)
        if (ui_assets_valid(&ui_bundles[i])) n++;
    return n;
}
u32 menu_ui_block_resident_bytes(void)
{
    u32 total = 0;
    for (int i = 0; i < UI_COUNT; i++)
        if (ui_assets_valid(&ui_bundles[i]))
            total += ui_bundles[i].size;
    return total;
}
int menu_ui_block_essential_resident(void)
{
    static const int essential[] = { UI_TITLE, UI_MENU, UI_ENGINE,
                                     UI_CHAR, UI_KART, UI_CUP };
    for (unsigned i = 0; i < sizeof(essential) / sizeof(essential[0]); i++)
        if (!ui_assets_valid(&ui_bundles[essential[i]])) return 0;
    return 1;
}
int menu_ui_block_active(void) { return ui_block_active; }
void menu_ui_block_set_active(int on)
{
    ui_block_active = on;
    if (!on) {
        /* Fallback (essencial falhou): bundles adotados na arena
         * nao ficam pinned p/ sempre -- LRU/release_except voltam
         * a funcionar e a RAM nao fica presa sem necessidade. */
        for (int i = 0; i < UI_COUNT; i++)
            if (ui_ids[i] >= 0)
                as_set_pinned(ui_ids[i],
                              i == UI_TITLE || i == UI_MENU);
    }
}

void menu_ui_release_except(MenuScreen screen)
{
    if (ui_block_active) return; /* block resident: not frees */
    int keep = ui_idx_for_screen(screen);
    if (ui_loading_idx >= 0 && ui_loading_idx != keep)
        ui_loading_cancel();
    for (int i = 0; i < UI_COUNT; i++) {
        if (i == UI_MENU || i == keep ||
            !ui_assets_valid(&ui_bundles[i]))
            continue;
        ui_assets_unload(&ui_bundles[i]);
        ui_tried[i] = 0;
        if (ui_ids[i] >= 0) as_mark_evicted(ui_ids[i]);
    }
}
static UiBundle *ui_get(int idx)
{
    if (idx != UI_MENU && (ui_art_disabled_mask & (1 << idx)))
        return NULL; /* art off: fallback of primitivas */
    ui_register(idx);
    if (ui_assets_valid(&ui_bundles[idx])) {
        as_touch(ui_ids[idx]);
        return &ui_bundles[idx];
    }
    if (ui_tried[idx] || ui_loading_idx >= 0)
        return NULL; /* failed before, or other bundle loading */
    if (assets_read_busy())
        return NULL; /* musica/preview reading: tries no prox frame */
    ui_evict_to_fit(idx);
    ui_loading_buf = malloc(1024 * 1024);
    if (!ui_loading_buf) {
        ui_tried[idx] = 1;
        as_mark_failed(ui_ids[idx]);
        return NULL;
    }
    as_mark_loading(ui_ids[idx]);
    int rc = assets_read_begin(ui_files[idx], ui_loading_buf,
                               1024 * 1024);
    if (rc == 0) {
        ui_tried[idx] = 1;
        ui_loading_idx = idx; /* menu_ui_tick advances 32 KB/frame */
        return NULL;
    }
    /* Cache hit (rc>0, already copiado) or failure imediata (rc<0). */
    ui_tried[idx] = 1;
    ui_loading_idx = idx;
    ui_loading_finish(rc);
    return ui_assets_valid(&ui_bundles[idx]) ? &ui_bundles[idx] : NULL;
}
/* Telas de selecao (personagem/kart): char+kart pinned enquanto
 * nelas, p/ o teto de residentes nunca descarregar o bundle da
 * tela atual entre engine->char->kart. Fora delas, voltam ao
 * pool LRU normal. Chamado pelo main na troca de tela. */
void menu_ui_set_selection_pinned(int on)
{
    /* Bloco residente: char/kart ficam pinned p/ sempre; sair da
     * selecao nao pode desfixar (ver ui_evict_to_fit). */
    if (ui_block_active && !on) on = 1;
    as_set_pinned(ui_register(UI_CHAR), on);
    as_set_pinned(ui_register(UI_KART), on);
    if (on) {
        /* Bundle que falhou (ex.: watchdog) tenta de novo ao
         * reentrar na selecao, nao fica no fallback p/ sempre. */
        if (!ui_assets_valid(&ui_bundles[UI_CHAR]) &&
            ui_loading_idx != UI_CHAR)
            ui_tried[UI_CHAR] = 0;
        if (!ui_assets_valid(&ui_bundles[UI_KART]) &&
            ui_loading_idx != UI_KART)
            ui_tried[UI_KART] = 0;
    }
}
/* Antes da corrida: libera todos os bundles de menu menos o
 * ui/menu (fundo xadrez da tela de carregamento). Titulo e telas
 * de selecao recarregam sob demanda na volta ao menu. */
void menu_ui_release_for_race(void)
{
    ui_loading_cancel(); /* leitor free p/ a load of the race */
    for (int i = 0; i < UI_COUNT; i++) {
        if (i == UI_MENU || !ui_assets_valid(&ui_bundles[i]))
            continue;
        ui_assets_unload(&ui_bundles[i]);
        ui_tried[i] = 0;
        if (ui_ids[i] >= 0) as_mark_evicted(ui_ids[i]);
    }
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
    if (!b) return 0;
    int w = 0, h = 0, ox = 0, oy = 0;
    if (ui_assets_image_info(b, name, &w, &h, &ox, &oy) != 0) return 0;
    float sx, nx = menu_par_anchor_x(x, (float)ox, (float)w, scale, &sx);
    return ui_draw_image_xy(gs, b, name, nx, y, sx, scale, z);
}
void menu_ui_invalidate(void)
{
    for (int i = 0; i < UI_COUNT; i++)
        if (ui_tried[i]) ui_assets_invalidate(&ui_bundles[i]);
}
/* Streaming: o boot carrega SO o essencial do titulo/menu
 * (title+menu). Os demais bundles entram sob demanda na tela que
 * os usa (ui_get lazy + teto de residentes acima). */
int menu_ui_preload(void (*cb)(const char *name, int done,
                               int total, void *ctx), void *ctx)
{
    static const int essential[2] = { UI_TITLE, UI_MENU };
    int ok = 0;
    for (int i = 0; i < 2; i++) {
        if (ui_get_sync(essential[i])) ok++;
        if (cb) cb(ui_files[essential[i]], i + 1, 2, ctx);
    }
    return ok;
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
void menu_ui_tick(void) {}
void menu_ui_set_selection_pinned(int on) { (void)on; }
int menu_ui_screen_bundle_state(MenuScreen screen)
{ (void)screen; return 2; }
void menu_ui_release_except(MenuScreen screen) { (void)screen; }
void menu_ui_request(MenuScreen screen) { (void)screen; }
void menu_ui_disable_art_for_screen(MenuScreen screen)
{ (void)screen; }
void menu_ui_reset_art_disabled(void) {}
void menu_ui_upload_budget_reset(void) {}
void menu_ui_release_for_race(void) {}
int menu_ui_block_count(void) { return 0; }
const char *menu_ui_block_file(int i) { (void)i; return NULL; }
int menu_ui_block_adopt(int i, void *buf, u32 bytes)
{ (void)i; (void)buf; (void)bytes; return -1; }
void menu_ui_block_release_all(void) {}
int menu_ui_block_resident_count(void) { return 0; }
u32 menu_ui_block_resident_bytes(void) { return 0; }
int menu_ui_block_essential_resident(void) { return 0; }
int menu_ui_block_active(void) { return 0; }
void menu_ui_block_set_active(int on) { (void)on; }
int menu_ui_preload(void (*cb)(const char *name, int done,
                               int total, void *ctx), void *ctx)
{ (void)cb; (void)ctx; return 0; }
enum { UI_TITLE, UI_MENU, UI_ENGINE, UI_CHAR, UI_KART, UI_CUP,
       UI_SELECT2, UI_RECORD, UI_OPTION, UI_EMBLEM, UI_RESULT };
#define gsKit_set_scissor(gs, v) ((void)0)
#define GS_SETREG_SCISSOR(a, b, c, d) 0
#define GS_SCISSOR_RESET 0
#endif

/* Fundo de carregamento (fase 14 frente C, foto do Rhuan fase 13):
 * so o xadrez azul original back_s, como na transicao do DS -- sem
 * faixa vermelha, sem titulo inventado, sem texto grande. */
int menu_draw_loading_bg_z(GSGLOBAL *gs, int z)
{
    /* Fase 15E: sangra ate as bordas (antes so a area DS mapeada,
     * com moldura da cor de clear ao redor). */
    return ui_full(gs, UI_MENU, "back_s", z);
}
int menu_draw_loading_bg(GSGLOBAL *gs)
{
    return menu_draw_loading_bg_z(gs, Z_MENU - 10);
}

void menu_title_art_rect(float *x, float *y, float *w, float *h)
{
    /* Frente 23: arte dentro da area segura com faixa inferior
     * INTEIRA dentro do overscan (antes y408..448: dica encostada
     * na borda, diag e miniatura do emblema cortados na TV).
     * 640x448: x=57,1 y=24 w=525,7 h=368; faixa y392..426
     * (MKDS_SAFE_BOT). Largura segue o framebuffer p/ exibir 4:3. */
    float hh = (float)MKDS_SCREEN_H - 80.0f;
    float ww = hh * (float)MKDS_SCREEN_W / (float)MKDS_SCREEN_H;
    if (x) *x = ((float)MKDS_SCREEN_W - ww) * 0.5f;
    if (y) *y = 24.0f;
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
 * texto "RANK <letter/stars>" na mesma posicao. */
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
     * cor de clear chapada: a "solid blue frame" da foto do
     * titulo fase 14, presente em TODOS os menus. Botoes/texto
     * seguem na area segura (ui_ds). */
    int idx = UI_MENU; const char *bg = "back_s";
    if (screen == MENU_ST_TITLE) { idx = UI_TITLE; bg = "title_sub_bg"; }
    else if (screen == MENU_ST_CC) { idx = UI_MENU; bg = "back_m"; }
    else if (screen == MENU_ST_CUP || screen == MENU_ST_TRACK ||
             screen == MENU_ST_RESULTS) { idx = UI_MENU; bg = "back_m"; }
    else if (screen == MENU_ST_EMBLEM) { idx = UI_EMBLEM; bg = "emblem_m_bg"; }
    if (with_preview) {
        /* Four ranges outside do rectangle do preview. */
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
/* Item de lista com caixa de selecao pulsante (retangulo
 * explicito, fase 19: a geometria vem dos helpers *_rect). */
static void draw_item_rect(GSGLOBAL *gs, GSFONTM *font,
                           const MenuState *st, float x, float y,
                           float w, float h, const char *label,
                           int selected, int locked)
{
    /* Painel sempre (fase 15E): sem ele, item nao selecionado era
     * texto branco sobre o painel branco do select_game_single
     * (invisivel) e o selecionado virava barra amarela solta.
     * Azul escuro igual aos botoes de modo; selecionado amarelo. */
    if (selected) {
        int pulse = (st->frame / 15) & 1;
        rect(gs, x, y, x + w, y + h, Z_MENU,
             pulse ? COL(0xFF, 0xC8, 0x20, 0x80)
                   : COL(0xFF, 0xE8, 0x60, 0x80));
    } else {
        rect(gs, x, y, x + w, y + h, Z_MENU,
             locked ? COL(0x30, 0x38, 0x58, 0x80)
                    : COL(0x18, 0x30, 0xA8, 0x80));
    }
    frame(gs, x, y, x + w, y + h, Z_MENU,
          COL(0xFF, 0xFF, 0xFF, 0x80));
    u64 c = locked ? COL(0x90, 0x90, 0x98, 0x80)
          : selected ? COL(0x20, 0x20, 0x60, 0x80)
                     : COL(0xFF, 0xFF, 0xFF, 0x80);
    text(gs, font, x + 14, y + (h - 20.0f) * 0.5f, 0.78f, c, label);
}
static void draw_item(GSGLOBAL *gs, GSFONTM *font, const MenuState *st,
                      float x, float y, float w, const char *label,
                      int selected, int locked)
{
    draw_item_rect(gs, font, st, x, y - 4, w, 34, label,
                   selected, locked);
}
static void draw_stats(GSGLOBAL *gs, GSFONTM *font, float x, float y,
                       float step, const u8 stats[MENU_STAT_COUNT])
{
    for (int i = 0; i < MENU_STAT_COUNT; i++) {
        float yy = y + i * step;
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
#ifndef MKDS_HOST_TEST
    /* Teto de uploads lazy/frame: quando o bundle da tela fica
     * pronto, titulo+icones+nome nao sobem todos num frame so. */
    ui_assets_upload_budget_reset(192 * 1024); /* fps30 */
#endif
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
                   "for PlayStation 2");
        }
        if ((st->frame / 30) & 1) {
            /* press_a na mesma posicao relativa da arte (ancora
             * DS 128,168 mapeada p/ o retangulo novo). */
            if (!ui_xy(gs, UI_TITLE, "press_a0",
                       ax + 128.0f * asx, ay + 168.0f * asy,
                       asx, asy, Z_MENU + 1))
                text_c(gs, font, 320, 268, 1.0f,
                       COL(0xFF, 0xFF, 0xFF, 0x80), "Press START");
        }
        /* Fase 19: dica SEMPRE visivel na faixa inferior (antes
         * piscava junto com o press_a e caia sobre o copyright
         * da arte). Diagnostico de audio VISIVEL ja no titulo
         * (fase 15E) na mesma faixa, abaixo da dica. */
        /* Faixa so ate a area segura (y<=426): abaixo dela e'
         * overscan, nada de conteudo. Dica legivel (0,52, fonte
         * original via text()); diag (so L2+R2) abaixo, tambem
         * dentro da faixa. */
        rect(gs, 0, ay + ah, MKDS_SCREEN_W, MKDS_SAFE_BOT,
             Z_MENU + 1, COL(16, 32, 72, 0x68));
        text_c(gs, font, 320, ay + ah + 4.0f, 0.52f,
               COL(0xFF, 0xFF, 0xFF, 0x80),
               "START / Circle confirm   Cross back");
        if (audio_diag && audio_diag[0])
            text_c(gs, font, 320, ay + ah + 21.0f, 0.42f,
                   COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        /* Miniatura do emblema salvo (24x24, dentro da area
         * segura x40..64/y396..420; antes 32x32 em x6..38,
         * y408..440, cortada nos dois eixos na TV). */
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                int p = menu_emblem_get(st, x, y);
                if (p)
                    rect(gs, 40.0f + x * 0.75f,
                         ay + ah + 4.0f + y * 0.75f,
                         40.75f + x * 0.75f,
                         ay + ah + 4.75f + y * 0.75f,
                         Z_MENU + 1,
                         COL(menu_emblem_palette[p][0],
                             menu_emblem_palette[p][1],
                             menu_emblem_palette[p][2], 0x80));
            }
        break;
    }
    case MENU_ST_MAIN: {
        static const char *items[4] = {
            "Single Player", "Records", "Options", "Emblem"
        };
        static const char *desc[4] = {
            "Grand Prix, Time Trials, VS, Battle and Mission",
            "Best Time Trial times per track",
            "Music, effects, minimap and rumble",
            "Draw your 32x32 emblem"
        };
        /* Fase 19: so o titulo SELECT GAME original, recortado
         * por scissor (o select_game_single inteiro traz 2
         * paineis brancos vazios das descricoes single/multi da
         * tela de cima; os itens caiam sobre eles e o Recordes
         * sobre o botao SINGLE PLAYER -- render fase 19). */
        gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, MKDS_SCREEN_W,
                                                0, 104));
        int title_ok = ui_ds(gs, UI_MENU, "select_game_single",
                             0, 0, Z_MENU);
        gsKit_set_scissor(gs, GS_SCISSOR_RESET);
        if (!title_ok)
            draw_header(gs, font, "MAIN MENU");
        /* Botao SINGLE PLAYER original; demais itens sao adaptacao
         * offline (Recordes/Opcoes/Emblema nao tem botao no DS aqui),
         * todos na mesma largura (menu_main_item_rect). */
        for (int i = 0; i < 4; i++) {
            float x, y, w, h;
            menu_main_item_rect(i, &x, &y, &w, &h);
            if (i == 0 &&
                ui_img(gs, UI_TITLE,
                       st->cursor == 0 ? "btn_single_on"
                                       : "btn_single_off",
                       x + w * 0.5f, y + h * 0.5f,
                       /* 420/248: visivel 450x54 com PAR, igual
                        * a caixa (w/248 alargaria p/ 482x58) */
                       420.0f / 248.0f, Z_MENU + 1))
                continue;
            draw_item_rect(gs, font, st, x, y, w, h, items[i],
                           st->cursor == i, 0);
        }
        text_c(gs, font, 320, 348, 0.55f, COL(0xFF, 0xE8, 0x60, 0x80),
               desc[st->cursor]);
        draw_footer(gs, font, "Circle: confirm   Cross: title",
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
        /* Titulo menor que os botoes (hierarquia da tela unica):
         * mode_m00 256x40 em escala 1,5 = 411x60 com PAR,
         * centrado em (320,48); via ui_ds virava 539x84 e
         * dominava a tela. Fallback draw_header se faltar. */
        int orig = ui_img(gs, UI_MENU, "mode_m00", 320, 48, 1.5f,
                          Z_MENU);
        if (!orig) draw_header(gs, font, "GAME MODE");
        /* Botoes em escala 1,75 com passo 57
         * (menu_mode_button_rect). Sombra +4/+4 na mesma escala. */
        for (int i = 0; i < 5; i++) {
            float x, y, w, h;
            menu_mode_button_rect(i, &x, &y, &w, &h);
            ui_img(gs, UI_MENU, "mode_s10", x + w * 0.5f + 4,
                   y + h * 0.5f + 4, 1.75f, Z_MENU);
            if (!ui_img(gs, UI_MENU,
                        st->cursor == i ? btn_on[i] : btn_off[i],
                        x + w * 0.5f, y + h * 0.5f, 1.75f,
                        Z_MENU + 1))
                draw_item_rect(gs, font, st, x, y, w, h, items[i],
                               st->cursor == i, 0);
        }
        text_c(gs, font, 320, 376, 0.55f, COL(0xFF, 0xE8, 0x60, 0x80),
               menu_mode_description(st->cursor));
        draw_footer(gs, font, "Circle: confirm   Cross: back",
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
            "Engine", "CPU", "Track list", "Rule", "Teams"
        };
        static const char *engine_fb[4] = {"50cc", "100cc", "150cc",
                                           "Mirror"};
        static const char *cpu_fb[4] = {"No CPU", "Easy", "Normal",
                                        "Hard"};
        static const char *list_fb[3] = {"In order", "Random",
                                         "Choose"};
        static const char *rule_fb[3] = {"Win Count", "Race Count",
                                         "Free"};
        static const char *teams_fb[3] = {"Off", "On",
                                          "Choose team"};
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
        /* Fase 19: sem cabecalho inventado -- ele caia sobre a
         * 1a linha BNLL (rotulo y58, valor y72). Dica curta no
         * topo, acima da 1a linha; o OK BNLL (y399) dispensa o
         * rodape centralizado, que caia sobre ele. */
        text_c(gs, font, 320, 28, 0.5f, COL(0xFF, 0xE8, 0x60, 0x80),
               "VS RULES - L/R value  L1/R1 count/team");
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
                     0.5f, lc, "(locked)");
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
                     cfg->vs_player_team ? "Blue Team (L1/R1)"
                                         : "Red Team (L1/R1)");
            }
        }
        {   /* OK (label BNLL 13) */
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
        text_c(gs, font, 320, 366, 0.5f, COL(0xFF, 0xE8, 0x60, 0x80),
               "Circle next/OK  START confirm  Cross back");
        if (audio_diag && audio_diag[0])
            text(gs, font, 40, 404, 0.4f,
                 COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        break;
    }

    case MENU_ST_CC: {
        static const char *items[4] = {
            "50cc", "100cc", "150cc", "Mirror"
        };
        /* Fase 19: botoes grandes originais engine_s (cogumelos
         * + rotulo assados): off = azul, on = ciano, sombra
         * preta atras -- celulas 0/1/2, 3/4/5, 6/7/8, 9/10/11
         * conferidas no bundle. Antes so o rotulo ccNN solto
         * sobre o xadrez, moldura deslocada e a faixa
         * engine_m_bg cortando o MIRROR. */
        static const char *cc_off[4] = {"engine_s00", "engine_s03",
                                        "engine_s06", "engine_s09"};
        static const char *cc_on[4] = {"engine_s01", "engine_s04",
                                       "engine_s07", "engine_s10"};
        static const char *cc_sh[4] = {"engine_s02", "engine_s05",
                                       "engine_s08", "engine_s11"};
        if (!ui_ds(gs, UI_ENGINE, "engine_title", 128, 24, Z_MENU))
            draw_header(gs, font, "ENGINE CLASS");
        for (int i = 0; i < 4; i++) {
            int locked = !menu_cc_unlocked(st, i);
            float x, y, w, h;
            menu_cc_item_rect(i, &x, &y, &w, &h);
            ui_img(gs, UI_ENGINE, cc_sh[i], x + w * 0.5f + 5,
                   y + h * 0.5f + 5, 1.85f, Z_MENU);
            if (!ui_img(gs, UI_ENGINE,
                        st->cursor == i && !locked ? cc_on[i]
                                                   : cc_off[i],
                        x + w * 0.5f, y + h * 0.5f, 1.85f,
                        Z_MENU + 1)) {
                snprintf(buf, sizeof(buf), "%s%s", items[i],
                         locked ? "  (locked)" : "");
                draw_item_rect(gs, font, st, x, y + 40, w, 44, buf,
                               st->cursor == i, locked);
            } else if (locked) {
                text_c(gs, font, x + w * 0.5f, y + h - 24, 0.55f,
                       COL(0xFF, 0xFF, 0xFF, 0x80), "(locked)");
            }
        }
        draw_footer(gs, font, "Circle: confirm   Cross: back",
                    audio_diag);
        break;
    }

    case MENU_ST_CHARACTER: {
        if (!ui_ds(gs, UI_CHAR, "char_title", 128, 18, Z_MENU))
            draw_header(gs, font, "CHARACTER");
        for (int i = 0; i < MENU_CHARS; i++) {
            float x, y, w, h;
            menu_char_cell_rect(i, &x, &y, &w, &h);
            int locked = !menu_char_unlocked(st, i);
            /* Moldura/sombra originais char_s12/char_s15 (64x64,
             * opaco 40x40 centrado; ja no bundle char) em escala
             * 0,95 atras do icone atual, sombra +3/+3 como no
             * layout char_s; retangulo chapado so como fallback
             * se o sprite nao desenhar. */
            ui_img(gs, UI_CHAR, "char_s15", x + 41, y + 27, 0.95f,
                   Z_MENU);
            int moldura = ui_img(gs, UI_CHAR, "char_s12", x + 38,
                                 y + 24, 0.95f, Z_MENU + 1);
            if (!moldura)
                rect(gs, x, y, x + w, y + h, Z_MENU,
                     locked ? COL(0x28, 0x34, 0x58, 0x80)
                            : COL(0xFF, 0xFF, 0xFF, 0x80));
            if (st->cursor == i)
                frame(gs, x - 3, y - 3, x + w + 3, y + h + 3,
                      Z_MENU + 2, COL(0xFF, 0xC8, 0x20, 0x80));
            static const char *icon[12] = {
                "icon_mario", "icon_luigi", "icon_peach", "icon_yoshi",
                "icon_toad", "icon_dk", "icon_wario", "icon_bowser",
                "icon_daisy", "icon_drybones", "icon_waluigi", "icon_rob"
            };
            /* icon_* 40x40 em escala 0,85 = 34 px, centrado na
             * moldura (opaca 38x38; razao icone/moldura ~0,9,
             * original 32/40), nome embaixo. */
            if (locked ||
                !ui_img(gs, UI_CHAR, icon[i], x + 38, y + 24, 0.85f,
                        Z_MENU + 3)) {
                char ini[2] = { locked ? '?' : menu_chars[i].name[0], 0 };
                text_c(gs, font, x + 38, y + 7, 1.1f,
                       locked ? (moldura ? COL(0x50, 0x60, 0x80, 0x80)
                                         : COL(0xB8, 0xC8, 0xE8, 0x80))
                              : COL(0xC8, 0x20, 0x20, 0x80), ini);
            }
            text_c(gs, font, x + 38, y + 42, 0.50f,
                   locked ? (moldura ? COL(0x50, 0x60, 0x80, 0x80)
                                     : COL(0xB8, 0xC8, 0xE8, 0x80))
                          : COL(0x20, 0x20, 0x60, 0x80),
                   locked ? "???" : menu_chars[i].name);
        }
        int c = st->cursor;
        /* Fase 19: nome original do selecionado (name_* 128x32
         * em escala 0,8) e stats com passo 15 terminando y390
         * (antes passo 20: DRIFT/ITEMS caiam sobre o rodape e
         * o diagnostico). */
        static const char *name_img[12] = {
            "name_mario", "name_luigi", "name_peach", "name_yoshi",
            "name_toad", "name_dk", "name_wario", "name_bowser",
            "name_daisy", "name_drybones", "name_waluigi", "name_rob"
        };
        if (!menu_char_unlocked(st, c) ||
            !ui_img(gs, UI_CHAR, name_img[c], 160, 284, 0.8f,
                    Z_MENU + 1))
            text(gs, font, 40, 272, 0.85f, COL(0xFF, 0xE8, 0x60, 0x80),
                 menu_char_unlocked(st, c) ? menu_chars[c].name
                                           : "Locked");
        draw_stats(gs, font, 40, 302, 15.0f, menu_chars[c].stats);
        if (st->config.mode == MENU_MODE_TIME_TRIAL)
            text(gs, font, 40, 36, 0.65f, COL(0xFF, 0xE8, 0x60, 0x80),
                 "TIME TRIALS");
        draw_footer(gs, font, st->config.mode == MENU_MODE_TIME_TRIAL
                    ? "TIME TRIALS - Circle: confirm   Cross: back"
                    : "Circle: confirm   Cross: back",
                    audio_diag);
        break;
    }

    case MENU_ST_KART: {
        /* Fase 19: painel branco original kart_s_bg (caixa do
         * nome + trilhos dos stats) inteiro a esquerda do
         * preview, em escala 1,28 (256x162 -> 328x207 em
         * x36..364, y96..303); nome do personagem no topo,
         * nome do kart na caixa branca e rotulos/barras sobre
         * os trilhos do painel (proporcoes BNLL select_kart_s
         * preservadas dentro do painel). Antes: cabecalho
         * "KART" inventado e stats flutuando no xadrez, sem o
         * painel original. OK BNLL idx 6 (320,386) mantido e
         * os 3 karts na faixa y330..370. */
        int k = st->config.character * 3 + st->cursor;
        text(gs, font, 40, 52, 0.72f, COL(0xFF, 0xE8, 0x60, 0x80),
             menu_chars[st->config.character].name);
        text(gs, font, 40, 74, 0.5f, COL(0xFF, 0xFF, 0xFF, 0x80),
             "Choose a kart");
        /* Fase 20: painel NAO entra no PAR do ui_img -- alargado
         * iria a x383, invadindo o preview (x372) e desalinhando
         * labels/barras dos trilhos internos (geometria fase 19
         * provada em render). ui_xy direto = escala uniforme. */
        int panel = ui_xy(gs, UI_KART, "kart_s_bg", 36, 92,
                          1.28f, 1.28f, Z_MENU);
        text_c(gs, font, 200, panel ? 112 : 112, 0.65f,
               panel ? COL(0x20, 0x20, 0x60, 0x80)
                     : COL(0xFF, 0xFF, 0xFF, 0x80),
               menu_kart_unlocked(st, k) ? menu_karts[k].name
                                         : "???");
        for (int i = 0; i < MENU_STAT_COUNT; i++) {
            float ly = 150.0f + i * 20.5f;
            /* "ACCELERATION" em escala 0,55 termina antes da
             * barra x176 (trilho do painel em x~170). */
            text(gs, font, 48, ly, 0.55f,
                 panel ? COL(0x20, 0x20, 0x60, 0x80)
                       : COL(0xFF, 0xFF, 0xFF, 0x80),
                 menu_stat_label(i));
            float bx = 176, bw = 172;
            if (!panel) {
                rect(gs, bx, ly + 2, bx + bw, ly + 13, Z_MENU,
                     COL(0x10, 0x18, 0x28, 0x70));
                frame(gs, bx, ly + 2, bx + bw, ly + 13, Z_MENU + 1,
                      COL(0xFF, 0xFF, 0xFF, 0x60));
            }
            rect(gs, bx, ly + 3,
                 bx + bw * menu_karts[k].stats[i] / 100.0f,
                 ly + 11, Z_MENU + 1, COL(0x40, 0xE8, 0x60, 0x80));
        }
        for (int i = 0; i < MENU_KARTS_PER_CHAR; i++) {
            int kk = st->config.character * 3 + i;
            int locked = !menu_kart_unlocked(st, kk);
            float x, y, w, h;
            menu_kart_item_rect(i, &x, &y, &w, &h);
            /* Panel always (phase 15E, equal draw_item). */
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
                 locked ? "???" : menu_karts[kk].name);
            if (locked)
                text(gs, font, x + 48, y + 21, 0.48f, c,
                     "(locked)");
        }
        /* OK original do bundle (kart_s07 = estado aceso, paleta
         * ciano clara igual ao btn_single_on; kart_s06 e' o
         * apagado -- conferido nos pixels, frente 23). Centrado
         * em (320,384): opaco y373..395, entre a faixa de karts
         * (termina y370) e o rodape (y398). Sem sprite, texto. */
        if (!ui_img(gs, UI_KART, "kart_s07", 320, 384, 0.95f,
                    Z_MENU + 1))
            text_c(gs, font, 320, 378, 0.6f,
                   COL(0xFF, 0xE8, 0x60, 0x80), "OK");
        /* Footer dividido: o OK BNLL ocupa o center in y386. */
        text(gs, font, 40, 398, 0.55f, COL(0xFF, 0xFF, 0xFF, 0x80),
             "Circle: confirm");
        text(gs, font, MKDS_SAFE_RIGHT - 8.0f -
             text_w(0.55f, "Cross: back"), 398, 0.55f,
             COL(0xFF, 0xFF, 0xFF, 0x80), "Cross: back");
        if (audio_diag && audio_diag[0])
            text_c(gs, font, 320, 416, 0.44f,
                   COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        break;
    }

    case MENU_ST_CUP: {
        static const char *trophy_name[4] = {"", "Bronze", "Silver",
                                             "Gold"};
        ui_ds(gs, UI_CUP, "cup_panel", 0, 0, Z_MENU);
        if (!ui_ds(gs, UI_CUP, "cup_title", 128, 24, Z_MENU + 1))
            draw_header(gs, font, "CUP");
        {   /* nome + marca + picture da copa selecionada
             * (originais). Nome em escala 1,4 centrado em x320
             * (visivel 240x45, x200..440, acima da picture
             * y157) e marca em escala 1,4 centrada
             * em x105 (x81..129): conjunto recentrado. */
            char nm[24];
            snprintf(nm, sizeof(nm), "cup_name%d", st->cursor);
            ui_img(gs, UI_CUP, nm, 320, 126, 1.4f, Z_MENU + 2);
            snprintf(nm, sizeof(nm), "cup_mark%02d", st->cursor);
            ui_img(gs, UI_CUP, nm, 105, 126, 1.4f, Z_MENU + 2);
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
            int sr = st->config.mode == MENU_MODE_TIME_TRIAL ? 0
                     : st->save->stars[st->config.cc][i];
            /* Sem estrelas, nome centrado na celula (y+6); com
             * estrelas, nome em y+0 e estrelas em y+14. */
            text_c(gs, font, x + w / 2, y + (sr ? 0 : 6), 0.52f, c,
                   locked ? "???" : menu_cup_names[i]);
            if (sr)
                text_c(gs, font, x + w / 2, y + 13, 0.5f,
                       st->cursor == i
                           ? COL(0xC8, 0x20, 0x20, 0x80)
                           : COL(0xFF, 0xE8, 0x60, 0x80),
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
            /* Fase 19: azul escuro sobre as barras ciano do
             * painel (branco sumia no ciano -- render fase 19). */
            text(gs, font, lx, ly, 0.58f,
                 COL(0x10, 0x20, 0x70, 0x80), buf);
        }
        /* Trofeu/estrelas da copa selecionada abaixo da
         * picture (que termina y342), acima do rodape. */
        {
            int tr = st->config.mode == MENU_MODE_TIME_TRIAL ? 0
                     : st->save->trophy[st->config.cc][cup];
            int sr = st->config.mode == MENU_MODE_TIME_TRIAL ? 0
                     : st->save->stars[st->config.cc][cup];
            if (tr || sr) {
                snprintf(buf, sizeof(buf), "%s %s", trophy_name[tr],
                         sr == 3 ? "***" : sr == 2 ? "**" :
                         sr == 1 ? "*" : "");
                text_c(gs, font, 500, 356, 0.55f,
                       COL(0xFF, 0xE8, 0x60, 0x80), buf);
            }
        }
        draw_footer(gs, font, "Circle: confirm   Cross: back",
                    audio_diag);
        break;
    }

    case MENU_ST_TRACK: {
        /* Phase 19: name + marca originais of the cup (before
         * header inventado with text). */
        {
            char nm[24];
            snprintf(nm, sizeof(nm), "cup_name%d", st->config.cup);
            if (!ui_img(gs, UI_CUP, nm, 340, 54, 1.4f, Z_MENU + 1))
                draw_header(gs, font, menu_cup_names[st->config.cup]);
            snprintf(nm, sizeof(nm), "cup_mark%02d", st->config.cup);
            ui_img(gs, UI_CUP, nm, 110, 54, 1.2f, Z_MENU + 1);
        }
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
                   bmg_name(0x73, "Total time"));
            fmt_time(tb, sizeof(tb), st->save->best_total_ms[t]);
            text(gs, font, tx, ty, 0.62f,
                 COL(0xFF, 0xFF, 0xFF, 0x80), tb);
            if (!bnll_pos("select_cup_course_ta_m", 4, &lx, &ly))
                menu_bnll_map(128, 165, &lx, &ly);
            if (!bnll_pos("select_cup_course_ta_m", 5, &tx, &ty))
                menu_bnll_map(168, 177, &tx, &ty);
            text_c(gs, font, lx, ly, 0.55f,
                   COL(0xFF, 0xE8, 0x60, 0x80),
                   bmg_name(0x74, "Best lap"));
            fmt_time(tb, sizeof(tb), st->save->best_lap_ms[t]);
            text(gs, font, tx, ty, 0.62f,
                 COL(0xFF, 0xFF, 0xFF, 0x80), tb);
            /* Rodape deslocado p/ esquerda: o tempo da volta
             * BNLL fica em (404,395) e colidiria com o hint
             * centralizado em y=398. */
            text_c(gs, font, 180, 398, 0.52f,
                   COL(0xFF, 0xFF, 0xFF, 0x80),
                   "Circle: start   Cross: back");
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
            snprintf(buf, sizeof(buf), "Record: %s", tb);
            text_c(gs, font, 320, 372, 0.55f,
                   COL(0xFF, 0xE8, 0x60, 0x80), buf);
            draw_footer(gs, font, "Circle: start   Cross: back",
                        audio_diag);
        }
        break;
    }

    case MENU_ST_BATTLE: {
        /* Fase 19: sem a faixa de foto battle_stage_bg atras
         * dos itens e botoes de tipo em escala 1,0
         * (menu_battle_kind_rect; antes 553 px cada, cortados
         * nas bordas e sobre o rodape). Titulo = botao BATTLE
         * original em escala 1,5. */
        if (!ui_ds(gs, UI_SELECT2, "battle_m00", 128, 24,
                   Z_MENU + 1))
            draw_header(gs, font, "BATTLE ARENA");
        for (int i = 0; i < MENU_BATTLE_ARENAS; i++) {
            float x, y, w, h;
            menu_battle_item_rect(i, &x, &y, &w, &h);
            draw_item_rect(gs, font, st, x, y, w, h,
                           menu_battle_names[i],
                           st->cursor == i, 0);
        }
        {
            float x, y, w, h;
            menu_battle_kind_rect(0, &x, &y, &w, &h);
            if (!ui_img(gs, UI_MENU,
                        st->config.battle_kind ? "btn_balloon_off"
                                               : "btn_balloon_on",
                        x + w * 0.5f, y + h * 0.5f, 1.0f,
                        Z_MENU + 1))
                draw_item_rect(gs, font, st, x, y, w, h,
                               "Balloon Battle",
                               !st->config.battle_kind, 0);
            menu_battle_kind_rect(1, &x, &y, &w, &h);
            if (!ui_img(gs, UI_MENU,
                        st->config.battle_kind ? "btn_shine_on"
                                               : "btn_shine_off",
                        x + w * 0.5f, y + h * 0.5f, 1.0f,
                        Z_MENU + 1))
                draw_item_rect(gs, font, st, x, y, w, h,
                               "Shine Runners",
                               st->config.battle_kind, 0);
        }
        text_c(gs, font, 320, 330, 0.55f, COL(0xFF, 0xE8, 0x60, 0x80),
               st->config.battle_kind
                   ? "SHINE RUNNERS (L1/R1 switch)"
                   : "BALLOON BATTLE (L1/R1 switch)");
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
               "Circle: start   Cross: back");
        if (audio_diag && audio_diag[0])
            text_c(gs, font, 470, 416, 0.44f,
                   COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        break;
    }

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
         * n/9 fica pequena sob "Level N" (ajuda, fora da
         * posicao da nota). */
        static const int grade_x[7] = {61,145,229,61,145,229,145};
        static const int grade_y[7] = {38,38,38,89,89,89,141};
        static const int num_x[8] = {44,128,212,44,212,44,128,212};
        static const int num_y[8] = {20,20,20,72,72,124,124,124};
        static const int rank_x[9] = {64,148,230,64,230,64,148,230,148};
        static const int rank_y[9] = {39,39,39,91,91,143,143,143,91};
        if (st->mission_step == 0) {
            if (!ui_ds(gs, UI_SELECT2, "mission_lv_m", 0, 0, Z_MENU))
                draw_header(gs, font, "MISSIONS");
            for (int lvl = 0; lvl < MENU_MISSION_LEVELS; lvl++) {
                float x, y, w, h, gx, gy;
                menu_mission_level_rect(lvl, &x, &y, &w, &h);
                int lvl_locked =
                    !menu_mission_level_unlocked(st->save, lvl);
                rect(gs, x, y, x + w, y + h, Z_MENU,
                     lvl_locked ? COL(0x58, 0x60, 0x78, 0x80)
                                : COL(0xFF, 0xFF, 0xFF, 0x80));
                if (st->cursor == lvl)
                    frame(gs, x - 3, y - 3, x + w + 3, y + h + 3,
                          Z_MENU + 1, COL(0xFF, 0xC8, 0x20, 0x80));
                snprintf(buf, sizeof(buf), "Level %d", lvl + 1);
                text_c(gs, font, x + w / 2, y + 12, 0.62f,
                       lvl_locked ? COL(0xD8, 0xDC, 0xE8, 0x80)
                                  : COL(0x20, 0x20, 0x60, 0x80),
                       buf);
                int done = 0;
                for (int m = 0; m < MENU_MISSIONS_PER_LEVEL; m++)
                    if (st->save->mission_rank[lvl * 9 + m]) done++;
                if (lvl_locked)
                    snprintf(buf, sizeof(buf), "(locked)");
                else
                    snprintf(buf, sizeof(buf), "%d/9", done);
                /* Frente 23b (rebase): escala 0,5/y+31 do "n/9"
                 * (frente 23) vale tambem p/ "(locked)" da
                 * frente 25 -- celula de 132px, texto cabe. */
                text_c(gs, font, x + w / 2, y + 31, 0.5f,
                       lvl_locked ? COL(0xD8, 0xDC, 0xE8, 0x80)
                                  : COL(0xC8, 0x90, 0x00, 0x80),
                       buf);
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
                        "Circle: choose level   Cross: back",
                        audio_diag);
        } else {
            if (!ui_ds(gs, UI_SELECT2, "mission_ms_m", 0, 0, Z_MENU))
                draw_header(gs, font, "MISSIONS");
            snprintf(buf, sizeof(buf), "Level %d",
                     st->mission_level + 1);
            text_c(gs, font, 320, 104, 0.55f,
                   COL(0xFF, 0xE8, 0x60, 0x80), buf);
            for (int m = 0; m < MENU_MISSIONS_PER_LEVEL; m++) {
                float x, y, w, h, nx, ny;
                menu_mission_rect(m, &x, &y, &w, &h);
                int m_locked = !menu_mission_unlocked(
                    st->save, st->mission_level, m);
                rect(gs, x, y, x + w, y + h, Z_MENU,
                     m_locked ? COL(0x58, 0x60, 0x78, 0x80)
                     : m == 8 ? COL(0xC8, 0x20, 0x20, 0x80)
                              : COL(0xFF, 0xFF, 0xFF, 0x80));
                if (st->cursor == m)
                    frame(gs, x - 3, y - 3, x + w + 3, y + h + 3,
                          Z_MENU + 1, COL(0xFF, 0xC8, 0x20, 0x80));
                if (m == 8) {
                    text_c(gs, font, x + w / 2, y + 12, 0.55f,
                           COL(0xFF, 0xFF, 0xFF, 0x80),
                           m_locked ? "BOSS ?" : "BOSS");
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
                        "Circle: start   Cross: levels", audio_diag);
        }
        break;
    }

    case MENU_ST_RESULTS: {
        static const char *pos_name[8] = {"1st","2nd","3rd","4th",
                                          "5th","6th","7th","8th"};
        static const char *trophy_name[4] = {"", "Bronze Trophy",
                                             "Silver Trophy",
                                             "Gold Trophy"};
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
            draw_header(gs, font, "RESULTS");
        } else if (!ui_ds(gs, UI_RESULT,
                   st->result_trophy || st->result_mission_grade
                       ? "congrats" : "try_trophy",
                   128, 24, Z_MENU + 1))
            draw_header(gs, font, "RESULTS");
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
        } else if (st->result_trophy) {
            /* Fase 19: abaixo do CONGRATULATIONS (antes sobre
             * a base do sprite). Frente 12: grade da copa ao
             * lado do trofeu, como a nota pos-cerimonia. */
            if (st->result_info.kind == MENU_RESULT_GP &&
                st->result_info.grade >= 0 &&
                menu_mission_grade_label(st->result_info.grade))
                snprintf(buf, sizeof(buf), "%s  -  Grade %s",
                         trophy_name[st->result_trophy],
                         menu_mission_grade_label(
                             st->result_info.grade));
            else
                snprintf(buf, sizeof(buf), "%s",
                         trophy_name[st->result_trophy]);
            text_c(gs, font, 320, 88, 0.62f, COL(0xFF, 0xE8, 0x60, 0x80),
                   buf);
        } else if (st->result_info.kind != MENU_RESULT_GENERIC) {
            /* Frente 12: contexto da pontuacao (a lista abaixo
             * e a classificacao acumulada, nao so a corrida). */
            const MenuResultInfo *ri = &st->result_info;
            if (ri->kind == MENU_RESULT_GP)
                snprintf(buf, sizeof(buf), "%s",
                         ri->series_done
                             ? "Final cup standings"
                             : "Cup standings");
            else if (ri->kind == MENU_RESULT_VS) {
                if (ri->series_done)
                    snprintf(buf, sizeof(buf),
                             "Final series standings");
                else if (ri->race_total > 0)
                    snprintf(buf, sizeof(buf),
                             "VS series - race %d of %d",
                             ri->race_index, ri->race_total);
                else
                    snprintf(buf, sizeof(buf),
                             "VS series - race %d", ri->race_index);
            } else
                snprintf(buf, sizeof(buf), "%s",
                         ri->battle_kind ? "Shine Runners"
                                         : "Balloon Battle");
            if (ri->kind == MENU_RESULT_GP && ri->series_done &&
                ri->grade >= 0 &&
                menu_mission_grade_label(ri->grade))
                snprintf(buf, sizeof(buf),
                         "Final cup standings  -  Grade %s",
                         menu_mission_grade_label(ri->grade));
            text_c(gs, font, 320, 88, 0.58f,
                   COL(0xFF, 0xE8, 0x60, 0x80), buf);
        }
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
            else if ((st->result_info.kind == MENU_RESULT_GP ||
                      st->result_info.kind == MENU_RESULT_VS) &&
                     st->results[i].race_position >= 1 &&
                     st->results[i].race_position <= 8) {
                /* Frente 12: posicao acumulada, nome, chegada
                 * nesta corrida, pontos ganhos nela e total
                 * (ex.: "1st Mario (2nd) +8 = 18 pts"). No Win
                 * Count o total exibido e o de vitorias, como
                 * a tela goal original. Sem tempo: no original
                 * ele fica na outra tela e aqui nao cabia. */
                if (st->result_info.show_wins)
                    snprintf(buf, sizeof(buf),
                             "%s  %-12s (%s) +%d  %d wins",
                             pos_name[i],
                             menu_chars[st->results[i].character].name,
                             pos_name[st->results[i].race_position - 1],
                             st->results[i].race_points,
                             st->results[i].wins);
                else
                    snprintf(buf, sizeof(buf),
                             "%s  %-12s (%s) +%d = %d pts",
                             pos_name[i],
                             menu_chars[st->results[i].character].name,
                             pos_name[st->results[i].race_position - 1],
                             st->results[i].race_points,
                             st->results[i].points);
            } else if (st->result_info.kind == MENU_RESULT_BATTLE) {
                /* Battle nao tem pontos de corrida no original:
                 * Balloon = baloes (+reserva) e estouros;
                 * Shine = Shines com o kart (frente 27). */
                if (st->result_info.battle_kind)
                    snprintf(buf, sizeof(buf), "%s  %-12s %d Shines%s",
                             pos_name[i],
                             menu_chars[st->results[i].character].name,
                             st->results[i].points,
                             st->results[i].race_position
                                 ? "" : "  eliminated");
                else
                    snprintf(buf, sizeof(buf),
                             "%s  %-12s %d balloons (+%d)  %d pops%s",
                             pos_name[i],
                             menu_chars[st->results[i].character].name,
                             st->results[i].points,
                             st->results[i].race_points,
                             st->results[i].wins,
                             st->results[i].race_position
                                 ? "" : "  eliminated");
            } else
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
        if (st->result_info.kind == MENU_RESULT_VS &&
            st->result_info.teams) {
            /* Total of the teams (team_points/team_wins do VS). */
            if (st->result_info.show_wins)
                snprintf(buf, sizeof(buf),
                         "Teams:  Team 1: %d wins  x  Team 2: %d wins",
                         st->result_info.team_wins[0],
                         st->result_info.team_wins[1]);
            else
                snprintf(buf, sizeof(buf),
                         "Teams:  Team 1: %d pts  x  Team 2: %d pts",
                         st->result_info.team_points[0],
                         st->result_info.team_points[1]);
            text_c(gs, font, 320,
                   112 + st->result_count * 30.0f + 6, 0.58f,
                   COL(0xFF, 0xE8, 0x60, 0x80), buf);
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
        /* Podio 2-1-3 embaixo, so com poucos pilotos: com 8
         * linhas (GP/VS) ele caia sobre as ultimas posicoes
         * (fase 19). A cerimonia 3D e' a tela de podio real. */
        static const int podium_order[3] = {1, 0, 2};
        static const float podium_h[3] = {44, 66, 30};
        for (int i = 0; i < 3 && st->result_count <= 4 &&
                        podium_order[i] < st->result_count;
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
                   COL(0xFF, 0xFF, 0xFF, 0x80), "X: continue");
            if (audio_diag && audio_diag[0])
                text_c(gs, font, 470, 416, 0.44f,
                       COL(0xB8, 0xE8, 0xB8, 0x80), audio_diag);
        } else
            draw_footer(gs, font, "X: continue", audio_diag);
        break;
    }

    case MENU_ST_RECORDS: {
        /* Fase 19: so o titulo RECORDS original, recortado por
         * scissor (o record_top_m inteiro e' a arte da tela de
         * cima com faixas coloridas; as linhas BNLL da tela de
         * baixo caiam sobre o titulo e as faixas, ilegíveis --
         * render fase 19). 4 pistas/pagina como o original,
         * em paineis (menu_record_row_rect). */
        gsKit_set_scissor(gs, GS_SETREG_SCISSOR(0, MKDS_SCREEN_W,
                                                0, 108));
        int title_ok = ui_ds(gs, UI_RECORD, "record_top_m",
                             0, 0, Z_MENU);
        gsKit_set_scissor(gs, GS_SCISSOR_RESET);
        if (!title_ok)
            draw_header(gs, font, "RECORDS - TIME TRIALS");
        for (int i = 0; i < MENU_RECORDS_PER_PAGE; i++) {
            int t = st->records_page * MENU_RECORDS_PER_PAGE + i;
            float x, y, w, h;
            menu_record_row_rect(i, &x, &y, &w, &h);
            rect(gs, x, y, x + w, y + h, Z_MENU,
                 COL(0x18, 0x30, 0xA8, 0x80));
            frame(gs, x, y, x + w, y + h, Z_MENU,
                  COL(0xFF, 0xFF, 0xFF, 0x80));
            char tot[16], lap[16];
            fmt_time(tot, sizeof(tot), st->save->best_total_ms[t]);
            fmt_time(lap, sizeof(lap), st->save->best_lap_ms[t]);
            text(gs, font, x + 20, y + 6, 0.62f,
                 COL(0xFF, 0xFF, 0xFF, 0x80), menu_track_names[t]);
            snprintf(buf, sizeof(buf), "Total %s   Lap %s",
                     tot, lap);
            text(gs, font, x + 20, y + 29, 0.55f,
                 COL(0xB8, 0xE8, 0xFF, 0x80), buf);
            if (st->save->tt_char[t] < MENU_CHARS)
                text(gs, font, x + w - 130, y + 16, 0.5f,
                     COL(0xFF, 0xE8, 0x60, 0x80),
                     menu_chars[st->save->tt_char[t]].name);
        }
        snprintf(buf, sizeof(buf), "Page %d/%d (L1/R1)",
                 st->records_page + 1, menu_records_pages());
        text_c(gs, font, 320, 372, 0.52f,
               COL(0xFF, 0xE8, 0x60, 0x80), buf);
        draw_footer(gs, font, "Cross: back", audio_diag);
        break;
    }

    case MENU_ST_OPTIONS: {
        static const char *items[4] = {
            "Music", "Sound effects", "Minimap", "Rumble"
        };
        /* Frente 15: vista inicial do minimapa (SELECT troca
         * na corrida). Save legado 2 (oculto) mostra cabecinhas. */
        static const char *map_name[2] = {"Heads", "Outline"};
        if (!ui_ds(gs, UI_OPTION, "option_top_m", 0, 0, Z_MENU))
            draw_header(gs, font, "OPTIONS");
        for (int i = 0; i < 4; i++) {
            draw_item_rect(gs, font, st, 100, 112 + i * 54.0f,
                           440, 44, items[i], st->cursor == i, 0);
            if (i <= 1)
                snprintf(buf, sizeof(buf), "< %d >", st->save->options[i]);
            else if (i == 2)
                snprintf(buf, sizeof(buf), "< %s >",
                         map_name[st->save->options[2] == 1]);
            else
                snprintf(buf, sizeof(buf), "< %s >",
                         st->save->options[3] ? "On" : "Off");
            /* Phase 19: value dark no item selected
             * (yellow about yellow sumia). */
            text(gs, font, 526.0f - text_w(0.62f, buf),
                 124 + i * 54.0f, 0.62f,
                 st->cursor == i ? COL(0x20, 0x20, 0x60, 0x80)
                                 : COL(0xFF, 0xE8, 0x60, 0x80), buf);
        }
        draw_footer(gs, font,
                    "Left/Right: adjust   Triangle: save & back",
                    audio_diag);
        break;
    }

    case MENU_ST_EMBLEM: {
        /* Fase 19: emblem_tool e' o fundo da tela de baixo do
         * editor original (256x188); desenhado aqui cobria a
         * paleta/preview e o rodape. Cabecalho simples. */
        draw_header(gs, font, "EMBLEM EDITOR");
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
        /* Paleta 16 colors (2 colunas) + color atual. */
        text(gs, font, 392, 88, 0.55f, COL(0xFF, 0xFF, 0xFF, 0x80),
             "Color (L1/R1)");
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
        /* Preview 1:1 ampliada 2x. */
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
                    "X paint  Square erase  SELECT clear  START save",
                    audio_diag);
        break;
    }
    }
}
