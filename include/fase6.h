/* fase6.h - MKDS-PS2 fase 6 etapa C: logica fiel ao original
 * (decompilacao mkds-main + ROM europeia do Rhuan, lidos em
 * 2026-12-20) p/ IA dos bots, nota/estrelas GP, desbloqueios,
 * VS completo, nota de missao, objetos de missao, staff ghosts,
 * duracoes estrela/raio/dourado e cerimonia/intro/creditos.
 *
 * Modulo puro (sem malloc/gsKit/libpad): igual no EE e no host
 * test. Valores fx12 (4096 = 1.0) quando marcados fx; velocidades
 * de limite em fx12 do MUNDO DS (0xa000 = teto original) - quem
 * integra converte p/ unidades de modelo (>>4) como o race.c.
 * Divergencias restantes: docs/ENGENHARIA-REVERSA.md, secao
 * "Phase 6 - stage C". */
#ifndef MKDS_FASE6_H
#define MKDS_FASE6_H

#include <tamtypes.h>

/* ================= duracoes of items (extraidas) ================= */
/* item_star.c / kart_participant_record.c: counter encerra >450. */
#define F6_STAR_FRAMES        451
/* item_kinoko_p_boost.c: janela 0x1c2, reuso a cada 12 frames,
 * cada boost KART_KINOKO_BOOST_FRAMES = 0x5a. */
#define F6_GOLD_WINDOW_FRAMES 450
#define F6_GOLD_REUSE_DELAY   12
#define F6_KINOKO_BOOST_FRAMES 90
/* item_thunder.c: gThunderShrinkTimerByRank[8], fator 7/10. */
int f6_thunder_shrink_frames(int rank);   /* 1..8 -> 510..90 */
#define F6_SHRINK_FACTOR_FX   2867        /* 0,7 in fx12 */

/* ================= IA of the bots ================= */
typedef enum { F6_AI_EASY = 0, F6_AI_NORMAL = 1, F6_AI_HARD = 2 } F6AiLevel;

/* kartAIparam.bin (data/KartModelMain.carc): 480 linhas de 12 B =
 * 40 course_ids x 12. Linha: adicao ao limite, escala da tabela
 * de gap, piso do limite (fx12 mundo DS). */
typedef struct {
    s32 speed_limit_addition;
    s32 gap_table_scale;
    s32 speed_limit_floor;
} F6AiParam;
/* Indice da linha: GP = (course-1)*12 + engine (0/1/2 =
 * 50/100/150cc, Mirror usa 2); fora do GP =
 * (course-1)*12 + (engine+1)*3 + dificuldade. -1 se invalido
 * (Battle/Award/StaffRoll nao usam linha). */
int f6_ai_param_index(int course_id, int engine, int is_gp, int difficulty);

/* Tabela de gap por nº de karts (kart_ai_gap_limits.c), fx12.
 * gap = quanto o progresso pode divergir antes do rubber-band. */
s32 f6_ai_gap_limit(int kart_count, int table_index);

/* Limite de velocidade de um CPU (rubber-band original,
 * recalculado a cada 8 frames no turno do kart).
 * base_limit = limite do kart (fx12 mundo, ja com cilindrada);
 * rank/table_index 1..8; gap_progress = progresso do kart menos
 * o progresso esperado p/ o table_index (fx12; >0 = adiantado);
 * current = limite atual (p/ fatores de reducao/recuperacao);
 * single_cpu = so 1 CPU relevante (adicao/2); inked = blooper
 * (x0xb33). Retorna novo limite fx12, teto 0xa000, piso da linha
 * quando reduzido. */
s32 f6_ai_speed_limit(const F6AiParam *par, s32 base_limit, s32 current,
                      int rank, int table_index, int kart_count,
                      s32 gap_progress, int single_cpu, int inked);
/* Limite de curva do bot (AdvanceRaceKartAiSpeedLimit): angulo
 * p/ o link > 0x5000 (5 graus fx12) reduz o limite ate
 * (1-0x668/4096)*0xa000 em 50 graus; so sem drift. */
s32 f6_ai_turn_speed_limit(s32 turn_angle_deg_fx12);
/* Cogumelo/dourado only in line: turn < 0x14000 (20 degrees). */
#define F6_AI_ITEM_TURN_LIMIT_DEG 0x14000

/* Table indices: listed (rivais principais) recebem 1 e 2, demais
 * CPUs os restantes embaralhados (rng), humano/ghost os altos em
 * ordem reversa. is_cpu[i]/is_listed[i] por kart; out[i] 1..n.
 * gp_points (pode ser NULL): regra de pontos do GP que promove
 * o 2o listed a indice 1 (humano >=4 pts a frente do melhor CPU
 * e dificuldade != Easy) ou reordena listed (humano >=5 atras). */
