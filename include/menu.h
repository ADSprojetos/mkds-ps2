/* menu.h - menus estilo Mario Kart DS (tela unica 4:3, DualShock 2).
 *
 * Maquina de estados completa sem online:
 *   TITULO -> PRINCIPAL -> MODO -> CILINDRADA -> PERSONAGEM -> KART
 *          -> COPA -> (PISTA p/ VS/TT) -> MENU_ACTION_START_RACE
 *   MODO=VS -> REGRAS DO VS (motor/CPU/lista/regra/equipes, fase 7)
 *          -> PERSONAGEM -> KART -> COPA -> PISTA (inicial)
 *   PRINCIPAL -> RECORDES / OPCOES / EMBLEMA (editor 32x32)
 *   RESULTADOS/PODIO via menu_show_results() apos a corrida.
 *
 * Integracao no main.c (ver relatorio da frente menus+save):
 *   static MenuState menu;  menu_init(&menu, &save);
 *   a cada frame no menu:
 *     MenuAction a = menu_update_ex(&menu, pad.pressed, pad.buttons,
 *                                   pad.lx, pad.ly);
 *     if (a == MENU_ACTION_START_RACE) largar com menu.config;
 *     if (a == MENU_ACTION_SAVE)       save_mc_store(&save);
 *     [opcional: desenhar preview 3D do personagem/kart]
 *     menu_draw(gs, font, &menu, audio_diag);
 *   menu_update() sem "held" existe p/ compatibilidade, mas sem os
 *   botoes segurados nao ha repeticao do D-Pad nem pintura continua
 *   no emblema: prefira menu_update_ex().
 *
 * Preview 3D: nas telas PERSONAGEM e KART o retangulo
 * MENU_PREVIEW_* fica TRANSPARENTE (menu_draw so desenha a moldura).
 * O main desenha o modelo 3D ANTES de menu_draw, projetado p/ cair
 * nesse retangulo; o resto do fundo e opaco.
 *
 * Logica pura (sem GS/libpad): roda no host test. Os botoes usam os
 * mesmos valores do libpad (PAD_*), com prefixo MENU_BTN_ p/ nao
 * depender de <libpad.h>. */
#ifndef MKDS_MENU_H
#define MKDS_MENU_H

#include "mkds_ps2.h"

/* ---- Botoes (valores identicos aos PAD_* do libpad) ---- */
#define MENU_BTN_SELECT   0x0001
#define MENU_BTN_START    0x0008
#define MENU_BTN_UP       0x0010
#define MENU_BTN_RIGHT    0x0020
#define MENU_BTN_DOWN     0x0040
#define MENU_BTN_LEFT     0x0080
#define MENU_BTN_L2       0x0100
#define MENU_BTN_R2       0x0200
#define MENU_BTN_L1       0x0400
#define MENU_BTN_R1       0x0800
#define MENU_BTN_TRIANGLE 0x1000
#define MENU_BTN_CIRCLE   0x2000
#define MENU_BTN_CROSS    0x4000
#define MENU_BTN_SQUARE   0x8000

/* ---- Dados do jogo (nomes reais do MKDS) ---- */
#define MENU_CUPS        8
#define MENU_TRACKS      32   /* 8 copas x 4 pistas */
#define MENU_CHARS       12
#define MENU_KARTS_PER_CHAR 3
#define MENU_KARTS       36
#define MENU_BATTLE_ARENAS 6
#define MENU_MISSION_LEVELS 7
#define MENU_MISSIONS_PER_LEVEL 9  /* 8 missoes + chefe */
#define MENU_STAT_COUNT  6    /* vel, acel, peso, manuseio, drift, itens */

/* Atributos 0..100 (escala x10 das notas 0..10 do jogo; valores
 * aproximados de tabela publica, NAO extraidos da ROM - a fisica
 * real continua vindo do kartphysicalparam via conversor). */
