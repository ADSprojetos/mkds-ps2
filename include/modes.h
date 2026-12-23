/* modes.h - logica pura dos modos offline MKDS-PS2 (GP/TT/VS/Battle/
 * Mission). Sem gsKit/libpad/malloc/rede: so structs + funcoes puras,
 * iguais no EE e no host test (gcc x86). O runtime (main.c/race.c)
 * integra: le ModeRaceConfig p/ montar a corrida, alimenta os eventos
 * (posicoes finais, volta, hit, pickup) e desenha menus/HUD.
 *
 * Convencoes (de include/race.h): kart 0 = jogador, posicoes 1..8,
 * pos/yaw em fx32 (4096 = 1.0; yaw radianos), frame = Race.frame
 * (60 Hz desde o GO). track_id 0..31 = copa*4 + pista na copa; nomes
 * de pista vem dos assets/menu, aqui so ids (nao inventar nome).
 *
 * Inclusao: no PS2, inclua mkds_ps2.h ANTES deste header (MkdsMode ja
 * vem de la); no host, este header sozinho define MkdsMode identico. */
#ifndef MKDS_MODES_H
#define MKDS_MODES_H

#include <tamtypes.h>

#ifndef MKDS_PS2_H
typedef enum {
    MODE_GRAND_PRIX = 0,
    MODE_TIME_TRIAL,
    MODE_VS_OFFLINE,
    MODE_BATTLE,
    MODE_MISSION,
    MODE_EMBLEM_EDITOR
} MkdsMode;
#endif

const char *mode_name(MkdsMode m);
/* 1 = logica do modo implementada e testada neste arquivo (GP/TT/VS/
 * Battle/Mission). NAO significa menu/render integrados no main.c.
 * Emblem editor = 0 (fora desta frente). */
int mode_is_implemented(MkdsMode m);

#define MODE_KARTS        8
#define MODE_CUPS         8   /* Mushroom..Lightning */
#define MODE_CUP_TRACKS   4
#define MODE_TRACKS       32
#define MODE_PLAYER       0

/* ---- Cilindrada / Mirror ---- */
typedef enum { MODE_CC_50 = 50, MODE_CC_100 = 100,
               MODE_CC_150 = 150, MODE_CC_MIRROR = 151 } ModeCc;
/* Mirror = 150cc + mirror=1. O runtime DEVE, com mirror=1: espelhar a
 * geometria da pista no eixo X (mesh + KCL/CPOI/EPOI) OU inverter
 * steer do jogador e dos bots e o sinal de yaw - documentado p/ quem
 * integrar; a logica de modos so carrega a flag. */
typedef struct { int cc; int mirror; } ModeClass;
ModeClass mode_class_of(ModeCc cc);          /* mirror -> {150,1} */
int       mode_class_valid(ModeCc cc);

/* Config that o runtime uses p/ mount a race of qualquer modo. */
typedef struct {
    int track_id;      /* 0..31 (Battle: arena when houver asset) */
    int cc;            /* 50/100/150 p/ Race.cc */
    int mirror;        /* see above */
    int bot_count;     /* 0..7 (TT = 0, bots desligados) */
    int items_enabled; /* 0/1 (TT = 0; VS/Battle conforme rule) */
    int laps;          /* laps (Battle = 0, without laps) */
} ModeRaceConfig;

/* ================= Grand Prix ================= */
/* Points MKDS by position 1..8: 10/8/6/4/3/2/1/0. */
int gp_points_for_position(int position);
/* Tabela rankpoint.rpt da ROM (LookupRankPoints, decompilacao
 * race_progress_rank.c): VS/WiFi sem equipes varia com o numero
 * de karts (8 = tabela do GP; 7: 10/8/6/4/2/1/0; 6: 10/8/6/3/1/0;
 * 5: 10/8/5/2/0; 4: 10/7/4/1; 3: 10/7/4; 2: 10/5; 1: 10).
 * Conferida na ROM europeia (MainRace.carc/rankpoint.rpt, linhas
 * 1..7) e na Mario Wiki (Mario Kart DS, secao VS). 0 fora da faixa. */