void f6_ai_assign_table_indices(const int is_cpu[8], const int is_listed[8],
                                const int *gp_points, int human,
                                int difficulty, u32 *rng, int out[8]);
/* Troca dinamica no GP: indice 1 em rank>=4 apos progresso
 * escalado >=0x28f e outro listed indice 2 no top 3 -> troca.
 * Retorna 1 se trocou (indices atualizados). */
int f6_ai_maybe_swap_table_index(int table_index[8], const int is_listed[8],
                                 const int rank[8], s32 scaled_progress);

/* Drift por valor do EPOI (point link): 1 esq c/ carga, 2 esq sem,
 * 3 dir c/ carga, 4 dir sem, 5 libera. dir_out: +1 esq, -1 dir. */
int f6_ai_drift_from_epoi(int epoi_value, int *dir_out, int *charge_roll);
/* Probabilidade (fx12, sorteio <= limite) de iniciar drift e de
 * carga maxima no frame 40, por nivel/table_index. */
s32 f6_ai_drift_start_limit(int difficulty, int table_index);
s32 f6_ai_drift_charge_limit(int difficulty, int table_index);
#define F6_AI_DRIFT_CHARGE_FRAME 40
/* Condicoes de inicio: velocidade >=0,60 do limite base e
 * distancia lateral < raio do link. Abandona <=0,55 ou contato. */
int f6_ai_drift_can_start(s32 speed, s32 base_limit, s32 lateral_dist,
                          s32 link_radius);
int f6_ai_drift_should_abandon(s32 speed, s32 base_limit, int contact);

/* Offset lateral dinamico (mSideOffsetRatio): comeca apos frame
 * 180, zerado no drift, random walk de passo ate +-0,15 clampado
 * em +-0,70; offset no mundo = ratio * raio do link.
 * rand_fx em [-4096,4096]. Retorna novo ratio fx12. */
#define F6_AI_SIDE_OFFSET_START_FRAME 180
s32 f6_ai_side_offset_step(s32 ratio, s32 rand_fx,
                           int drifting, u32 race_frame);

/* Largada: probabilidade de boost e nivel escolhido; heading
 * swing quando nao boost. listed pega o maior nivel da faixa. */
s32 f6_ai_start_boost_limit(int difficulty, int table_index);
int f6_ai_start_boost_level(int difficulty, int is_listed, u32 *rng);
s32 f6_ai_start_swing_limit(int difficulty, int table_index);

/* Recuperacao por estagios de contato (kart_ai.c): contato com
 * velocidade <0x3000 renova timer p/ 10 frames; estagios
 * NONE 20 -> STEER_FLAT 120 -> SLOW 180 (limite 0x3000, pede
 * link anterior) -> REQUEST_LINK 180 -> respawn. Battle pula
 * SLOW. f6_ai_recovery_step avanca 1 frame; retorna acao. */
typedef enum {
    F6_REC_NONE = 0, F6_REC_STEER_FLAT, F6_REC_SLOW,
    F6_REC_REQUEST_LINK, F6_REC_RESPAWN
} F6RecoveryStage;
typedef struct { int stage; int stage_frames; int contact_timer; } F6Recovery;
void f6_ai_recovery_init(F6Recovery *r);
/* contact=1 neste frame c/ velocidade baixa; moving=1 se andando
 * bem (zera). Retorna estagio atual apos o passo. */
int f6_ai_recovery_step(F6Recovery *r, int contact, int moving, int is_battle);

/* Uso de item pelos bots (character_animation.c/kart_ai_item_throw):
 * timer = base + aleatorio < limite; direcao por rank/alvo. */
typedef enum {
    F6_ITEM_THROWABLE = 0,  /* cascos/banana/fake/bob-omb */
    F6_ITEM_EFFECT,         /* estrela/raio/blooper/boo/bullet */
    F6_ITEM_TRIPLE,         /* triplos */
    F6_ITEM_MUSHROOM,       /* cogumelo/dourado (rule of turn) */
    F6_ITEM_OTHER
} F6ItemClass;
int f6_ai_item_class(int item_id);        /* ITEM_* do items.h */
/* Frames segurando before of use (sorteado to the pegar). */
int f6_ai_item_hold_frames(int item_id, int difficulty, u32 *rng);
/* Direcao: +1 frente, -1 tras. rank 1 joga tras, ultimo frente,
 * meio: cascos frente, banana/fake/bob-omb tras; Hard mira o
 * alvo proximo (target_dir +1/-1/0) quando existe. */
int f6_ai_item_direction(int item_id, int rank, int kart_count,
                         int difficulty, int target_dir);
/* Alvo Hard: kart imediatamente a frente por rank; se nao da p/
 * mirar (dist2 >= 0x15f90 escala original / dot baixo), o de
 * tras. dist2/dot em fx12 do mundo; retorna kart ou -1. */
int f6_ai_hard_target(int self, const int rank[8], const s32 dist2[8],
                      const s32 dot_front[8], int kart_count);

