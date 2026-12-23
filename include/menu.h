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

/* ---- Buttons (values identicos to the PAD_* do libpad) ---- */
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

/* ---- Dados do game (names reais do MKDS) ---- */
#define MENU_CUPS        8
#define MENU_TRACKS      32   /* 8 cups x 4 tracks */
#define MENU_CHARS       12
#define MENU_KARTS_PER_CHAR 3
#define MENU_KARTS       36
#define MENU_BATTLE_ARENAS 6
#define MENU_MISSION_LEVELS 7
#define MENU_MISSIONS_PER_LEVEL 9  /* 8 missions + boss */
#define MENU_STAT_COUNT  6    /* vel, acel, weight, manuseio, drift, items */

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
    u8 owner;                 /* character dono (0..11) */
    u8 stats[MENU_STAT_COUNT];
} MenuKartInfo;

extern const char *const menu_cup_names[MENU_CUPS];
extern const char *const menu_track_names[MENU_TRACKS]; /* cup*4+i */
extern const char *const menu_battle_names[MENU_BATTLE_ARENAS];
extern const MenuCharInfo menu_chars[MENU_CHARS];
extern const MenuKartInfo menu_karts[MENU_KARTS]; /* char*3+slot */
extern const char *const menu_stat_names[MENU_STAT_COUNT];
/* Rotulo original do stat i (BMG kart_select 0..5 da ROM via
 * font.mk2f; fallback menu_stat_names sem asset), NULL fora
 * de 0..5. Fase 14 frente B: antes era texto pt-BR proprio. */
const char *menu_stat_label(int i);
/* Paleta do emblem: 16 colors RGB (index 0 = transparente/fundo). */
extern const u8 menu_emblem_palette[16][3];

/* ---- States e acoes ---- */
typedef enum {
    MENU_ST_TITLE = 0,  /* soon + "press START" */
    MENU_ST_MAIN,       /* Single Player / Records / Options / Emblem */
    MENU_ST_MODE,       /* GP / Time Trials / VS / Battle / Mission */
    MENU_ST_CC,         /* 50 / 100 / 150 / Mirror */
    MENU_ST_CHARACTER,  /* grade 4x3, 12 characters */
    MENU_ST_KART,       /* 3 karts do character */
    MENU_ST_CUP,        /* 8 cups (4 Nitro + 4 Retro) */
    MENU_ST_TRACK,      /* 4 tracks of the cup (VS/TT) */
    MENU_ST_BATTLE,     /* 6 arenas of batalha */
    MENU_ST_MISSION,    /* phase 1..7 x mission 1..9 */
    MENU_ST_RESULTS,    /* posicoes/pontos/podio */
    MENU_ST_EMBLEM,     /* editor 32x32 */
    MENU_ST_RECORDS,    /* melhores tempos TT by track */
    MENU_ST_OPTIONS,
    MENU_ST_VS_RULES    /* rules do VS (phase 7; no end p/ not
                           deslocar os values existentes) */
} MenuScreen;

/* Modes: mesmos values of MkdsMode (mkds_ps2.h) p/ os 5 jogaveis. */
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
    MENU_ACTION_DENIED      /* item locked (p/ sound of error) */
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

/* Configuration of the race pedida (valid in START_RACE). */
typedef struct {
    int mode;       /* MenuMode */
    int cc;         /* MKDS_CC_* (TT/Mission: MKDS_CC_150) */
    int cc_value;   /* 50/100/150; Mirror = 150 + mirror=1 */
    int mirror;
    int character;  /* 0..11 */
    int kart;       /* 0..35 (character*3+slot) */
    int cup;        /* 0..7; Battle: -1; Mission: phase 0..6 */
    int track;      /* 0..31; Battle: arena 0..5; Mission: 0..8 */
    int battle_kind;/* 0=Balloon 1=Shine Runners (L1/R1 in the arena) */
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
    int points;         /* total acumulado na copa/serie.
                           Battle: baloes inflados (Balloon) ou
                           Shines com o kart (Shine, frente 27) */
    u32 total_ms;       /* time total, 0 = not finished */
    /* Frente 12 (pontuacao): preenchidos pelo main; 0 = legado
     * (menu_show_results antigo) e a linha nao mostra o detalhe.
     * Battle: race_points = baloes de reserva, wins = baloes
     * estourados dos outros, race_position = 1 vivo / 0 eliminado
     * (so com result_kind = MENU_RESULT_BATTLE). */
    int race_points;    /* points ganhos IN THIS race (+N) */
    int race_position;  /* finish in this race 1..8 */
    int wins;           /* vitorias acumuladas in the series (VS) */
} MenuResultEntry;

/* Tipo do resultado (frente 12): muda so o texto das linhas e
 * do cabecalho; a navegacao (X/START) nao muda. */