int rank_points(int kart_count, int position);
/* VS com equipes (mesmo arquivo, linhas 8..19): equipes
 * equilibradas (kart_count>3 e os dois lados >1) usam a tabela
 * ~1,5x (8 karts 4x4: 15/12/9/6/4/2/1/0); senao a tabela
 * desequilibrada (8 karts: 15/7/2/2/1/1/0/0). team0/team1 =
 * karts de cada equipe entre os ativos. */
int rank_points_teams(int kart_count, int position,
                      int team0_count, int team1_count);
const char *gp_cup_name(int cup);            /* 0..7, NULL outside */
int gp_cup_track(int cup, int index);        /* track_id or -1 */

typedef enum { GP_TROPHY_NONE = 0, GP_TROPHY_BRONZE,
               GP_TROPHY_SILVER, GP_TROPHY_GOLD } GpTrophy;

typedef struct {
    int cup;                 /* 0..7 */
    ModeClass cls;
    int race_index;          /* 0..4 (4 = cup terminada) */
    int points[MODE_KARTS];
    int wins[MODE_KARTS];
    int position_sum[MODE_KARTS]; /* historico (not e o desempate) */
    int last_position[MODE_KARTS]; /* finish in the last race
                                      1..8, 0 = none still */
    int last_points[MODE_KARTS];   /* points ganhos nela */
    int score_total;         /* fase 6: score acumulado do jogador
                                (race_score.c) p/ grade/estrelas */
    int done;
} GpState;

int  gp_init(GpState *gp, int cup, ModeCc cc);        /* 0 ok, -1 invalid */
int  gp_current_track(const GpState *gp);             /* -1 if done */
ModeRaceConfig gp_race_config(const GpState *gp);
/* finish_order[pos-1] = kart_id que terminou na posicao pos.
 * Valida permutacao de 0..7. 0 ok, -1 invalido/ja done. */
int  gp_record_race(GpState *gp, const int finish_order[MODE_KARTS]);
/* Phase 6: idem + score of the race do player (f6_gp_race_score). */
int  gp_record_race_score(GpState *gp, const int finish_order[MODE_KARTS],
                          int race_score);
/* Grade 0..7 (E..3*) do player: score acumulado + pontos. */
int  gp_grade(const GpState *gp);
/* Classificacao acumulada, desempate ORIGINAL (SetKartCupRanks /
 * RefreshRaceGoalSRows: chave = total*16 + humano*8 + 8-posicao
 * da ultima corrida): pontos desc, jogador (kart 0) antes dos
 * CPUs, melhor chegada na ultima corrida. order[0] = lider. */
void gp_standings(const GpState *gp, int order[MODE_KARTS]);
int  gp_rank_of(const GpState *gp, int kart);         /* 1..8 */
GpTrophy gp_trophy(const GpState *gp, int kart);      /* only if done */
/* Estrelas 0..3 (fase 6, formula exata): grade 5/6/7 = 1/2/3*.
 * Sem score alimentado (gp_record_race simples), score_total=0 e
 * o grade sai so dos pontos - alimente gp_record_race_score. */
int  gp_stars(const GpState *gp, int kart);
/* Desbloqueio exato (fase 6): ouro nas copas certas da MESMA
 * classe (Star=Mushroom+Flower, Special=Star, Leaf=Shell+Banana,
 * Lightning=Leaf; Mushroom/Flower/Shell/Banana sempre abertas).
 * Esta versao so conhece a copa atual: usa modes_progress_apply_gp
 * p/ recalcular da matriz de trofeus. Mantida p/ compatibilidade:
 * retorna mask | copas sempre abertas. */
u32  gp_unlocked_mask_after(const GpState *gp, u32 mask);

/* ================= Progress / save (buffer pure) ================= */
/* Espelha o que o Memory Card precisa guardar dos modos; a escrita
 * fisica (libmc) e do save_mc.c. Serializacao LE fixa + checksum. */
