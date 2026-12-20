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

/* Config que o runtime usa p/ montar uma corrida de qualquer modo. */
typedef struct {
    int track_id;      /* 0..31 (Battle: arena quando houver asset) */
    int cc;            /* 50/100/150 p/ Race.cc */
    int mirror;        /* ver acima */
    int bot_count;     /* 0..7 (TT = 0, bots desligados) */
    int items_enabled; /* 0/1 (TT = 0; VS/Battle conforme regra) */
    int laps;          /* voltas (Battle = 0, sem voltas) */
} ModeRaceConfig;

/* ================= Grand Prix ================= */
/* Pontos MKDS por posicao 1..8: 10/8/6/4/3/2/1/0. */
int gp_points_for_position(int position);
const char *gp_cup_name(int cup);            /* 0..7, NULL fora */
int gp_cup_track(int cup, int index);        /* track_id ou -1 */

typedef enum { GP_TROPHY_NONE = 0, GP_TROPHY_BRONZE,
               GP_TROPHY_SILVER, GP_TROPHY_GOLD } GpTrophy;

typedef struct {
    int cup;                 /* 0..7 */
    ModeClass cls;
    int race_index;          /* 0..4 (4 = copa terminada) */
    int points[MODE_KARTS];
    int wins[MODE_KARTS];
    int position_sum[MODE_KARTS]; /* desempate fino */
    int score_total;         /* fase 6: score acumulado do jogador
                                (race_score.c) p/ grade/estrelas */
    int done;
} GpState;

int  gp_init(GpState *gp, int cup, ModeCc cc);        /* 0 ok, -1 invalido */
int  gp_current_track(const GpState *gp);             /* -1 se done */
ModeRaceConfig gp_race_config(const GpState *gp);
/* finish_order[pos-1] = kart_id que terminou na posicao pos.
 * Valida permutacao de 0..7. 0 ok, -1 invalido/ja done. */
int  gp_record_race(GpState *gp, const int finish_order[MODE_KARTS]);
/* Fase 6: idem + score da corrida do jogador (f6_gp_race_score). */
int  gp_record_race_score(GpState *gp, const int finish_order[MODE_KARTS],
                          int race_score);
/* Grade 0..7 (E..3*) do jogador: score acumulado + pontos. */
int  gp_grade(const GpState *gp);
/* Classificacao acumulada: pontos desc, vitorias desc, soma de
 * posicoes asc, kart_id asc. order[0] = lider. */
void gp_standings(const GpState *gp, int order[MODE_KARTS]);
int  gp_rank_of(const GpState *gp, int kart);         /* 1..8 */
GpTrophy gp_trophy(const GpState *gp, int kart);      /* so se done */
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

/* ================= Progresso / save (buffer puro) ================= */
/* Espelha o que o Memory Card precisa guardar dos modos; a escrita
 * fisica (libmc) e do save_mc.c. Serializacao LE fixa + checksum. */
#define MODES_MISSION_LEVELS 7
#define MODES_MISSIONS_PER_LEVEL 9   /* 8 missoes + chefe */
typedef struct {
    u32 cups_unlocked[4];        /* por classe: 50/100/150/Mirror */
    u8  trophy[4][MODE_CUPS];    /* GpTrophy */
    u8  stars[4][MODE_CUPS];     /* 0..3 */
    u32 tt_best_lap_frames[MODE_TRACKS];   /* 0 = sem recorde */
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
    int laps_total;          /* normalmente 3 */
    int lap;                 /* volta atual 1..laps_total */
    u32 lap_start_frame;
    u32 lap_frames[8];       /* tempos por volta (max 8 voltas) */
    u32 best_lap_frames;     /* 0 = nenhuma completa */
    u32 total_frames;
    int finished;
} TtState;