typedef enum {
    MENU_RESULT_GENERIC = 0, /* legado/TT/missao: pos/nome/pts/tempo */
    MENU_RESULT_GP,          /* cup: pos. acumulada, +pts, total */
    MENU_RESULT_VS,          /* series VS: idem (+equipes/vitorias) */
    MENU_RESULT_BATTLE       /* baloes/Shine, without points of race */
} MenuResultKind;

typedef struct {
    int kind;            /* MenuResultKind */
    int race_index;      /* races already disputadas (1..) */
    int race_total;      /* total of the copa/serie, 0 = livre/sem end */
    int series_done;     /* copa/serie finished: standings final */
    int grade;           /* GP final: grade 0..7, -1 = not show */
    int teams;           /* VS with teams */
    int team_points[2];  /* total of each team */
    int team_wins[2];    /* vitorias of each team */
    int show_wins;       /* VS Win Count: line shows vitorias */
    int battle_kind;     /* 0 Balloon, 1 Shine Runners */
} MenuResultInfo;

typedef struct {
    MenuScreen screen;
    MenuRaceConfig config;    /* selection corrente / request of race */
    MkdsSave *save;           /* emprestado do main (not free) */
    int cursor;               /* item selected in the screen current */
    int frame;                /* counter p/ piscar/pulsar */
    /* Emblem (copy of work; only goes p/ save to the save): */
    int emb_x, emb_y;         /* cursor 0..31 */
    int emb_color;            /* 0..15 */
    u8  emb_pixels[32 * 32];  /* 1 byte/pixel in the edicao */
    /* Results: */
    MenuResultEntry results[8];
    int result_count;
    int result_player;        /* index do player in results[] */
    int result_trophy;        /* 0..3 (0 = without trophy) */
    int result_mission_grade; /* phase 12: 0 = result comum;
                                 2..7 = note of the mission (C..3*) */
    int result_mission_score; /* score of the mission (if has_score) */
    int result_mission_has_score; /* 0 no path of compat. */
    /* Fase 13: animacao do resultado (slide/piscar originais).
     * result_start_frame = st->frame ao mostrar; a idade do
     * resultado e' st->frame - result_start_frame. */
    int result_start_frame;
    int result_mission_prev_grade; /* nota salva anterior 2..7,
                                      0 = sem recorde (sem piscar,
                                      como o original) */
    MenuResultInfo result_info; /* front 12: GP/VS/Battle */
    int result_tt;            /* 1 = result of Time Trial */
    int result_tt_new_total;  /* time total e' new record */
    int result_tt_new_lap;    /* best lap e' new record */
    u32 result_tt_best_lap_ms; /* best lap (0 = not show) */
    /* Internal: pilha of lap, repeticao of direction, save dummy. */
    MenuScreen stack[10];
    int stack_depth;
    int rep_dir, rep_timer;   /* repeticao D-Pad/analogico */
    int records_page;         /* 0..7 (4 tracks by pagina) */
    int mission_step;         /* fase 11: 0=escolhe fase (LVsel),
                                 1=escolhe missao (MSsel), como o
                                 fluxo original em 2 telas */
    int mission_level;        /* phase 0..6 escolhida no step 0 */
    int vs_win_count;         /* 1..10 (guardado separado, as o
                                 mWinCount original) */
    int vs_race_count;        /* 1..32 (mRaceCount original) */
    MkdsSave dummy_save;      /* used if save==NULL no init */
} MenuState;

/* Area reservada ao preview 3D (PERSONAGEM/KART), dentro da area
 * segura CRT. menu_draw nao pinta dentro dela (so a moldura). */
#define MENU_PREVIEW_X 372.0f
#define MENU_PREVIEW_Y 96.0f
#define MENU_PREVIEW_W 228.0f
#define MENU_PREVIEW_H 216.0f

/* save can ser NULL (uses defaults internos; nothing persiste). */
void menu_init(MenuState *st, MkdsSave *save);
/* Lap p/ screen of title mantendo selecoes (ex.: after race). */
void menu_reset_to_title(MenuState *st);
/* Um frame de logica. pressed = borda (pad.pressed), held = botoes
 * segurados (pad.buttons), lx/ly = analogico esquerdo -1..1. */
MenuAction menu_update_ex(MenuState *st, u16 pressed, u16 held,
                          float lx, float ly);
MenuAction menu_update(MenuState *st, u16 pressed, float lx, float ly);
/* Preenche e shows RESULTADOS/PODIO (entries already ordenadas 1o..8o). */
void menu_show_results(MenuState *st, const MenuResultEntry *entries,
                       int count, int player_idx, int trophy);