#define MODES_MISSION_LEVELS 7
#define MODES_MISSIONS_PER_LEVEL 9   /* 8 missions + boss */
typedef struct {
    u32 cups_unlocked[4];        /* by class: 50/100/150/Mirror */
    u8  trophy[4][MODE_CUPS];    /* GpTrophy */
    u8  stars[4][MODE_CUPS];     /* 0..3 */
    u32 tt_best_lap_frames[MODE_TRACKS];   /* 0 = without record */
    u32 tt_best_total_frames[MODE_TRACKS];
    u8  mission_stars[MODES_MISSION_LEVELS][MODES_MISSIONS_PER_LEVEL];
    /* nome historico: guarda grade-1 (1..6, 0=sem nota), nao
     * estrelas - ver f6_mission_save_slot() em fase6.h */
} ModesProgress;

void modes_progress_init(ModesProgress *p);  /* Mush/Flower/Shell/Banana */
/* Aplica resultado de copa terminada (trofeu/estrelas so melhoram,
 * desbloqueio da proxima). Retorna 1 se algo melhorou. */
int  modes_progress_apply_gp(ModesProgress *p, const GpState *gp);
#define MODES_PROGRESS_BLOB_SIZE 512
int  modes_progress_serialize(const ModesProgress *p, u8 *buf, u32 cap);
int  modes_progress_deserialize(ModesProgress *p, const u8 *buf, u32 len);

/* ================= Time Trials + Ghost ================= */
typedef struct {
    int track_id;
    int laps_total;          /* normally 3 */
    int lap;                 /* lap current 1..laps_total */
    u32 lap_start_frame;
    u32 lap_frames[8];       /* tempos by lap (max 8 laps) */
    u32 best_lap_frames;     /* 0 = none complete */
    u32 total_frames;
    int finished;
    int started;             /* ja cruzou a linha na largada
                                (lap 0->1 do race.c: abre a volta 1,
                                nao fecha volta nenhuma) */
} TtState;

int  tt_init(TtState *tt, int track_id, int laps);
ModeRaceConfig tt_race_config(const TtState *tt); /* bots 0, items 0 */
/* Chamar quando RaceKart.lap do jogador avanca. frame = Race.frame.
 * O 1o cruzamento (lap 0->1, logo apos o GO) so abre a volta 1 e
 * retorna 0; os seguintes fecham voltas. Retorna 1 se fechou
 * volta, 2 se terminou, 0 nada. (Frente 27: sem isso a "lap 1"
 * fechava na largada com ~0,5 s e o TT terminava com 2 voltas.) */
int  tt_on_lap_crossed(TtState *tt, u32 frame);
/* Grava recordes no progresso. Retorna bits: 1 = melhor volta nova,
 * 2 = melhor total novo. So com tt.finished. */
int  tt_apply_records(ModesProgress *p, const TtState *tt);

/* Ghost compacto: amostra a cada 2 frames (30 Hz); registro delta de
 * 9 bytes (tag + s16 dx,dy,dz,dyaw em fx32) e keyframe de 17 bytes
 * (tag + s32 x,y,z,yaw) no inicio e quando o delta estoura s16.
 * ~270 B/s; corrida de 2 min ~ 33 KB (cabe no MC). Buffer e do
 * chamador (sem malloc). Header de 32 B: magic 'MKGH', versao, pista,
 * periodo, amostras, total_frames, checksum (patch no finish). */
#define GHOST_SAMPLE_PERIOD 2
#define GHOST_HEADER_SIZE   32
typedef struct {
    u8 *buf; u32 cap, len;
    int track_id;
    u32 count;               /* samples gravadas */
    u32 last_frame;
    s32 last[4];             /* x,y,z,yaw of the last sample */
    int started, overflowed;
} GhostWriter;
typedef struct {
    const u8 *buf; u32 len;
    int track_id;
    u32 count, total_frames;
} GhostReader;

int  ghost_writer_init(GhostWriter *w, u8 *buf, u32 cap, int track_id);
/* pos/yaw fx32 de RaceKart. 0 gravou, 1 fora do periodo (ignorou),
 * -1 buffer cheio (overflowed=1, ghost truncado mas valido). */