/* ================= note GP / stars / desbloqueios ================= */
/* ranktimeGP.rtt (data/MainRace.carc): pesos lidos of the ROM. */
typedef struct {
    int rank_time_frames;   /* by pista/cc (asset do conversor) */
    int elapsed_frames;
    int first_place_frames;
    int start_boost;        /* 0/1 */
    int mini_turbos;
    int item_hits_dealt;    /* +5 each */
    int surface_count;      /* frames/contagem outside of the track */
    int course_contacts;    /* -20 each */
    int mapobj_hits;        /* -30 each */
    int respawns;           /* -70 each */
} F6GpRaceScoreInput;
int f6_gp_race_score(const F6GpRaceScoreInput *in); /* clamp +-9999 */
/* Grade 0..7 (E,D,C,B,A,1*,2*,3*) by score acumulado + pontos. */
int f6_gp_grade(int total_score, int total_points);
int f6_grade_stars(int grade);            /* 5,6,7 -> 1,2,3; senao 0 */
const char *f6_grade_name(int grade);     /* "E".."A","1*","2*","3*" */

/* Desbloqueios exatos: trofeu ouro (rank 0) por copa/classe.
 * gold[class][cup], class 0..3 = 50/100/150/Mirror, cup 0..7 =
 * Mushroom,Flower,Star,Special,Shell,Banana,Leaf,Lightning. */
u32 f6_unlocked_cups(const u8 gold[4][8], int class_index);
int f6_mirror_unlocked(const u8 gold[4][8]);
/* Personagens secretos (ordem do projeto): Daisy 9, Dry Bones 8,
 * Waluigi 10, R.O.B. 11. Retorna bitmask de personagens 8..11. */
u32 f6_unlocked_secret_chars(const u8 gold[4][8]);
/* Level of karts disponiveis 1..4 (kart_appear.ktbl). */
int f6_kart_appear_level(const u8 gold[4][8]);
/* Staff roll: 0 nada, 1 normal, 2 true. trophy[class][cup] =
 * 1 se trofeu qualquer; finished_cup = 3 (Special) ou 7
 * (Lightning) recem-terminada; finished_rank 1..8. */
int f6_staff_roll_kind(const u8 gold[4][8], const u8 trophy[4][8],
                       int class_index, int finished_cup, int finished_rank);

/* ================= VS complete ================= */
/* Tela de regras original, nesta ordem: motor, dificuldade CPU
 * (sem CPU/Easy/Normal/Hard), lista de pistas (em ordem/
 * embaralhada/unica), regra (Win Count 1..10 / Race Count
 * 1..32 / Free), equipes (off/on/escolhe). */
typedef enum { F6_VS_CPU_NONE = 0, F6_VS_CPU_EASY, F6_VS_CPU_NORMAL,
               F6_VS_CPU_HARD } F6VsCpu;
typedef enum { F6_VS_LIST_ORDERED = 0, F6_VS_LIST_SHUFFLED,
               F6_VS_LIST_SINGLE } F6VsTrackList;
typedef enum { F6_VS_RULE_WIN = 0, F6_VS_RULE_RACE, F6_VS_RULE_FREE } F6VsRule;
typedef enum { F6_VS_TEAMS_OFF = 0, F6_VS_TEAMS_ON,
               F6_VS_TEAMS_CHOOSE } F6VsTeams;
typedef struct {
    int cc;                 /* 50/100/150; mirror=1 uses 150 */
    int mirror;
    int cpu;                /* F6VsCpu */
    int track_list;         /* F6VsTrackList */
    int rule;               /* F6VsRule */
    int rule_count;         /* Win 1..10, Race 1..32, Free 0 */
    int teams;              /* F6VsTeams */
    int start_track;        /* 0..31 */
    int player_team;        /* 0/1 (teams=CHOOSE) */
} F6VsRules;
typedef struct {
    F6VsRules rules;
    int race_index;
    int current_track;
    int points[8], wins[8];
    int last_position[8];   /* finish in the last race 1..8 */
    int last_points[8];     /* points ganhos nela (table of the series) */
    int team[8];            /* 0/1 by kart (player = player_team) */
    int team_points[2], team_wins[2];
    int done, winner;       /* winner: kart or team (teams) or -1 */
    int shuffled[33];       /* list embaralhada (33 positions) */
    int shuffled_pos;
    u32 rng;
} F6VsState;
int f6_vs_rules_valid(const F6VsRules *r);
int f6_vs_init(F6VsState *vs, const F6VsRules *rules, u32 rng_seed);
int f6_vs_bot_count(const F6VsState *vs);  /* without CPU = 0 */
/* Pontos por posicao p/ n karts, tabela rankpoint.rpt da ROM
 * (LookupRankPoints): 8: 10,8,6,4,3,2,1,0; 7: 10,8,6,4,2,1,0;
 * 6: 10,8,6,3,1,0; 5: 10,8,5,2,0; 4: 10,7,4,1; 3: 10,7,4;
 * 2: 10,5; 1: 10. Mesma tabela de rank_points() em modes.h. */