int  tt_init(TtState *tt, int track_id, int laps);
ModeRaceConfig tt_race_config(const TtState *tt); /* bots 0, itens 0 */
/* Chamar quando RaceKart.lap do jogador avanca / finished. frame =
 * Race.frame. Retorna 1 se fechou volta, 2 se terminou, 0 nada. */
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
    u32 count;               /* amostras gravadas */
    u32 last_frame;
    s32 last[4];             /* x,y,z,yaw da ultima amostra */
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
    int race_count;          /* 1..32; 0 = serie infinita */
    int points_enabled;      /* serie com pontos estilo GP */
    int start_track;         /* 0..31 (ordered/choose) */
} VsRules;
typedef struct {
    VsRules rules;
    int race_index;
    int current_track;
    int points[MODE_KARTS];
    int wins[MODE_KARTS];
    u32 rng;                 /* LCG proprio (deterministico/testavel) */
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
void vs_standings(const VsState *vs, int order[MODE_KARTS]);

/* ================= Battle ================= */
typedef enum { BATTLE_BALLOON = 0, BATTLE_SHINE } BattleKind;
#define BATTLE_BALLOONS_START 3
#define BATTLE_BALLOONS_MAX   5   /* inflados no maximo */
#define BATTLE_BALLOON_STOCK  5   /* total (inflados + reserva) */
#define BATTLE_INFLATE_FRAMES 45  /* segurar Circulo/L2 p/ +1 balao */
#define BATTLE_SHINE_PERIOD_FRAMES (30 * 60) /* eliminacao a cada 30 s */

typedef struct {
    BattleKind kind;
    int kart_count;              /* 2..8 (jogador + bots) */
    int time_left_frames;        /* -1 = sem limite */
    int over;
    int winner;                  /* kart_id ou -1 */
    /* Balloon */
    int balloons[MODE_KARTS];    /* inflados agora */
    int reserve[MODE_KARTS];     /* p/ encher (Circulo/L2) */
    int inflate_progress[MODE_KARTS];
    int score[MODE_KARTS];       /* Balloon: baloes estourados dos outros;
                                    Shine: frames segurando (total) */
    int alive[MODE_KARTS];
    /* Shine Runners */
    int shine_holder;            /* -1 = solto no chao */
    int shine_period_left;       /* frames ate eliminar o pior */
    int shine_period_frames[MODE_KARTS]; /* tempo no periodo atual */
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
 * preventivo, reserva nao salva). Shine:
 * derruba o Shine se segurava. attacker pode ser -1 (ambiente). */
int  battle_hit(BattleState *b, int victim, int attacker);
/* Segurar Circulo/L2 (1x/frame enquanto segura; holding=0 solta e
 * zera o progresso). +1 balao a cada BATTLE_INFLATE_FRAMES se houver
 * reserva e inflados < MAX. Retorna eventos. */
int  battle_inflate_hold(BattleState *b, int kart, int holding);
int  battle_shine_pickup(BattleState *b, int kart); /* so se solto */
/* Selecao do tipo de Battle (menu): 0=Balloon, 1=Shine Runners.
 * O menu.c ainda nao tem a tela; esta API e o contrato p/ ele e
 * p/ o main: cursor 0..1 -> battle_kind_from_menu(), nome p/
 * desenhar, e battle_init com o kind escolhido. */
#define BATTLE_MENU_COUNT 2
BattleKind battle_kind_from_menu(int menu_index);
const char *battle_kind_name(BattleKind kind);
const char *battle_kind_desc(BattleKind kind);
/* Classificacao atual (order[0]=lider): Balloon por baloes/score,
 * Shine por tempo segurando; eliminados por ultimo. */
void battle_standings(const BattleState *b, int order[MODE_KARTS]);
/* Linha de HUD do jogador (st.extra do main), ex.:
 * "SHINE 0:42  lider kart3  elim 0:17" / "BALOES 3+2  tempo 2:59".
 * Retorna bytes escritos (sem o NUL). */
int  battle_hud_text(const BattleState *b, int kart, char *buf, int cap);
/* 1 frame: relogio, tempo do Shine, eliminacao periodica do Shine
 * (menor tempo no periodo, desempate menor kart_id; portador atual
 * nao e eliminado), fim por tempo (Balloon: mais baloes, desempate
 * score; Shine: maior tempo total). Retorna eventos. */
int  battle_tick(BattleState *b);

/* ================= Mission ================= */
typedef enum {
    MISSION_COLLECT_COINS = 0,  /* juntar N moedas */
    MISSION_PASS_GATES,         /* passar N portoes numerados */
    MISSION_FINISH_POSITION,    /* terminar em posicao <= N */
    MISSION_HIT_ENEMIES,        /* acertar N inimigos/karts */
    MISSION_DRIFT_COUNT,        /* N drifts/mini-turbos */
    MISSION_COLLECT_ITEMS,      /* pegar N caixas de item */
    MISSION_BOSS_RACE,          /* chefe: vencer corrida (pos 1) */
    MISSION_LAP_RACE,           /* completar voltas no tempo (kind 2/10) */
    MISSION_OBJECTIVE_COUNT
} MissionObjective;

typedef struct {
    int level;                  /* 1..7 */
    int index;                  /* 0..8 (8 = chefe) */
    MissionObjective objective;
    int target;                 /* N do objetivo (count limit) */
    int time_limit_frames;      /* limite exato da ROM (frames) */
    int track_id;               /* pista 0..31 se course_kind==0;
                                   senao 0 (usar course_kind/index) */
    /* --- tabela exata (missionTable.mtbl + mission.mr da ROM) --- */
    int mr_id;                  /* numero mrNN da missao (1..91) */
    int kind_orig;              /* MISSION_KIND_* do original:
                                   0 portoes, 1/5 moedas, 2 voltas,
                                   3 destruir objetos, 4 mini-turbos,
                                   6 vencer rival, 7 acertar chefe,
                                   10 voltas sem fechar */
    int course_kind;            /* 0 race(t) 1 battle(b) 2 extra(x)
                                   3 mission(m) - prefixo do conversor */
    int course_index;           /* indice dentro do kind (t00..) */
    int course_id_orig;         /* COURSE_ID_* do original */
    int engine;                 /* 0 lento 1 medio 2 rapido */
    int character;              /* personagem fixo (ordem do jogo) */
    int kart;                   /* kart fixo (character*3+slot) */
    int mirror;                 /* missao espelhada (flag 0x10) */
    int rival_character;        /* -1 = sem segundo kart */
    int rival_kart;
    int time_score_frames;      /* tempo de referencia p/ ranking */
    int score_weight;           /* peso do tempo na nota */
    int count_limit_raw;        /* mMissionRunCountLimit cru (0 = 1
                                   no GetMissionRunCountLimit) */
    int is_boss;                /* index 8 (missao de chefe) */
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
    int count;                  /* progresso no objetivo */
    u32 elapsed_frames;
    MissionStatus status;
    int stars;                  /* grade 5/6/7 -> 1/2/3 estrelas */
    int grade;                  /* valor 2..7: C,B,A,1*,2*,3* */
    int score;                  /* fase 6: score exato da missao */
    /* contadores do score (race_score.c); runtime alimenta */
    int item_hits_received, course_contacts, mapobj_hits, respawns;
    /* Fase 8: contagem pendente exata (mission_run_state.c,
     * kinds 1/5): 1 passo a cada 8 frames, prioridade
     * boss-transfer > drop > count-up; timer do chefe teresa
     * (king_teresa.prm: start 400, max 900, +10/+270). */
    int pending_count_up, pending_drop, pending_boss_transfer;
    int boss_count;             /* moedas com o chefe (teresa) */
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
/* 1 frame: passo pendente (kinds 1/5) + estoura tempo limite
 * -> FAILED. Retorna status. */
MissionStatus mission_tick(MissionState *m);
/* Fim de corrida p/ objetivos de posicao/chefe. Retorna status. */
MissionStatus mission_finish_race(MissionState *m, int position);
/* Desbloqueio: (1,0) sempre; missao i>0 exige i-1 com estrela;
 * chefe exige as 8; nivel L>1 exige chefe do L-1. */
int  mission_unlocked(const ModesProgress *p, int level, int index);
int  modes_progress_apply_mission(ModesProgress *p, const MissionState *m);

#endif