typedef struct {
    const char *name;
    u8 stats[MENU_STAT_COUNT];
    u8 weight_class;          /* 0 leve, 1 medio, 2 pesado */
} MenuCharInfo;

typedef struct {
    const char *name;
    u8 owner;                 /* personagem dono (0..11) */
    u8 stats[MENU_STAT_COUNT];
} MenuKartInfo;

extern const char *const menu_cup_names[MENU_CUPS];
extern const char *const menu_track_names[MENU_TRACKS]; /* copa*4+i */
extern const char *const menu_battle_names[MENU_BATTLE_ARENAS];
extern const MenuCharInfo menu_chars[MENU_CHARS];
extern const MenuKartInfo menu_karts[MENU_KARTS]; /* char*3+slot */
extern const char *const menu_stat_names[MENU_STAT_COUNT];
/* Rotulo original do stat i (BMG kart_select 0..5 da ROM via
 * font.mk2f; fallback menu_stat_names sem asset), NULL fora
 * de 0..5. Fase 14 frente B: antes era texto pt-BR proprio. */
const char *menu_stat_label(int i);
/* Paleta do emblema: 16 cores RGB (indice 0 = transparente/fundo). */
extern const u8 menu_emblem_palette[16][3];

/* ---- Estados e acoes ---- */
typedef enum {
    MENU_ST_TITLE = 0,  /* logo + "pressione START" */
    MENU_ST_MAIN,       /* Single Player / Recordes / Opcoes / Emblema */
    MENU_ST_MODE,       /* GP / Time Trials / VS / Battle / Mission */
    MENU_ST_CC,         /* 50 / 100 / 150 / Mirror */
    MENU_ST_CHARACTER,  /* grade 4x3, 12 personagens */
    MENU_ST_KART,       /* 3 karts do personagem */
    MENU_ST_CUP,        /* 8 copas (4 Nitro + 4 Retro) */
    MENU_ST_TRACK,      /* 4 pistas da copa (VS/TT) */
    MENU_ST_BATTLE,     /* 6 arenas de batalha */
    MENU_ST_MISSION,    /* fase 1..7 x missao 1..9 */
    MENU_ST_RESULTS,    /* posicoes/pontos/podio */
    MENU_ST_EMBLEM,     /* editor 32x32 */
    MENU_ST_RECORDS,    /* melhores tempos TT por pista */
    MENU_ST_OPTIONS,
    MENU_ST_VS_RULES    /* regras do VS (fase 7; no fim p/ nao
                           deslocar os valores existentes) */
} MenuScreen;

/* Modos: mesmos valores de MkdsMode (mkds_ps2.h) p/ os 5 jogaveis. */
typedef enum {
    MENU_MODE_GRAND_PRIX = 0,
    MENU_MODE_TIME_TRIAL,
    MENU_MODE_VS,
    MENU_MODE_BATTLE,
    MENU_MODE_MISSION
} MenuMode;

typedef enum {
    MENU_ACTION_NONE = 0,
    MENU_ACTION_START_RACE, /* menu.config preenchido */
    MENU_ACTION_SAVE,       /* emblema/opcoes mudaram: gravar save */
    MENU_ACTION_DENIED      /* item bloqueado (p/ som de erro) */
} MenuAction;

/* Regras do VS (fase 7 frente B): valores IDENTICOS aos F6_VS_*
 * de fase6.h, p/ o main copiar 1:1 sem tabela de conversao. */
typedef enum { MENU_VS_CPU_NONE = 0, MENU_VS_CPU_EASY,
               MENU_VS_CPU_NORMAL, MENU_VS_CPU_HARD } MenuVsCpu;
typedef enum { MENU_VS_LIST_ORDERED = 0, MENU_VS_LIST_SHUFFLED,
               MENU_VS_LIST_SINGLE } MenuVsTrackList;
typedef enum { MENU_VS_RULE_WIN = 0, MENU_VS_RULE_RACE,
               MENU_VS_RULE_FREE } MenuVsRule;