int f6_rank_points(int kart_count, int position);
/* VS com equipes (linhas 8..19 do rankpoint.rpt): equilibradas
 * (>3 karts, lados >1) ~1,5x - 4x4: 15,12,9,6,4,2,1,0;
 * desequilibradas: 15,7,2,2,1,1,0,0 (8 karts). */
int f6_rank_points_teams(int kart_count, int position,
                         int team0_count, int team1_count);
/* Classificacao da serie (order[0]=lider) entre os karts ativos:
 * regra Win Count ordena por vitorias, as outras por pontos;
 * desempate original (SetKartCupRanks): jogador antes dos CPUs,
 * depois melhor chegada na ultima corrida. Slots inativos vao
 * p/ o fim. Retorna o numero de karts ativos. */
int f6_vs_standings(const F6VsState *vs, int order[8]);
/* Registra race e advances pista/serie. 0 ok, -1 invalido/done. */
int f6_vs_record_race(F6VsState *vs, const int finish_order[8]);
/* Companheiro of team: IA/itens not miram (1 = not mirar). */
int f6_vs_is_teammate(const F6VsState *vs, int a, int b);

/* ================= missions: note e objects ================= */
/* Score de missao (race_score.c): tempo peso*(ref-elapsed)/1000,
 * hit recebido -5, contato pista -5, MapObj -10, respawn -20. */
typedef struct {
    int time_score_frames, score_weight, elapsed_frames;
    int item_hits_received, course_contacts, mapobj_hits, respawns;
} F6MissionScoreInput;
int f6_mission_score(const F6MissionScoreInput *in); /* clamp +-9999 */
/* Valor de registro 2..7 (ComputeMissionRecordValue, cup_records.c
 * da decompilacao): >=100 ->7, >=90 ->6, >=70 ->5, >=50 ->4,
 * >=0 ->3, <0 ->2. E' a MESMA escala 0..7 do GP (0=E..4=A,
 * 5=1 estrela, 6=2, 7=3), mas o piso da missao e' 2: a pior
 * nota possivel e' "C", nunca D/E. Exibicao original
 * (mission_run_level_select.c / mission_run_mission_select.c):
 * valor <=4 desenha a placa "RANK" + letra da tabela
 * GradeStrings[valor] = {"E","D","C","B","A"} em fonte NFTR;
 * 5/6/7 desenha a placa "RANK" + sprite de 1/2/3 estrelas.
 * No resultado (race_goal_m.c) o sprite race_goal_mr_m usa a
 * celula 7-valor (0=3*,1=2*,2=1*,3=A,4=B,5=C,6=D,7=E). */
int f6_mission_grade(int score);
/* Rotulo da nota: 0..4 -> "E".."A", 5/6/7 -> "1*"/"2*"/"3*",
 * NULL fora de 0..7 (sem nota p/ mostrar). */
const char *f6_mission_grade_label(int grade);
/* Stars of the note: grade 5/6/7 -> 1/2/3, senao 0. */
int f6_mission_grade_stars(int grade);
/* Save local (compatibilidade fase 6): slot guarda grade-1
 * (1..6), 0 = sem nota. O save do DS guarda o valor 2..7 direto
 * + bit filled (mission_record.c); aqui o 0 faz o papel do
 * filled, entao o formato em disco NAO muda. */
int f6_mission_save_slot(int grade);       /* 2..7 -> 1..6, senao 0 */
int f6_mission_grade_from_save(int slot);  /* 1..6 -> 2..7, senao 0 */
/* Nota da fase na tela LVsel: GetMissionRunLVselMinRecordValue
 * (mission_run_level_select.c) - minimo dos 9 valores da fase,
 * com a particularidade original de que missao sem nota poe o
 * minimo em 9 e as seguintes podem baixar de novo (na pratica:
 * chefe sem nota = sem nota da fase; senao vale o minimo apos a
 * ultima missao sem nota). slots = 9 slots do save (grade-1).
 * Retorna grade 2..7 ou 0 = nao mostrar nota. */
int f6_mission_level_grade(const u8 slots[9]);

/* Objetos de missao do mrNN_tool.nkm (OBJI): moeda 104, portao
 * 110, placa 345, caixa de missao 11, chefes 501..512. Asset
 * externo do conversor (missions/mrNN.mk2o), nunca no pacote. */