int  ghost_writer_push(GhostWriter *w, u32 frame, const s32 pos[3], s32 yaw);
u32  ghost_writer_finish(GhostWriter *w, u32 total_frames); /* bytes */
int  ghost_reader_init(GhostReader *r, const u8 *buf, u32 len);
/* Posicao/yaw interpolados no frame pedido (clamp nas pontas).
 * Varredura sequencial O(amostras); 0 ok, -1 ghost vazio/invalido. */
int  ghost_reader_at(const GhostReader *r, u32 frame, s32 pos[3], s32 *yaw);

/* Ghost no Memory Card (fase 5): arquivo por pista dentro da pasta
 * do save (MKDSPS2/GHOSTnn.GHO, nn=track_id), formato = header MC
 * de 64 B + blob do ghost_writer acima. A escrita fisica (libmc)
 * e do save_mc.c/main; aqui so o formato puro + a decisao de
 * substituir (so grava se o tempo total melhorar, como o recorde).
 * Header: magic 'MKGM', versao, track, total_frames, best_lap,
 * character, kart, blob_len, checksum do blob. */
#define GHOST_MC_HEADER_SIZE 64
#define GHOST_MC_DIR "MKDSPS2"
int  ghost_mc_filename(int track_id, char *buf, int cap);
/* Monta o arquivo completo em out (header+blob). Retorna bytes
 * ou -1. blob = saida de ghost_writer_finish. */
int  ghost_mc_pack(u8 *out, u32 cap, const u8 *blob, u32 blob_len,
                   int character, int kart, u32 best_lap_frames);
/* Valida e separa: preenche meta (qualquer ponteiro pode ser NULL)
 * e aponta *blob_out p/ dentro de buf. 0 ok, -1 invalido. */
int  ghost_mc_unpack(const u8 *buf, u32 len, int *track_id,
                     u32 *total_frames, u32 *best_lap_frames,
                     int *character, int *kart,
                     const u8 **blob_out, u32 *blob_len_out);
/* 1 = vale gravar por cima do ghost atual (sem ghost ou tempo
 * total menor). existing_total=0 significa sem ghost salvo. */
int  ghost_mc_should_replace(u32 existing_total, u32 new_total);

/* ================= VS offline ================= */
typedef enum { VS_TRACK_ORDERED = 0, VS_TRACK_RANDOM,
               VS_TRACK_CHOOSE } VsTrackOrder;
typedef struct {
    int bot_count;           /* 0..7 */
    int items_enabled;
    ModeCc cc;
    VsTrackOrder track_order;
    int race_count;          /* 1..32; 0 = series infinita */
    int points_enabled;      /* series with points estilo GP */
    int start_track;         /* 0..31 (ordered/choose) */
} VsRules;
typedef struct {
    VsRules rules;
    int race_index;
    int current_track;
    int points[MODE_KARTS];
    int wins[MODE_KARTS];
    int last_position[MODE_KARTS]; /* finish in the last race */
    int last_points[MODE_KARTS];   /* points ganhos nela */
    u32 rng;                 /* LCG own (deterministico/testavel) */
    int done;
} VsState;

int  vs_rules_valid(const VsRules *r);
int  vs_init(VsState *vs, const VsRules *rules, u32 rng_seed);
ModeRaceConfig vs_race_config(const VsState *vs);
/* Registra resultado (mesma permutacao do GP; karts acima de
 * bot_count sao ignorados nos pontos) e avanca p/ proxima pista
 * (ordered: +1 mod 32; random: LCG sem repetir a atual; choose:
 * mantem ate vs_choose_track). 0 ok, -1 invalido/done. */
int  vs_record_race(VsState *vs, const int finish_order[MODE_KARTS]);
int  vs_choose_track(VsState *vs, int track_id);
/* Classificacao da serie: pontos (ou vitorias, se points_enabled
 * = 0) desc, jogador antes dos CPUs, melhor chegada na ultima
 * corrida - mesmo desempate original do GP. */