typedef enum { MENU_VS_TEAMS_OFF = 0, MENU_VS_TEAMS_ON,
               MENU_VS_TEAMS_CHOOSE } MenuVsTeams;

/* Configuracao da corrida pedida (valida em START_RACE). */
typedef struct {
    int mode;       /* MenuMode */
    int cc;         /* MKDS_CC_* (TT/Mission: MKDS_CC_150) */
    int cc_value;   /* 50/100/150; Mirror = 150 + mirror=1 */
    int mirror;
    int character;  /* 0..11 */
    int kart;       /* 0..35 (character*3+slot) */
    int cup;        /* 0..7; Battle: -1; Mission: fase 0..6 */
    int track;      /* 0..31; Battle: arena 0..5; Mission: 0..8 */
    int battle_kind;/* 0=Balloon 1=Shine Runners (L1/R1 na arena) */
    /* VS (so mode==MENU_MODE_VS; defaults = serie antiga do main:
     * Normal/ordenada/Race Count 4/sem equipes). CONSUMO NO MAIN
     * (substituir os valores fixos do bloco MENU_MODE_VS):
     *   rules.cc = cfg.cc_value;  rules.mirror = cfg.mirror;
     *   rules.cpu = cfg.vs_cpu;
     *   rules.track_list = cfg.vs_track_list;
     *   rules.rule = cfg.vs_rule;
     *   rules.rule_count = cfg.vs_rule_count;
     *   rules.teams = cfg.vs_teams;
     *   rules.start_track = cfg.track;
     *   rules.player_team = cfg.vs_player_team;
     *   vs_active = f6_vs_init(&vs, &rules, seed) == 0;
     * Sem isso a tela existe mas a serie ignora a escolha. */
    int vs_cpu;         /* MenuVsCpu (== F6VsCpu) */
    int vs_track_list;  /* MenuVsTrackList (== F6VsTrackList) */
    int vs_rule;        /* MenuVsRule (== F6VsRule) */
    int vs_rule_count;  /* Win 1..10, Race 1..32, Free 0 */
    int vs_teams;       /* MenuVsTeams (== F6VsTeams) */
    int vs_player_team; /* 0/1 (vs_teams==MENU_VS_TEAMS_CHOOSE) */
} MenuRaceConfig;

typedef struct {
    int character;      /* 0..11 */
    int points;         /* pontos acumulados (GP) ou da corrida */
    u32 total_ms;       /* tempo total, 0 = nao terminou */
} MenuResultEntry;

typedef struct {
    MenuScreen screen;
    MenuRaceConfig config;    /* selecao corrente / pedido de corrida */
    MkdsSave *save;           /* emprestado do main (nao liberar) */
    int cursor;               /* item selecionado na tela atual */
    int frame;                /* contador p/ piscar/pulsar */
    /* Emblema (copia de trabalho; so vai p/ save ao salvar): */
    int emb_x, emb_y;         /* cursor 0..31 */
    int emb_color;            /* 0..15 */
    u8  emb_pixels[32 * 32];  /* 1 byte/pixel na edicao */
    /* Resultados: */
    MenuResultEntry results[8];
    int result_count;
    int result_player;        /* indice do jogador em results[] */
    int result_trophy;        /* 0..3 (0 = sem trofeu) */
    int result_mission_grade; /* fase 12: 0 = resultado comum;
                                 2..7 = nota da missao (C..3*) */
    int result_mission_score; /* score da missao (se has_score) */
    int result_mission_has_score; /* 0 no caminho de compat. */
    /* Fase 13: animacao do resultado (slide/piscar originais).
     * result_start_frame = st->frame ao mostrar; a idade do
     * resultado e' st->frame - result_start_frame. */
    int result_start_frame;
    int result_mission_prev_grade; /* nota salva anterior 2..7,
                                      0 = sem recorde (sem piscar,
                                      como o original) */
    int result_tt;            /* 1 = resultado de Time Trial */
    int result_tt_new_total;  /* tempo total e' novo recorde */
    int result_tt_new_lap;    /* melhor volta e' novo recorde */
    u32 result_tt_best_lap_ms; /* melhor volta (0 = nao mostrar) */
    /* Interno: pilha de volta, repeticao de direcao, save dummy. */
    MenuScreen stack[10];
    int stack_depth;
    int rep_dir, rep_timer;   /* repeticao D-Pad/analogico */
    int records_page;         /* 0..7 (4 pistas por pagina) */
    int mission_step;         /* fase 11: 0=escolhe fase (LVsel),
                                 1=escolhe missao (MSsel), como o
                                 fluxo original em 2 telas */
    int mission_level;        /* fase 0..6 escolhida no passo 0 */
    int vs_win_count;         /* 1..10 (guardado separado, como o
                                 mWinCount original) */
    int vs_race_count;        /* 1..32 (mRaceCount original) */
    MkdsSave dummy_save;      /* usado se save==NULL no init */
} MenuState;