#define F6_MOBJ_COIN 104
#define F6_MOBJ_GATE 110
#define F6_MOBJ_STOP_SIGN 345
#define F6_MOBJ_MISSION_BOX 11
typedef struct {
    s32 pos[3];             /* fx32 units of model */
    s32 scale;              /* fx12 */
    s32 yaw_deg;            /* fx32 degrees */
    u16 kind;               /* id OBJI original */
    s16 group;
    s16 settings[8];
    u8 taken;               /* coletado/destruido */
    u8 hit_cooldown;        /* fase 8: frames ate novo toque
                               contar (chefe nao conta por frame) */
} F6MissionObject;
#define F6_MISSION_MAX_OBJECTS 128
/* Fase 9: PATH/POIT do mrNN_tool.nkm (group entries dos chefes).
 * POIT 20B na ROM: pos fx12 mundo, u8 entryIndex, u8 flag,
 * s16 value, s16 extraValue, s16 cullDotLimit (decompilacao
 * course_map_group_entry.h). PATH: u16 start, u16 count. */
#define F6_BOSS_MAX_PATH 32
typedef struct { s32 pos[3]; int value; s32 percent; } F6BossPathPoint;
#define F6_MISSION_MAX_GROUPS 32
#define F6_MISSION_MAX_POINTS 512
typedef struct {
    F6MissionObject objs[F6_MISSION_MAX_OBJECTS];
    int count;
    int group_start[F6_MISSION_MAX_GROUPS];
    int group_count[F6_MISSION_MAX_GROUPS];
    int groups;
    F6BossPathPoint points[F6_MISSION_MAX_POINTS];
    int points_count;
    int coins_total, gates_total, boxes_total, bosses_total;
    int coins_got, gates_passed, boxes_got, bosses_hit;
    int next_gate;          /* portoes numerados in order */
    /* Fase 10 MK2O v3: KTPS do mrNN_tool.nkm (spawn do kart
     * na missao; nos palcos MR_stage o course_map nao tem
     * KTPS e o spawn muda por missao no mesmo palco, ex.
     * mr09 z=166 mundo x mr10 z=244 no MR_stage1). pos fx32
     * modelo, yaw_deg fx32. spawn_valid=0 em asset v1/v2. */
    s32 spawn[3];
    s32 spawn_yaw_deg;
    int spawn_valid;
} F6MissionWorld;
/* Parse do asset MK2O (header 32B + registros 48B; v2 anexa
 * grupos PATH + pontos POIT; v3 anexa spawn KTPS 16B). 0 ok. */
int f6_mission_world_load(F6MissionWorld *w, const void *buf, u32 size);
/* Kart em pos (fx32 modelo) com raio: coleta moeda/caixa, passa
 * portao (so o proximo numerado conta), acerta chefe/placa.
 * Retorna bitmask F6_MEV_* e soma contadores. */
#define F6_MEV_COIN 0x01
#define F6_MEV_GATE 0x02
#define F6_MEV_BOX  0x04
#define F6_MEV_BOSS 0x08
#define F6_MEV_SIGN 0x10
int f6_mission_world_touch(F6MissionWorld *w, const s32 pos[3], s32 radius);

/* ================= chefes de missao (fase 8) =================
 * Constantes lidas dos data/MissionRun/ (arquivos .prm) da ROM europeia
 * (campos nomeados em mission_run_map_object.h da
 * decompilacao): counter_limit = HP/contagem do chefe,
 * velocidades fx12 do MUNDO/frame (modelo fx32 = valor>>4,
 * como o race.c), angulo/frame em unidades de volta/65536,
 * raio de deteccao em unidades de mundo. A maquina de estados
 * e aproximacao documentada dos estados originais (walk/chase/
 * hit de cada chefe); os numeros sao os do .prm. Chefes de
 * corrida (503 kuriking, 508 hanachan) nao tem HP: correm na
 * direcao do kart/pista e quem decide e a posicao (kind 6);
 * hit neles so desacelera (reducoes do hanachan.prm). */
typedef struct {
    int kind;               /* OBJI 501..509 */
    int counter_limit;      /* mCounterLimit do .prm (HP) */
    s32 scale;              /* mScale fx12 */
    s32 collision_extent_xz;/* mCollisionExtentXZ fx12 world */
    s32 walk_speed;         /* fx12 mundo/frame */
    s32 chase_speed;        /* fx12 mundo/frame */
    int turn_angle;         /* units of volta/65536 by frame */
    int detect_radius;      /* units of world */
    int walk_frames, chase_frames;
    const char *model_file; /* asset do conversor */
    const char *prm_name;   /* file .prm in the ROM */
} F6BossDef;
const F6BossDef *f6_boss_def(int kind);        /* NULL if not boss */
int f6_boss_kind_for_level(int level);         /* 1..7 -> OBJI, 0 outside */

typedef enum { F6_BOSS_WAIT = 0, F6_BOSS_WALK, F6_BOSS_CHASE,
               F6_BOSS_HIT, F6_BOSS_DEFEATED } F6BossStateKind;