/* Idem com o contexto da copa/serie/batalha (frente 12): entries
 * ja na ordem da classificacao acumulada, com race_position/
 * race_points/wins preenchidos. info pode ser NULL (= generico).
 * Nao muda o fluxo: confirmar continua no main (proxima pista/
 * portinha), como antes. */
void menu_show_results_info(MenuState *st,
                            const MenuResultEntry *entries,
                            int count, int player_idx, int trophy,
                            const MenuResultInfo *info);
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
/* After gsKit_vram_clear: bundles UI originais re-sobem lazy. */
void menu_ui_invalidate(void);
/* Streaming: pre-carrega SO title+menu no boot. Os demais
 * bundles carregam sob demanda (teto de 4 residentes, LRU).
 * cb(nome, feito, total) p/ progresso real. */
int menu_ui_preload(void (*cb)(const char *name, int done,
                               int total, void *ctx), void *ctx);
/* Frees bundles of menu (less ui/menu) before of the corrida. */
void menu_ui_release_for_race(void);
/* ---- Bloco do menu residente (2026-12-22, "door") ----
 * O loading pre-titulo carrega os 11 bundles de menu (todos
 * menos hud, que e' da corrida) p/ a arena exclusiva e eles
 * ficam residentes/pinned: navegar nao rele do pendrive nem
 * evicta. Na portinha p/ corrida, menu_ui_block_release_all
 * libera TODOS (inclusive ui/menu) e a arena volta p/ heap. */
int menu_ui_block_count(void);            /* 11 */
const char *menu_ui_block_file(int i);    /* ui/NAME.mk2u */
/* Adota bytes ja lidos na arena (owned=NULL: quem libera a
 * memoria e' a arena, nao o bundle). 0 ok, <0 invalido. */
int menu_ui_block_adopt(int i, void *buf, u32 bytes);
void menu_ui_block_release_all(void);
int menu_ui_block_resident_count(void);
/* 1 se os bundles essenciais da navegacao/selecao (title, menu,
 * engine, char, kart, cup) estao residentes. O bloco so e
 * declarado ativo com eles: antes bastavam 2 de 11 e a selecao
 * ficava sem arte/preview sem caminho de recuperacao. */
int menu_ui_block_essential_resident(void);
u32 menu_ui_block_resident_bytes(void);
int menu_ui_block_active(void);           /* block complete in the RAM */
void menu_ui_block_set_active(int on);
/* Avanca a carga fatiada de bundle de UI (32 KB/frame).
 * Chamar 1x por frame no menu, antes de menu_draw. */
void menu_ui_tick(void);
/* Pina char+kart in the screens of selection (personagem/kart). */
void menu_ui_set_selection_pinned(int on);
/* Estado do bundle da tela (personagem/kart/copa/cilindrada):
 * 0 ausente, 1 carregando fatiado, 2 residente, 3 falhou.
 * O main usa p/ so iniciar o preview 3D depois do bundle da tela
 * (um leitor fatiado por vez, sem disputa preview x UI). */
int menu_ui_screen_bundle_state(MenuScreen screen);
/* Libera bundles de menu que a tela destino nao usa (mantem
 * ui/menu do fundo de loading + bundle da tela destino): economia
 * de RAM nas transicoes de selecao, pedido do ADRIANO 2026-12-22.
 * Bundle liberado recarrega sob demanda na volta. */
void menu_ui_release_except(MenuScreen screen);
/* Pede o bundle da tela (inicia carga fatiada se ausente), sem
 * desenhar: tela de carregamento bloqueante do main. */
void menu_ui_request(MenuScreen screen);
/* Fallback watchdog (fps30): desliga a arte do bundle da tela
 * (ui_get devolve NULL -> primitivas/fonte) SO naquela visita;
 * o fundo xadrez (ui/menu) continua. */
void menu_ui_disable_art_for_screen(MenuScreen screen);
/* Correcao2: religa arte/preview a cada entrada de tela (o
 * watchdog pode desligar de novo naquela visita, nunca p/
 * sempre). */
void menu_ui_reset_art_disabled(void);
/* Cap of uploads lazy do frame renderizado (30 FPS). */
void menu_ui_upload_budget_reset(void);
/* Fundo de carregamento fiel (fase 14 frente C): o xadrez azul
 * original (back_s do ui/menu.mk2u, mesmo bundle ja residente dos
 * menus -- sem upload duplicado). O DS nao tem tela de loading
 * propria: a transicao mantem o fundo xadrez. Retorna 1 se desenhou
 * o asset, 0 sem asset (chamador usa o xadrez procedural). */
int menu_draw_loading_bg(GSGLOBAL *gs);
/* Variante com z explicito. Na selecao o fundo xadrez TEM que
 * ficar ABAIXO do preview 3D no depth test (z maior vence,
 * ZTST=GEQUAL): o preview emite iz~1348..3232 (near/dist) e o
 * fundo padrao z=65190 desenhado antes descartava o modelo
 * inteiro -- "characters do not appear" deterministico (revisao
 * 2026-12-22, mesmo defeito ja corrigido p/ spinner/logo). */