/* Area reservada ao preview 3D (PERSONAGEM/KART), dentro da area
 * segura CRT. menu_draw nao pinta dentro dela (so a moldura). */
#define MENU_PREVIEW_X 372.0f
#define MENU_PREVIEW_Y 96.0f
#define MENU_PREVIEW_W 228.0f
#define MENU_PREVIEW_H 216.0f

/* save pode ser NULL (usa defaults internos; nada persiste). */
void menu_init(MenuState *st, MkdsSave *save);
/* Volta p/ tela de titulo mantendo selecoes (ex.: apos corrida). */
void menu_reset_to_title(MenuState *st);
/* Um frame de logica. pressed = borda (pad.pressed), held = botoes
 * segurados (pad.buttons), lx/ly = analogico esquerdo -1..1. */
MenuAction menu_update_ex(MenuState *st, u16 pressed, u16 held,
                          float lx, float ly);
MenuAction menu_update(MenuState *st, u16 pressed, float lx, float ly);
/* Preenche e mostra RESULTADOS/PODIO (entries ja ordenadas 1o..8o). */
void menu_show_results(MenuState *st, const MenuResultEntry *entries,
                       int count, int player_idx, int trophy);
/* Resultado de missao (fase 12): mesma tela, mas com a nota
 * original (placa RANK + letra C/B/A em NFTR ou sprite de
 * 1/2/3 estrelas) e o score, sem trofeu de copa. grade 2..7
 * (f6_mission_grade), score = f6_mission_score. Integracao no
 * main: trocar o menu_show_results(..., stars) do bloco
 * MENU_MODE_MISSION por esta chamada com mission.grade/score
 * (grade 0 = missao falhou: mostra resultado comum). */
void menu_show_mission_result(MenuState *st,
                              const MenuResultEntry *entries,
                              int count, int player_idx,
                              int grade, int score);
/* Idem com a nota salva ANTERIOR (prev_grade 2..7, 0 = sem
 * recorde): se grade > prev_grade, a nota pisca como o original
 * (DrawRaceGoalMMissionRun). O main le prev_grade do save ANTES
 * de atualizar mission_rank. */
void menu_show_mission_result_ex(MenuState *st,
                                 const MenuResultEntry *entries,
                                 int count, int player_idx,
                                 int grade, int score,
                                 int prev_grade);
/* Resultado de Time Trial (fase 13): mesma tela, com cabecalho
 * NEW RECORD original e o piscar/ciclo de cor de novo recorde
 * (ver helpers abaixo). new_total/new_lap calculados pelo main
 * ANTES de atualizar best_total_ms/best_lap_ms (primeira vez
 * conta como recorde, como o slot vazio original). */
void menu_show_tt_result(MenuState *st,
                         const MenuResultEntry *entries,
                         int count, int player_idx,
                         int new_total, int new_lap,
                         u32 best_lap_ms);