void vs_standings(const VsState *vs, int order[MODE_KARTS]);

/* ================= Battle ================= */
typedef enum { BATTLE_BALLOON = 0, BATTLE_SHINE } BattleKind;
/* Regras do original (Mario Wiki + decompilacao standings_balloons.c;
 * frente 27 corrigiu 3+2/max5 e o Shine unico por tempo):
 * Balloon comeca com 1 inflado + 4 de reserva, maximo 3 inflados,
 * sem relogio (race_score.c: countdown so no Shine). Shine Runners
 * tem 9 Shines no chao; hit derruba 1; a cada periodo (60 s o 1o,
 * depois 30 s - gShineBattleTimeLimits) quem tem menos Shines sai
 * (empate no minimo: saem todos os empatados; todos iguais: ninguem
 * sai), ate sobrar 1. */
#define BATTLE_BALLOONS_START 1
#define BATTLE_BALLOONS_MAX   3   /* inflados no maximum */
#define BATTLE_BALLOON_STOCK  5   /* total (inflados + reserva) */
#define BATTLE_INFLATE_FRAMES 45  /* segurar Circulo/L2 p/ +1 balloon */
#define BATTLE_SHINE_TOTAL    9   /* Shines espalhados in the arena */
#define BATTLE_SHINE_FIRST_PERIOD_FRAMES (60 * 60)
#define BATTLE_SHINE_PERIOD_FRAMES (30 * 60) /* eliminacao a each 30 s */

typedef struct {
    BattleKind kind;
    int kart_count;              /* 2..8 (player + bots) */
    int time_left_frames;        /* -1 = without limit */
    int over;
    int winner;                  /* kart_id or -1 */
    /* Balloon */
    int balloons[MODE_KARTS];    /* inflados now */
    int reserve[MODE_KARTS];     /* p/ encher (Circulo/L2) */
    int inflate_progress[MODE_KARTS];
    int score[MODE_KARTS];       /* Balloon: baloes estourados dos outros;
                                    Shine: Shines com o kart agora */
    int alive[MODE_KARTS];
    /* Shine Runners */
    int shines_ground;           /* Shines soltos in the arena now */
    int shine_period_left;       /* frames until a eliminacao */
    int shine_periods_done;      /* periodos already fechados (1o = 60 s) */
} BattleState;

#define BATTLE_EV_HIT        0x01
#define BATTLE_EV_ELIMINATED 0x02
#define BATTLE_EV_INFLATED   0x04
#define BATTLE_EV_SHINE_DROP 0x08
#define BATTLE_EV_SHINE_PICK 0x10
#define BATTLE_EV_OVER       0x20

int  battle_init(BattleState *b, BattleKind kind, int kart_count,
                 int time_limit_frames);
/* Arena: pista de batalha quando houver asset; sem asset, o runtime
 * usa pista normal (documentado) - a logica nao depende da arena. */
ModeRaceConfig battle_race_config(const BattleState *b, int arena_track_id);
/* Atingido (casco/banana/colisao - quem detecta e race.c): Balloon
 * perde 1 balao inflado; eliminado ao zerar os inflados (encher e
 * preventivo, reserva nao salva). Shine: derruba 1 Shine p/ o chao
 * (se tinha algum). attacker pode ser -1 (ambiente); atacante ja
 * eliminado nao pontua. */
int  battle_hit(BattleState *b, int victim, int attacker);
/* Segurar Circulo/L2 (1x/frame enquanto segura; holding=0 solta e
 * zera o progresso). +1 balao a cada BATTLE_INFLATE_FRAMES se houver
 * reserva e inflados < MAX. Retorna eventos. */
int  battle_inflate_hold(BattleState *b, int kart, int holding);
/* Pegou um Shine do chao (proximidade quem detecta e o main, nos
 * pontos OBJI 107 da arena). So com Shine solto e kart vivo. */
int  battle_shine_pickup(BattleState *b, int kart);
/* Selecao do tipo de Battle (menu): 0=Balloon, 1=Shine Runners.
 * O menu.c ainda nao tem a tela; esta API e o contrato p/ ele e
 * p/ o main: cursor 0..1 -> battle_kind_from_menu(), nome p/
 * desenhar, e battle_init com o kind escolhido. */