/* Fase 9: roteiro interno de cada chefe (script), espelhando os
 * estados dos *_king/hanachan/iwante/donketu.c da decompilacao.
 * O main usa p/ escolher animacao/desenho; state acima continua
 * o resumo legado (WAIT/WALK/CHASE/HIT/DEFEATED). */
typedef enum {
    F6_BSCRIPT_WAIT = 0, F6_BSCRIPT_WALK, F6_BSCRIPT_CHASE,
    F6_BSCRIPT_THROW_RING,    /* bomb/kuriking: anel of bombas */
    F6_BSCRIPT_THROW_STORED,  /* bomb: bomba guardada no kart */
    F6_BSCRIPT_WALK_TO_BOMB,  /* bomb: search bomba stopped */
    F6_BSCRIPT_JUMP,          /* bomb/kuriking/donketu no ar */
    F6_BSCRIPT_BOUNCE,        /* bomb apanhou: quica until parar */
    F6_BSCRIPT_STOPPED,       /* bomb stopped (vulneravel) */
    F6_BSCRIPT_GROW,          /* kuriking crescendo */
    F6_BSCRIPT_FACE_KART,     /* kuriking/teresa encarando */
    F6_BSCRIPT_SLAM_MOVE,     /* iwante: hand indo p/ o kart */
    F6_BSCRIPT_SLAM_FALL,     /* iwante: hand caindo (slam) */
    F6_BSCRIPT_SLAM_LAND,     /* iwante: hand no floor */
    F6_BSCRIPT_WATER_SINK,    /* donketu afundando */
    F6_BSCRIPT_WATER_WALK,    /* donketu andando in the water */
    F6_BSCRIPT_WATER_JUMP,    /* donketu pulando p/ outside */
    F6_BSCRIPT_HIDDEN,        /* teresa invisible (alpha->0) */
    F6_BSCRIPT_SHOW_COINS,    /* teresa mostrando coins */
    F6_BSCRIPT_LAUNCHED,      /* donketu lancado by the boost */
    F6_BSCRIPT_REPEAT_JUMP,   /* donketu pulinhos pos-hit */
    F6_BSCRIPT_DEFEATED
} F6BossScript;
/* Projetil do chefe (bomba/cogumelo arremessados). pos/vel fx32
 * modelo; timer = frames ate explodir (timer do .prm); parked =
 * bomba com caixa de item estacionada (anel do bomb king);
 * kind 0 = bomba, 1 = cogumelo (kuriking). O main desenha com o
 * modelo de item que tiver; sem modelo, desenha esfera/quad. */
#define F6_BOSS_MAX_BOMBS 12
typedef struct {
    s32 pos[3], vel[3];
    int timer, parked, kind, active;
} F6BossBomb;
/* Ponto de path (group entry do NKM): pos fx32 modelo, value =
 * mValue (kuriking >=200 cresce, >=100 pula, >=1 arremessa
 * value bombas; hanachan >=1 avanca contador), percent =
 * mExtraValue fx12 (hanachan: escala de velocidade). */
typedef struct {
    int kind;
    s32 pos[3];             /* fx32 model (desenho/colisao) */
    s32 home[3];
    s32 dir[2];             /* heading fx12 (x,z), normalizado */
    s32 speed;              /* fx32 modelo/frame current */
    int state;              /* F6BossStateKind */
    int timer;              /* frames no state */
    int hits;               /* hits validos recebidos */
    int hit_cooldown;       /* frames without contar new hit */
    int coins_held;         /* teresa: coins roubadas */
    u32 frame;
    /* --- phase 9 --- */
    int script;             /* F6BossScript */
    int script_timer;       /* frames no script current */
    s32 vel[3];             /* speed fx32 modelo/frame */
    s32 scale_fx;           /* scale fx12 (kuriking 4096->12288) */
    s32 alpha_fx;           /* teresa: alpha fx12 0..31*4096 */
    int counter;            /* hanachan/kuriking: 0,1,2 */
    int throw_count;        /* kuriking: bombas do arremesso */
    F6BossBomb bombs[F6_BOSS_MAX_BOMBS];
    s32 explosion_pos[3];   /* last explosao (fx32 model) */
    /* hanachan: 4 segments behind of the cabeca (pos/dir fx32/fx12) */
    s32 seg_pos[4][3];
    s32 seg_dir[4][2];
    int seg_counter[4];     /* counter NSBTP of each segment */
    /* iwante: 2 maos (pos fx32, dir fx12); active_hand 0/1 */
    s32 hand_pos[2][3];
    s32 hand_dir[2][2];
    int active_hand, hand_phase; /* 0 approach 1 turn 2 moves
                                    3 fall 4 land 5 sideways */
    int repeats;            /* repeticoes remaining (iwante/
                               donketu pulinhos) */
    /* ambiente/path (main/conversor alimentam; sem isso vale o
     * fallback documentado em fase6.c) */
    s32 ground_y, water_y;  /* fx32 model */
    int has_water;
    F6BossPathPoint path[F6_BOSS_MAX_PATH];
    int path_count, path_idx;
    int balloons;           /* hanachan: balloons do player */
    int mission_timer;      /* teresa: timer of the mission (modes) */
    u32 rng;
} F6BossState;
void f6_boss_init(F6BossState *b, int kind, const s32 pos[3],
                  s32 yaw_deg_fx32);