/* Nota de missao (fase 12, logica pura/host test; mesma tabela
 * de f6_mission_grade_* em fase6.h, duplicada aqui p/ o menu
 * nao depender do link do fase6.c): grade 2..7 = C,B,A,1*,2*,3*
 * (score <0/0/50/70/90/100), save guarda grade-1 (1..6).
 * label: "C".."A"/"1*".."3*" (0/1 -> "E"/"D", inalcancaveis na
 * missao), NULL sem nota. sprite: imagem original do bundle
 * select2 (placa "RANK" p/ letra, RANK+estrelas p/ 5/6/7) da
 * tela de fase (level_screen=1, Mission_run_LVsel_s celulas
 * 14..17) ou da tela de missao (0, Mission_run_MSsel_s celulas
 * 5..8), NULL sem nota. level_grade: minimo original da fase
 * (GetMissionRunLVselMinRecordValue) sobre os 9 slots do save
 * da fase, 0 = nao mostrar. */
const char *menu_mission_grade_label(int grade);
const char *menu_mission_grade_sprite(int level_screen, int grade);
int menu_mission_grade_from_save(int slot);
int menu_mission_level_grade(const MkdsSave *save, int level);
/* Fase 13, resultado original (decompilacao race_goal_m.c /
 * race_goal_times.c / race_new_record_ta.c; logica pura):
 * - result_sprite: imagem goal_mrNN (celula 7-grade de
 *   race_goal_mr_m, bundles hud/result), NULL fora de 0..7.
 * - slide_offset_ds: entrada da nota, InterpolateS16 cosseno
 *   de -128 a 0 em 20 frames (ancora DS x=128+offset, y=96;
 *   origem da celula (-120,56) -> repouso no canto DS (8,152)).
 * - grade_blink_visible: novo recorde de missao (grade >
 *   prev_grade, prev_grade != 0): a partir do frame 30, some
 *   4 frames a cada 12 ((frame-10)%12 >= 8) ate o frame 93;
 *   depois fica. Sem recorde anterior ou sem melhora, nao pisca.
 * - tt_new_record_visible: tempo da linha de novo recorde na
 *   tabela do TT (tela de baixo original): periodo 24 frames,
 *   visivel 16, some 8.
 * - tt_record_cycle_rgb: tempos de novo recorde na tela de
 *   cima do TT nao somem: ciclam a cor dos rotulos/digitos
 *   branco -> amarelo (255,198,0) -> vermelho (255,90,90) ->
 *   amarelo, 4 frames cada, periodo 16 (conjuntos de celulas
 *   +0/+13/+26 de race_goal_m). A tela de recordes do menu
 *   NAO pisca no original (record_*.c sem ciclo) - nao aplicar. */
const char *menu_mission_result_sprite(int grade);
int menu_mission_grade_slide_offset_ds(int frame);
int menu_mission_grade_blink_visible(int frame, int prev_grade,
                                     int grade);
int menu_tt_new_record_visible(int frame);
void menu_tt_record_cycle_rgb(int frame, int *r, int *g, int *b);
/* Desenha a tela atual. audio_diag pode ser NULL (linha de rodape,
 * mesmo padrao do hud_draw_menu). Chamar apos o preview 3D. */
void menu_draw(GSGLOBAL *gs, GSFONTM *font, const MenuState *st,
               const char *audio_diag);
/* Apos gsKit_vram_clear: bundles UI originais re-sobem lazy. */
void menu_ui_invalidate(void);
/* Fundo de carregamento fiel (fase 14 frente C): o xadrez azul
 * original (back_s do ui/menu.mk2u, mesmo bundle ja residente dos
 * menus -- sem upload duplicado). O DS nao tem tela de loading
 * propria: a transicao mantem o fundo xadrez. Retorna 1 se desenhou
 * o asset, 0 sem asset (chamador usa o xadrez procedural). */