#define BATTLE_MENU_COUNT 2
BattleKind battle_kind_from_menu(int menu_index);
const char *battle_kind_name(BattleKind kind);
const char *battle_kind_desc(BattleKind kind);
/* Classificacao atual (order[0]=lider): Balloon por baloes/score,
 * Shine por Shines com o kart; eliminados por ultimo. */
void battle_standings(const BattleState *b, int order[MODE_KARTS]);
/* Linha de HUD do jogador (st.extra do main), ex.:
 * "SHINES 3  leader kart3 (5)  elim 0:17" / "BALLOONS 1+4".
 * Retorna bytes escritos (sem o NUL). */
int  battle_hud_text(const BattleState *b, int kart, char *buf, int cap);
/* 1 frame (so depois do GO - quem chama e o main): eliminacao
 * periodica do Shine (menos Shines sai; todos iguais, ninguem sai;
 * Shines do eliminado voltam p/ o chao) e fim por tempo se
 * time_limit_frames > 0 foi passado ao init (o main passa -1: no
 * original Balloon nao tem relogio e o Shine vive dos periodos).
 * Retorna eventos. */
int  battle_tick(BattleState *b);

/* ================= Mission ================= */
typedef enum {
    MISSION_COLLECT_COINS = 0,  /* juntar N coins */
    MISSION_PASS_GATES,         /* passar N portoes numerados */
    MISSION_FINISH_POSITION,    /* terminar in position <= N */
    MISSION_HIT_ENEMIES,        /* acertar N inimigos/karts */
    MISSION_DRIFT_COUNT,        /* N drifts/mini-turbos */
    MISSION_COLLECT_ITEMS,      /* pegar N boxes of item */
    MISSION_BOSS_RACE,          /* boss: win race (pos 1) */
    MISSION_LAP_RACE,           /* completar laps no time (kind 2/10) */
    MISSION_OBJECTIVE_COUNT
} MissionObjective;

typedef struct {
    int level;                  /* 1..7 */
    int index;                  /* 0..8 (8 = boss) */
    MissionObjective objective;
    int target;                 /* N do objetivo (count limit) */
    int time_limit_frames;      /* limit exact of the ROM (frames) */
    int track_id;               /* pista 0..31 se course_kind==0;
                                   senao 0 (usar course_kind/index) */
    /* --- table exact (missionTable.mtbl + mission.mr of the ROM) --- */
    int mr_id;                  /* number mrNN of the mission (1..91) */
    int kind_orig;              /* MISSION_KIND_* do original:
                                   0 portoes, 1/5 moedas, 2 voltas,
                                   3 destruir objetos, 4 mini-turbos,
                                   6 vencer rival, 7 acertar chefe,
                                   10 voltas sem fechar */
    int course_kind;            /* 0 race(t) 1 battle(b) 2 extra(x)
                                   3 mission(m) - prefixo do conversor */
    int course_index;           /* index inside do kind (t00..) */
    int course_id_orig;         /* COURSE_ID_* do original */
    int engine;                 /* 0 slow 1 medio 2 fast */
    int character;              /* character fixed (order do game) */
    int kart;                   /* kart fixed (character*3+slot) */
    int mirror;                 /* mission espelhada (flag 0x10) */
    int rival_character;        /* -1 = without second kart */
    int rival_kart;
    int time_score_frames;      /* time of referencia p/ ranking */
    int score_weight;           /* weight do time in the note */
    int count_limit_raw;        /* mMissionRunCountLimit cru (0 = 1
                                   no GetMissionRunCountLimit) */
    int is_boss;                /* index 8 (mission of boss) */
    int boss_kind;              /* OBJI do chefe (501..509) ou 0;
                                   conferido nos mrNN_tool.nkm:
                                   L1 501 donketu, L2 507 iwante,
                                   L3 503 kuriking, L4 509 king_teresa,
                                   L5 504 bomb_king, L6 502 king_ice,
                                   L7 508 hanachan */
} MissionDef;