/* Path points (group entries). Sem path nos assets atuais
 * (mk2o so tem OBJI): o conversor/main deve extrair PATH/POIT
 * do mrNN_tool.nkm e chamar isto; ate la vale o fallback. */
void f6_boss_set_path(F6BossState *b, const F6BossPathPoint *pts,
                      int count);
/* Chao/agua p/ donketu (KCL da arena): cair abaixo de water_y
 * descendo = contou hit + sink/walk/jump. Sem has_water, pousar
 * no ground_y apos lancamento conta (fallback documentado). */
void f6_boss_set_environment(F6BossState *b, s32 ground_y,
                             s32 water_y, int has_water);
void f6_boss_set_balloons(F6BossState *b, int balloons);
/* Raio maximo da explosao da bomba (fase 10, decompilacao):
 * gItemKindBomb.mRadius=0x2e66 fx12 mundo, escala de
 * crescimento ate gItemBombGrowScaleLimit=0x18006
 * (SetupItemBombKind/UpdateItemBombGrow, item_bomb.c;
 * RefreshItemObjectScaleExact: mRadius=escala*mRadius).
 * Produto = 285089 fx12 mundo = 69,60 mundo = 17818 fx32
 * modelo = 4,35 unidades. E' o raio da propria bomba; o
 * original soma ainda o mRadius do kart no teste de esfera
 * (IsItemObjectOverlappingKart), nao somado aqui (raio do
 * kart varia por kart/encolhimento) -- conservador e igual
 * nos dois usos: fase6.c (bombas dos chefes) e items.c
 * (bob-omb do jogador). Antes: 40 mundo x 64 mundo. */
#define F6_BOMB_EXPLOSION_RADIUS_FX12_WORLD 285089
#define F6_BOMB_EXPLOSION_RADIUS_FX32 \
    (F6_BOMB_EXPLOSION_RADIUS_FX12_WORLD >> 4)   /* 17818 */
void f6_boss_set_mission_timer(F6BossState *b, int timer);
/* Eventos of f6_boss_update. */
#define F6_BEV_HIT_KART       0x01 /* encostou no kart (empurra) */
#define F6_BEV_DEFEATED       0x02 /* counter_limit atingido */
#define F6_BEV_STOLE_COINS    0x04 /* teresa roubou (transfer) */
#define F6_BEV_RETURNED_COINS 0x08 /* teresa devolveu to the apanhar */
#define F6_BEV_HIT_COUNTED    0x10 /* hit valid contou p/ HP */
#define F6_BEV_THREW_BOMBS    0x20 /* arremessou (bombs[] ativos) */
#define F6_BEV_BOMB_EXPLODED  0x40 /* explosao em explosion_pos;
                                      se perto do kart, HIT_KART
                                      vem junto */
#define F6_BEV_SLAM           0x80 /* hand do iwante pousou */
#define F6_BEV_GREW           0x100 /* kuriking cresceu */
#define F6_BEV_IN_WATER       0x200 /* donketu caiu in the water */
/* 1 frame. kart_pos fx32 modelo; kart_boosted = mushroom/star
 * (donketu so conta empurrado com boost, como no original);
 * hit_by_item = casco/bomba acertou neste frame. Retorna
 * bitmask F6_BEV_*. Quem integra: desenha modelo em pos com
 * yaw = atan2(dir), alimenta mission_event/pending com os
 * eventos e empurra o kart em F6_BEV_HIT_KART. */
int f6_boss_update(F6BossState *b, const s32 kart_pos[3],
                   int kart_boosted, int hit_by_item);

/* ================= staff ghosts ================= */
/* data/Ghost/ghost_000..031.bin (4096 B) + staff_ghost_time.bin
 * (40 tempos ms por course_id). Header GhostRecordHead 0x30,
 * emblema 0x200, teclas RLE em 0x230 (pares packed_keys/count).
 * Bits: 1=A, 2=B, 4=R/drift, 8=L/X item, 0x10/0x20 horizontal,
 * 0x40/0x80 vertical (invertidos na leitura). */
typedef struct {
    int character, kart, course_id;
    int year, month, day, minute, second, millisecond;
    int filled, has_emblem, region;
    int lap_ms[5];          /* tempos of lap empacotados */
    int total_ms;           /* sum of the laps validas */
    u32 pair_bytes;         /* bytes of pares RLE */
    u32 total_frames;       /* sum of the repeat_count */
} F6StaffGhostInfo;
int f6_staff_ghost_parse(const void *buf, u32 size, F6StaffGhostInfo *out);
/* Teclas no frame dado (varredura RLE). -1 outside do ghost. */
int f6_staff_ghost_keys_at(const void *buf, u32 size, u32 frame);
/* Desbloqueio: time total estritamente smaller that o of the tabela. */
int f6_staff_ghost_unlocked(int total_ms, int staff_time_ms);