int menu_draw_loading_bg(GSGLOBAL *gs);
/* Retangulo da arte do titulo (fase 15 frente E): proporcao de
 * exibicao 4:3 exata no framebuffer 640x448 (sx/sy=1,0714, ver
 * ui_assets.h), dentro da area segura (copyright/logo nao cortam
 * no overscan da CRT), faixa inferior de 32 px p/ o diagnostico
 * de audio. Em 640x448: x=34,3 y=16 w=571,4 h=400 (89,3% da tela
 * nos 2 eixos; antes 539x404 espremida com moldura azul solida).
 * O fundo xadrez (title_sub_bg) sangra ate as bordas atras. */
void menu_title_art_rect(float *x, float *y, float *w, float *h);

/* Helpers puros (host test / main): */
int menu_char_unlocked(const MenuState *st, int character);
int menu_cup_unlocked(const MenuState *st, int cup);
int menu_cc_unlocked(const MenuState *st, int cc);
int menu_kart_unlocked(const MenuState *st, int kart);
/* 1 se os campos vs_* (+cc_value/track) passam nas mesmas faixas
 * de f6_vs_rules_valid() (fase6.c). Nao valida desbloqueio. */
int menu_vs_rules_valid(const MenuRaceConfig *cfg);
/* Descricao pt-BR do modo (MENU_MODE_*), NULL fora da faixa.
 * Ajuda propria: a tela original single_play_select_mode nao
 * tem descricao (sem sprite, BMG ou BNLL - prova completa no
 * comentario de mode_desc em menu.c, fase 8 frente C). */
const char *menu_mode_description(int mode);
/* BNLL (fase 9 frente C): mapa px DS (256x192) -> tela unica
 * 640x448 com a mesma escala/origem de ui_draw_image_ds (escala
 * uniforme da area segura CRT, tela DS centralizada). Retorna 1
 * se o rotulo cai dentro da tela DS. E a base das provas de
 * colisao no host test (onde o BNLL cabe e onde nao cabe). */
int menu_bnll_map(int ds_x, int ds_y, float *sx, float *sy);
/* 1 se os retangulos (x,y,w,h) se sobrepoem (area > 0). */
int menu_rect_overlap(float ax, float ay, float aw, float ah,
                      float bx, float by, float bw, float bh);
/* Recordes: 4 pistas/pagina como o Record_T_att_s original
 * (4 tempos + 4 nomes por tela), 32 pistas = 8 paginas. */
#define MENU_RECORDS_PER_PAGE 4
int menu_records_pages(void);
/* BNLL fase 11 (redesenho fiel p/ tela unica): transformacao
 * afim de um painel DS (origem+escala uniformes, proporcoes e
 * ordem relativas do BNLL preservadas) p/ a tela 640x448.
 * Retorna 1 se (ds_x,ds_y) cai na tela DS 256x192. As telas de
 * kart/copa/pista usam o mapa literal menu_bnll_map() e movem
 * os demais elementos; missoes usam painel proporcional (o
 * fluxo fase->missao original nao cabe literal com titulo e
 * rodape da tela unica). Auditoria completa no menu.c. */
int menu_bnll_transform(int ds_x, int ds_y, float origin_x,
                        float origin_y, float scale,
                        float *sx, float *sy);
/* Retangulos dos itens redesenhados (fase 11), p/ o desenho e
 * p/ as provas de nao-colisao do host test usarem a MESMA
 * geometria. Retorna 0 se o indice nao existe. */
int menu_kart_item_rect(int i, float *x, float *y, float *w, float *h);
int menu_cup_item_rect(int i, float *x, float *y, float *w, float *h);
int menu_mission_level_rect(int i, float *x, float *y,
                            float *w, float *h);
int menu_mission_rect(int mission, float *x, float *y,
                      float *w, float *h);
/* Emblema: pixel da copia de trabalho / empacota p/ save (4bpp). */
int  menu_emblem_get(const MenuState *st, int x, int y);
void menu_emblem_set(MenuState *st, int x, int y, int color);
void menu_emblem_pack(const MenuState *st, u8 out[32 * 32 / 2]);
void menu_emblem_unpack(MenuState *st, const u8 in[32 * 32 / 2]);

#endif