int menu_draw_loading_bg_z(GSGLOBAL *gs, int z);
/* Retangulo da arte do titulo (fase 15 frente E): proporcao de
 * exibicao 4:3 exata no framebuffer 640x448 (sx/sy=1,0714, ver
 * ui_assets.h), dentro da area segura (copyright/logo nao cortam
 * no overscan da CRT), faixa inferior p/ dica + diagnostico
 * de audio. Frente 23: em 640x448 x=57,1 y=24 w=525,7 h=368,
 * faixa y392..426 dentro do overscan (antes h=384, faixa ate
 * y=448 com diag/miniatura cortados) --
 * a fase 15 (x=34,3 y=16 w=571,4 h=400) passava da area segura
 * (x>600, y<22) e a dica caia sobre o copyright da arte.
 * O fundo xadrez (title_sub_bg) sangra ate as bordas atras. */
void menu_title_art_rect(float *x, float *y, float *w, float *h);

/* Helpers puros (host test / main): */
int menu_char_unlocked(const MenuState *st, int character);
/* Frente 25 (original, GetSelectCupGridCupEnabled): copa abre POR
 * cilindrada no GP/VS (config.cc); no Time Trial abre se estiver
 * aberta em QUALQUER classe (incl. Mirror). */
int menu_cup_unlocked(const MenuState *st, int cup);
/* Frente 25 (original, RefreshMissionRunLVselReachedLevel):
 * fase 1 aberta; fase N+1 apos as 9 missoes da fase N; fase 7 so
 * com nota >=1 estrela (slot>=4) nas 54 missoes das fases 1-6.
 * Dentro da fase aberta as 8 missoes sao livres (qualquer ordem);
 * o chefe abre apos as 8. level/mission 0-based. */
int menu_mission_level_unlocked(const MkdsSave *save, int level);
int menu_mission_unlocked(const MkdsSave *save, int level,
                          int mission);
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
 * 640x448 com a mesma escala/origem de ui_draw_image_ds (PAR
 * 4:3 frente 23: sx=2,1875, sy=2,0417, origem (40,28)). Retorna 1
 * se o rotulo cai dentro da tela DS. E a base das provas de
 * colisao no host test (onde o BNLL cabe e onde nao cabe). */
int menu_bnll_map(int ds_x, int ds_y, float *sx, float *sy);
/* Fase 20: ancora x p/ sprite 2D com PAR 4:3 (sx = scale*1,0714),
 * centro preservado e dentro da area segura (ver menu.c). */
float menu_par_anchor_x(float x, float ox, float w, float scale,
                        float *sx_out);
/* 1 if os retangulos (x,y,w,h) if sobrepoem (area > 0). */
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
/* Fase 19 (UI): retangulos das demais telas redesenhadas p/ a
 * tela unica sem sobreposicao (render headless 640x448 com os
 * assets reais mostrou botao/desricao/item um sobre o outro nas
 * fases <=18). Mesma geometria no desenho e no host test:
 * principal (4 itens), modo (5 botoes originais), cilindrada
 * (grade 2x2 de botoes engine_s originais), personagem (grade
 * 4x3), batalha (6 arenas + 2 botoes de tipo) e recordes
 * (4 linhas/pagina). Todos dentro da area segura CRT
 * x=[32,600], y=[22,426] e sem colidir entre si nem com
 * titulo/descricao/rodape da tela. */
int menu_main_item_rect(int i, float *x, float *y, float *w, float *h);
int menu_mode_button_rect(int i, float *x, float *y, float *w, float *h);
int menu_cc_item_rect(int i, float *x, float *y, float *w, float *h);
int menu_char_cell_rect(int i, float *x, float *y, float *w, float *h);
int menu_battle_item_rect(int i, float *x, float *y, float *w, float *h);
int menu_battle_kind_rect(int i, float *x, float *y, float *w, float *h);
int menu_record_row_rect(int i, float *x, float *y, float *w, float *h);
int menu_mission_level_rect(int i, float *x, float *y,
                            float *w, float *h);
int menu_mission_rect(int mission, float *x, float *y,
                      float *w, float *h);
/* Emblem: pixel of the copy of work / empacota p/ save (4bpp). */
int  menu_emblem_get(const MenuState *st, int x, int y);
void menu_emblem_set(MenuState *st, int x, int y, int color);
void menu_emblem_pack(const MenuState *st, u8 out[32 * 32 / 2]);
void menu_emblem_unpack(MenuState *st, const u8 in[32 * 32 / 2]);

#endif