/* Tabela EXATA 7x9 da ROM europeia (missionTable.mtbl +
 * mission.mr, lidos na fase 5; struct MissionFileRow da
 * decompilacao): curso, kind, alvo, tempo, personagem/kart,
 * rival e mirror sao os do original. O que continua aproximacao:
 * a nota/estrelas (mission_succeed) e os objetos da missao
 * (portoes/moedas/chefes nao existem ainda no race.c).
 * 0 ok, -1 fora. */
int  mission_def(int level, int index, MissionDef *out);
const char *mission_objective_name(MissionObjective o);

typedef enum { MISSION_RUNNING = 0, MISSION_SUCCESS,
               MISSION_FAILED } MissionStatus;
typedef struct {
    MissionDef def;
    int count;                  /* progress no objetivo */
    u32 elapsed_frames;
    MissionStatus status;
    int stars;                  /* grade 5/6/7 -> 1/2/3 stars */
    int grade;                  /* value 2..7: C,B,A,1*,2*,3* */
    int score;                  /* phase 6: score exact of the mission */
    /* contadores do score (race_score.c); runtime alimenta */
    int item_hits_received, course_contacts, mapobj_hits, respawns;
    /* Fase 8: contagem pendente exata (mission_run_state.c,
     * kinds 1/5): 1 passo a cada 8 frames, prioridade
     * boss-transfer > drop > count-up; timer do chefe teresa
     * (king_teresa.prm: start 400, max 900, +10/+270). */
    int pending_count_up, pending_drop, pending_boss_transfer;
    int boss_count;             /* coins with o boss (teresa) */
    int timer, timer_start, timer_max;
    int timer_count_up_add, timer_boss_transfer_add;
} MissionState;

int  mission_init(MissionState *m, int level, int index);
/* Evento de progresso (moeda/portao/acerto/drift/item): amount soma.
 * Sucesso ao atingir target (exceto FINISH_POSITION/BOSS, que so
 * fecham em mission_finish_race). Retorna status. */
MissionStatus mission_event(MissionState *m, int amount);
/* Contagem pendente (kinds 1/5, mission_run_state.c): moeda
 * coletada agenda count-up; hit no kart agenda drop de 5
 * (AddMissionRunPendingDropOnKartHit); chefe teresa agenda
 * transfer (rouba) e count-up-from-boss (devolve). O passo
 * anda em mission_tick a cada 8 frames. */
void mission_pending_count_up(MissionState *m, int steps);
void mission_pending_count_up_from_boss(MissionState *m, int steps);
void mission_pending_drop(MissionState *m, int amount);
void mission_pending_boss_transfer(MissionState *m, int amount);
void mission_pending_drop_on_kart_hit(MissionState *m);
/* 1 frame (so depois do GO): passo pendente (kinds 1/5), sucesso
 * dos kinds de contagem 0/3/7 quando count atinge o alvo (o main
 * atribui count direto de portoes/caixas - frente 27: sem isso
 * essas missoes nunca fechavam e caiam no timeout) + estoura
 * tempo limite -> FAILED (kind 6 nao tem countdown). Kind 4
 * (mini-turbos) NAO fecha aqui: so no fim das voltas. */
MissionStatus mission_tick(MissionState *m);
/* Fim de corrida: posicao/chefe (kind 6), voltas (kind 2) e
 * contagem ja atingida (kind 4 e demais) fecham SUCCESS; sem o
 * alvo, FAILED. Nunca deixa a missao em RUNNING. Retorna status. */
MissionStatus mission_finish_race(MissionState *m, int position);
/* Desbloqueio original (frente 25): fase aberta = 8 missoes
 * livres em qualquer ordem, chefe apos as 8; fase seguinte apos
 * as 9; fase 7 so com >=1 estrela nas 54 missoes das fases 1-6. */
int  mission_unlocked(const ModesProgress *p, int level, int index);
int  modes_progress_apply_mission(ModesProgress *p, const MissionState *m);

#endif