/* ================= cerimonia / intro / creditos ================= */
/* Podio 3D (curso Award c00): offsets Y de personagem/kart da
 * decompilacao (fx12 mundo) p/ os 3 primeiros; trofeu por copa
 * (T_kino/T_flow/T_star/T_spec/T_kora/T_bana/T_kono/T_thun,
 * variantes _a ouro _b prata _c bronze nos assets gerados). */
s32 f6_award_char_y_offset(int character, int strip);
s32 f6_award_kart_y_offset(int kart_index);
const char *f6_award_trophy_model(int cup, int trophy); /* 1..3 */
/* Linha do tempo da cerimonia (fase 8, exata): a cadeia de
 * cameras CAME do curso Award (ROM) soma 1500 frames, mas
 * ShouldEndAwardRace (race_scene.c) encerra com sceneFrames >
 * 0x564, ou seja 1381 frames, ou com tecla A apos o registro
 * GP. Fases derivadas da cadeia: entrada = entries 0..10
 * (karts dirigindo, 660 frames), trofeu = entries 12..16
 * (shakeKind=1 liga a faixa de posicao, 630 frames), foto =
 * entry 18 ate o corte (91 frames). Staff roll: 1 linha/90. */
#define F6_INTRO_FRAMES 180
#define F6_AWARD_ENTER_FRAMES 660
#define F6_AWARD_TROPHY_FRAMES 630
#define F6_AWARD_PHOTO_FRAMES 91
#define F6_AWARD_TOTAL_FRAMES 1381   /* > 0x564 encerra */
#define F6_CREDITS_FRAMES_PER_LINE 90
typedef enum { F6_SCENE_INTRO = 0, F6_SCENE_AWARD_ENTER,
               F6_SCENE_AWARD_TROPHY, F6_SCENE_AWARD_PHOTO,
               F6_SCENE_CREDITS, F6_SCENE_DONE } F6ScenePhase;
int f6_award_phase(u32 frame);            /* F6ScenePhase */
int f6_credits_line(u32 frame, int line_count); /* -1 = finished */

/* Camera original da cerimonia: asset award/award_cam.mk2c do
 * conversor (CAME+PATH+POIT do course_map.nkm do Award, ja em
 * fx32 modelo). Avalia a cadeia da tela principal (entries
 * pares; impares sao o par da tela de baixo, kind 4):
 * kind 0 estatica olhando kart, 1 curva olhando kart,
 * 3 curva com look-at blend, 5 angulo ao redor do kart
 * (camera.c/point_link_cursor.c da decompilacao, B-spline com
 * pesos 0x2ab). followed = posicao (1..3) do kart seguido. */
#define F6_AWARD_CAM_MAX_ENTRIES 24
#define F6_AWARD_CAM_MAX_POINTS 64
#define F6_AWARD_CAM_MAX_GROUPS 12
typedef struct {
    s32 pos[3], look_start[3], look_end[3]; /* fx32 model */
    s16 fov_first, fov_second, fov_first_end, fov_second_end;
    s16 fov_blend_per_frame;
    u16 kind;
    s16 group, curve_per_frame;
    u16 look_blend_per_frame, frame_count;
    s16 next;
    u8 chain_start, shake;
} F6AwardCamEntry;
typedef struct {
    F6AwardCamEntry entries[F6_AWARD_CAM_MAX_ENTRIES];
    int entry_count;
    s32 points[F6_AWARD_CAM_MAX_POINTS][3]; /* POIT fx32 model */
    int point_count;
    int group_start[F6_AWARD_CAM_MAX_GROUPS];
    int group_count[F6_AWARD_CAM_MAX_GROUPS];
    int groups;
} F6AwardCam;
int f6_award_cam_load(F6AwardCam *c, const void *buf, u32 size);
typedef struct {
    s32 pos[3], look_at[3]; /* fx32 model */
    int entry;              /* entry CAME current or -1 */
    int followed;           /* position 1..3 seguida or 0 */
    int strip_enabled;      /* shakeKind != 0 (range position) */
    int half_fov;           /* mHalfFovPairFirst (angle fx12) */
} F6AwardCamFrame;
/* kart_pos[3] = posicoes fx32 modelo dos 3 primeiros (ordem
 * do podio); frame desde o inicio da cena. 0 ok, -1 sem asset/
 * frame fora da cadeia (usar fallback orbitando). */
int f6_award_cam_at(const F6AwardCam *c, u32 frame,
                    const s32 kart_pos[3][3], F6AwardCamFrame *out);

#endif
