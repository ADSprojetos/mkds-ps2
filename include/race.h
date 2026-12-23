/* race.h - corrida fase 2 MKDS-PS2: fisica KCL 60 Hz em fx32,
 * 7 bots por waypoints EPOI/NKM, checkpoints CPOI (volta/posicao),
 * drift/mini-turbo/snaking. Logica nativa em C (sem GS): roda igual
 * no EE e no host test em PC. Dados vem de race.mk2r (conversor,
 * da ROM do usuario): KCL reconstruido + EPOI/CPOI/OBJI/KTPJ em
 * unidades de modelo (mundo/16) fx32.
 *
 * Convencoes: yaw em radianos fx32, 0 = olhando p/ -Z, positivo =
 * esquerda (CCW de cima), igual mesh_camera_behind. Frente do kart:
 * (-sin(yaw), -cos(yaw)) em XZ. Spawn yaw 90 graus = frente +X. */
#ifndef MKDS_RACE_H
#define MKDS_RACE_H

#include <tamtypes.h>
#include "items.h"
#include "fase6.h"
#include "slipstream.h" /* front 7: vacuo/drafting */

typedef s32 fx32;
#define FX_ONE 4096
#define FX(x) ((fx32)((x) * 4096.0f))
#define FXF(x) ((float)(x) / 4096.0f)

#define RACE_KARTS 8
#define RACE_LAPS 3
#define RACE_MAX_KCL 4096
#define RACE_MAX_EPOI 512 /* fase 16 frente E (material Claude):
                             c02 tem EPOI=374, margem p/ 512;
                             epoi/epoi_values sao malloc,
                             map_pts do main usa a macro */
#define RACE_MAX_CPOI 128
#define RACE_MAX_OBJI 256
#define RACE_MAX_KTPJ 64

typedef struct {
    fx32 v[9];        /* 3 vertices fx32 (units of model) */
    s16 normal[3];    /* normal of the face (dir do prisma KCL), fx12 */
    u16 attr;         /* attribute KCL cru */
    u8 surface;       /* 0 track, 1 offroad, 2 wall */
    u8 group;         /* group of surface 0..11 (KCL kind->group) */
    fx32 minx, maxx, minz, maxz; /* bbox XZ p/ rejeicao fast */
    /* fase 13: prisma KCL reconstruido dos vertices+normal do
     * plano (o asset nao exporta as normais de borda do KCL):
     * [0] aresta v0->v1, [1] v2->v0, [2] v1->v2 (oposta a v0),
     * normais fx12 apontando p/ fora; third_offset fx12 mundo
     * (distancia da aresta oposta a v0 ao longo de [2]). */
    s16 edge_normal[3][3];
    s32 third_offset;
    /* fase 14: prisma KCL cru correspondente (trailer FX14):
     * prism_idx = indice em kcl_prism_x (-1 sem FX14/sem par);
     * raw_v = vertices fx12 mundo reconstruidos do prisma cru
     * (v0 = posicao original; v1/v2 pela formula do prisma). */
    s32 prism_idx;
    s32 raw_v[9];
} RaceTri;

typedef struct { fx32 pos[3]; fx32 radius; } RacePoint;
typedef struct { fx32 x1, z1, x2, z2; } RaceCheckpoint;
typedef struct { fx32 pos[3]; fx32 scale; u16 id; u16 pad; fx32 yaw_deg; } RaceObj;

/* Parametros fisicos originais de 1 kart (kartphysicalparam.bin da ROM,
 * convertido p/ unidades de modelo; ver converter.py). 50 linhas. */
typedef struct {
    fx32 radius, base_speed, accel, end_accel, end_ratio;
    fx32 drift_accel, drift_end_accel, drift_end_ratio, coast;
    fx32 turn_rate, drift_turn_rate, turn_step; /* rad/frame fx32 */
    s16 weight, mini_turbo_frames;
    fx32 pad;
    fx32 ease[12];         /* mSurfaceTurnedForwardEaseFactors */
    fx32 surf_factor[12];  /* mSurfaceSpeedLimitFactors */
} KartParams;

/* Trailer GHO1 do MK2R (fase 10 frente D; ausente em asset antigo,
 * loader cai p/ o comportamento anterior). Layout no converter.py. */
typedef struct { /* kartphysicalparam cru, fx12 mundo/unid. angle */
    s32 radius, up_extra, behind, base_speed, accel, end_accel;
    s32 drift_accel, drift_end_accel, turn_rate, drift_turn_rate;
    s32 turn_step;
} KartParamsX;
typedef struct { /* CourseMapCheckpoint: numero/slot/links/direcao */
    s16 number; u8 respawn_slot; u8 flags;
    s16 fwd_link, back_link;
    s32 dir_x, dir_z, sum_value;
} RaceCheckpointX;
typedef struct { /* CourseMapRespawn: rotacao complete + slot */
    fx32 rot_x_deg, rot_z_deg;
    u16 point_index, item_point_index; /* item 0xffff = without */
    s16 slot;                          /* -1 = record curto */
    u16 pad;
} RaceKtpjX;
typedef struct { /* KTPC: placement do canhao */
    fx32 pos[3]; fx32 rot_deg[3];
    s16 point_index; u16 key;
} RacePlacement;
typedef struct { /* CourseMapRow: rotacao/escala completas+settings */
    fx32 rot_x_deg, rot_z_deg, scale_y, scale_z;
    s16 group_index; s16 settings[8];
    u16 time_attack_flags; u16 pad; u16 pad2;
} RaceObjX;
typedef struct { u8 unk; u8 wraps; u16 entry_count; } RacePathGroup;
typedef struct { /* CourseMapGroupEntry (POIT) */
    fx32 pos[3];
    u8 entry_index; u8 flag_bit_on;
    s16 value, extra_value, cull_dot_limit;
} RacePoit;

/* Trailer FX14 do MK2R (fase 14 frente A; ausente em asset antigo,
 * loader cai p/ o comportamento anterior). Dados CRUS fx12 mundo
 * (sem o /16 do modelo): vertices/normais/prismas do KCL e
 * KTPS/KTPJ/CPOI do NKM, byte a byte da ROM. Layout no
 * converter.py. */
typedef struct { s32 pos[3]; } RaceKclPosX;  /* vertex KCL fx12 world */
typedef struct { s16 n[3]; } RaceKclNrmX;    /* normal KCL fx12 */
typedef struct { /* registro de prisma KCL original (ordem da ROM;
                    inclui os descartados na reconstrucao de tris[],
                    NAO e' paralelo a tris[]; validar indices) */
    u32 length;                              /* fx12 world */
    u16 pos_idx, dir_idx;
    u16 edge_a, edge_b, edge_c;              /* indices in kcl_nrm_x */
    u16 attr;                                /* attribute KCL cru */
} RaceKclPrismX;
typedef struct { /* KTPS/KTPJ cru: pos fx12 mundo, rot graus fx12
                    (rot[0]=X, rot[1]=Y/yaw, rot[2]=Z) */
    s32 pos[3]; s32 rot[3];
} RaceKtpRaw;
typedef struct { s32 x1, z1, x2, z2; } RaceCpoiRaw; /* fx12 world */

/* Trailer EPA1 do MK2R (fase 16 frente E; ausente em asset antigo,
 * loader cai p/ a heuristica de rota da frente C). Registro EPAT
 * cru do NKM, 12B byte a byte (CourseMapRoute da decompilacao):
 * rota = trecho contiguo de EPOI [first_entry, +entry_count);
 * next_routes/prev_routes = ate 3 rotas seguintes/anteriores
 * (255 = nenhuma; a ultima rota da volta nomeia a rota 0). */
typedef struct {
    u16 first_entry, entry_count;
    u8 next_routes[3], prev_routes[3];
    u8 lap_progress_base, unk;
} RaceEpat;

/* Trailer GRP1 do MK2R (fase 17 frente MapObj; ausente em asset
 * antigo, loader cai p/ extents conhecidos dos KindData por kind).
 * Linha crua do MapObj/grpconf.tbl do MainRace.carc (16B, da ROM
 * do usuario via conversor; nunca embutida no codigo): shapeKind
 * != 0 sobrescreve shape/extents do KindData do kind no original.
 * shape: 0 nenhum, 1 esfera, 2 cilindro, 3 cilindro rodado,
 * 4 caixa rodada, 5 hit test custom. ext em unidades mundo DS
 * (runtime: fx12 = ext<<12, multiplicado pela escala do OBJI). */
typedef struct {
    u16 kind, view_test_kind, view_radius, draw_distance;
    u16 shape_kind, extent_x, extent_y, extent_z;
} RaceGrpconfRow;

/* Trailer NKM1 do MK2R (fase 19 frente E; ausente em asset antigo,
 * loader cai p/ o comportamento anterior). Secoes do NKM que o
 * conversor nao exportava: CPAT (rotas de checkpoint), IPAT
 * (rotas de item), AREA (shapes: camera/missao/zona/point-link/
 * contagem MapObj) e o raio/link do IPOI. CPAT/IPAT reusam o
 * layout de rota do EPAT (RaceEpat, 12B crus); AREA e' o registro
 * CourseMapShape cru de 72B da decompilacao (pos/escala/eixos em
 * fx12 mundo, kind_param, point_index, shape_kind, camera_index,
 * kind). Sem CPAT o avanco de checkpoint segue sequencial; sem
 * IPAT a rota do casco segue IPOI em ordem (wrap). */
typedef struct {
    s32 pos[3];            /* fx12 world */
    s32 scale[3];
    s32 axis_x[3], axis_y[3], axis_z[3];
    u16 kind_param;
    s16 increase_limit;
    s16 point_index;
    u8 shape_kind;         /* 0 box, 1 cylinder */
    u8 camera_index;
    u8 kind;               /* 1 camera 2 end mission 3 zona
                              4 point-link 5 countdown MapObj */
    u8 pad[3];
} RaceArea;

typedef struct {
    RaceTri *tris; int tri_count;
    RacePoint *epoi; int epoi_count;
    int *epoi_next;        /* fase 16: proximo EPOI da rota dos
                              bots (1a opcao). Com EPA1: links EPAT
                              reais (frente E) -- dentro da rota
                              i+1; no ultimo ponto, o 1o ponto da
                              1a rota seguinte. Sem EPA1 (asset
                              antigo): heuristica da frente C --
                              EPOI vem em segmentos contiguos
                              (rotas alternativas) e seguir i+1
                              cego pulava p/ o inicio da rota
                              paralela; loader liga i+1 dentro do
                              segmento e, nas juncoes, o ponto
                              geometricamente a frente. */
    int *epoi_next_alt;    /* frente E: 3 proximos por ponto
                              (epoi_next_alt[i*3+j], -1 = vazio),
                              so com EPA1 valido; NULL sem. No
                              fim de rota com >1 rota seguinte o
                              bot sorteia uniforme entre elas,
                              como AdvancePointLinkCursor do
                              original (RANDOM_BELOW(nextCount)). */
    int *epoi_next_cnt;    /* front E: options validas by point
                              (1..3 with EPA1; NULL without) */
    int *epoi_prev;        /* frente E: EPOI anterior real (1a
                              opcao: i-1 na rota; no 1o ponto, o
                              ultimo da 1a rota anterior); so com
                              EPA1, NULL sem (recuperacao usa
                              i-1 cego como antes) */
    RaceEpat *epat; int epat_count; /* routes EPAT cruas (EPA1) */
    RaceGrpconfRow *grpconf; int grpconf_count; /* GRP1 (phase 17) */
    /* trailer NKM1 (phase 19 front E; NULL/0 in asset old) */
    RaceEpat *cpat; int cpat_count; /* routes of checkpoint (CPAT) */
    RaceEpat *ipat; int ipat_count; /* routes of item (IPAT) */
    RaceArea *area; int area_count; /* shapes AREA crus */
    int *ipoi_next;        /* next IPOI of the route do shell (1a
                              option; IPAT real or i+1 wrap) */
    int *ipoi_next_alt;    /* 3 options by point (as EPOI) */
    int *ipoi_next_cnt;
    int *itembox_obji;     /* fase 17: indice OBJI de cada itembox[]
                              (paralelo; p/ posicao movel do 201) */
    RaceCheckpoint *cpoi; int cpoi_count;
    RaceObj *obji; int obji_count;
    RacePoint *ktpj; int ktpj_count; /* pos + radius=yaw_deg */
    KartParams *params; int param_count;      /* MK2R v2 */
    RacePoint *ipoi; int ipoi_count;          /* route of item of the IA
        (IPOI/NKM): NOT sao as boxes -- phase 15F */
    RacePoint *itembox; int itembox_count;    /* caixas de item de
        verdade: OBJI id 101 (item_box) e 201 (group_item_box) da
        decompilacao (view_frustum.c); radius = escala do OBJI */
    /* phase 6 (MK2R v3, section F6; absent in assets antigos) */
    s16 *epoi_values;      /* 4 values by EPOI (drift of the IA) */
    F6AiParam ai_params[12]; /* lines kartAIparam of the track */
    int ai_param_count;
    int rank_time_frames[3]; /* ranktimeGP by cc (score GP) */
    int course_id;           /* COURSE_ID original or 0 */
    fx32 char_surf_factor;                    /* charphysicalparam[0] */
    /* fase 8 frente C: todas as linhas do charphysicalparam (o
     * conversor ja gravava todas no MK2R; o loader so lia a [0],
     * entao todo kart usava o fator do personagem 0). */
    fx32 char_surf[16];
    /* frente 2 (colisao kart-kart): peso do personagem, 2o s32 da
     * linha de 8B do charphysicalparam (mCharPhysicalParam[1] da
     * decompilacao); loader antes descartava. 0 = asset antigo. */
    s32 char_weight[16];
    int char_count;
    /* fog do STAG (phase 6 stage A, trailer FOG1 do MK2R) */
    int fog_enabled, fog_mode, fog_slope, fog_offset; /* offset = raw/512 */
    u32 fog_color_alpha;      /* color 555 bits0-14, alpha bits15-19 */
    int mirrored;             /* race_data_mirror_x already aplicado */
    /* trailer GHO1 (phase 10 front D; NULL/0 in asset old) */
    KartParamsX *params_x; int param_x_count;
    RaceCheckpointX *cpoi_x;   /* paralelo a cpoi[] */
    RaceKtpjX *ktpj_x;         /* paralelo a ktpj[] */
    RacePlacement *ktpc; int ktpc_count;
    RaceObjX *obji_x;          /* paralelo a obji[] */
    RacePathGroup *path; int path_count;
    RacePoit *poit; int poit_count;
    /* trailer FX14 (phase 14 front A; NULL/0 in asset old) */
    RaceKclPosX *kcl_pos_x; int kcl_pos_x_count;
    RaceKclNrmX *kcl_nrm_x; int kcl_nrm_x_count;
    RaceKclPrismX *kcl_prism_x; int kcl_prism_x_count;
    RaceKtpRaw *ktps_x; int ktps_x_count; /* spawn cru ([0]=race) */
    RaceKtpRaw *ktpj_r; int ktpj_r_count; /* paralelo a ktpj[] */
    RaceCpoiRaw *cpoi_r; int cpoi_r_count; /* paralelo a cpoi[] */
    fx32 spawn[3]; fx32 spawn_yaw_deg;
    fx32 bounds_min[3], bounds_max[3];
    void *grid;                /* grade espacial KCL (race.c, fase 5):
                                  chao/parede so testam triangulos da
                                  celula, nao os ~900 da pista 8x por
                                  subpasso de fisica */
    int valid;
} RaceData;

/* Valid race.mk2r in buf e mounts as structures (malloc). 0 ok. */
int race_data_load(RaceData *rd, const void *buf, u32 size);
void race_data_free(RaceData *rd);
/* Mirror geometrico (fase 6 etapa A): espelha o mundo em X (colisao,
 * waypoints, checkpoints, objetos, caixas, spawn, bounds) e reconstrói
 * a grade KCL. O desenho da pista usa matriz diag(-1,1,1) p/ casar com
 * o mundo espelhado; minimapa sai espelhado porque le estes dados.
 * Yaw espelhado: yaw' = -yaw (frente (-sin,-cos) -> (sin,-cos)). */
void race_data_mirror_x(RaceData *rd);
/* Floor sob (x,z) with y <= ymax+2: returns 1 e preenche y/surface. */
int race_ground(const RaceData *rd, fx32 x, fx32 z, fx32 ymax,
                fx32 *y_out, int *surface_out);
/* Group of surface 0..11 sob (x,z), -1 if nada. */
int race_ground_group(const RaceData *rd, fx32 x, fx32 z, fx32 ymax);
/* Frente 41: idem race_ground + normal unitaria do triangulo KCL
 * escolhido (p/ inclinar quem nao tem estado de fisica: fantasma
 * TT gravado so com pos/yaw e karts da cerimonia Award). Retorna
 * 0 sem chao (normal = up). Nao usar entre um race_ground da
 * fisica e a leitura dos last_ground_* dela: sobrescreve. */
int race_ground_normal(const RaceData *rd, fx32 x, fx32 z, fx32 ymax,
                       fx32 *y_out, float normal[3]);

/* Fase 19F: state machine explicita. Race.phase: PRERACE
 * (contagem; sem fisica/itens, so rev+MapObj) -> RACING (GO) ->
 * FINISHED (jogador cruzou; bots seguem). Kart.state: PRERACE ->
 * RACING <-> RESPAWNING (queda/kind10/11 ate pousar do drop
 * JGPT) -> FINISHED (volta > laps; sem caixa/uso de item).
 * Ordem deterministica do race_step (1/60): entradas de todos
 * (snapshot do inicio do frame) -> MapObj update -> fisica
 * jogador/bots -> MapObj collide -> rank -> itens (caixa/uso/
 * step/hits) -> rank final + estados. */
typedef enum {
    RACE_PHASE_PRERACE = 0, RACE_PHASE_RACING, RACE_PHASE_FINISHED
} RacePhase;
typedef enum {
    RACE_KART_PRERACE = 0, RACE_KART_RACING,
    RACE_KART_RESPAWNING, RACE_KART_FINISHED
} RaceKartState;

typedef struct {
    fx32 pos[3], vel[3];   /* units of model, by frame */
    fx32 yaw;              /* radianos fx32 */
    fx32 speed;            /* speed p/ front, unid/frame */
    int lap, checkpoint;   /* lap 1.., next checkpoint */
    int cp_number;         /* fase 19E: ultimo CPOI numerado (key)
                              cruzado, -1 = nenhum nesta volta */
    int cp_inorder;        /* fase 19E: maior numerado cruzado em
                              ordem estrita (EnterRaceProgressKart-
                              Checkpoint); volta so conta com ele
                              no ultimo numerado */
    int position;          /* 1..8 */
    int finished;
    u32 finish_frame;
    int dnf;               /* front 19: classificado without cruzar
                              (ENDED_NO_GOAL do original) */
    u32 dnf_est_frame;     /* tempo estimado do DNF (GP: decorrido/
                              progresso, teto 100 min; VS: decorrido) */
    int finish_cp_total;   /* cp_total to the cruzar (denominador do
                              progress p/ estimar DNF) */
    int drifting, drift_dir, drift_charge; /* mini-turbo: state 0..4 */
    int drift_tap_timer;   /* frames since o last toque contado */
    int hopping, prev_drift;
    fx32 speed_limit;      /* limit current (goes up in the hour, falls x0,951) */
    fx32 surf_factor_state;/* fator of surface suavizado */
    fx32 turn_rate_state;  /* taxa of giro perseguida (ease 0,40) */
    fx32 move_yaw;         /* direction do movement (ease of surface) */
    int boost_timer;
    int spin_timer;        /* atingido by shell */
    int hit_reaction;      /* ItemHitReaction (front 29) */
    int hit_reaction_total;/* duracao total of the reacao (age =
                              total - spin_timer) */
    int hit_reaction_dir;  /* sinal do spin (+1/-1, do turn_ratio) */
    int item;              /* legado HUD: 0 none, 1 mushroom, 2 shell */
    int item_id;           /* ITEM_* (19 = none) */
    int roulette_running, roulette_upper, roulette_lower, roulette_scroll;
    u32 events;            /* RACE_EV_* deste frame (audio/HUD) */
    int surface;           /* 0 track 1 offroad 2 ar */
    int surface_group;     /* 0..11 */
    int airborne;
    fx32 ground_y;         /* last floor pisado (respawn fast) */
    int air_frames;        /* frames seguidos without floor */
    int coll_cooldown;     /* frames until new corte of speed */
    int epoi_idx;          /* bots: waypoint target */
    fx32 skill;            /* legado (phase 6: not used; IA fiel) */
    fx32 grid_offset;      /* bots: deslocamento lateral no grid */
    int stuck_frames;      /* bots: frames almost stopped */
    fx32 bot_ref_x, bot_ref_z; /* fase 16: ancora anti-trava dos
                                  bots (deslocamento real, nao
                                  speed: encostado na parede o
                                  speed fica 0,31 e a posicao nao
                                  anda) */
    int bot_reverse_frames;    /* frente F: frames restantes de re
                                  de recuperacao (kart 0 via
                                  race_ai_input e IA de arena;
                                  bots de corrida teleportam) */
    int epoi_timer;        /* bots: frames no same waypoint */
    /* phase 6: IA fiel (fase6.h) */
    int table_index;       /* 1..8 rubber-band */
    int is_listed;         /* rival main (indices 1/2) */
    s32 ai_limit;          /* limit fx12 world DS (rubber-band) */
    s32 ai_turn_limit;     /* front 24: limit of turn fx12 world */
    s32 ai_turn_deg;       /* front 24: angle p/ o link, degrees fx12 */
    fx32 side_offset;      /* offset lateral dynamic (model) */
    int ai_drift_dir;      /* 0 without drift, +1 esq, -1 dir */
    int ai_charge_roll;    /* EPOI allows load */
    int ai_charge_won;     /* sorteio do frame 40 */
    int drift_frames;
    int last_drift_epoi;
    F6Recovery recovery;
    int item_hold_target;  /* frames segurando before of use */
    int item_held_seen;    /* last ITEM_* visto in the hand */
    int start_boost_level; /* 0 without boost of start */
    /* phase 8 front C (staff ghost deterministico): */
    int param_row;         /* line kartphysicalparam; -1 = Race */
    int char_row;          /* line charphysicalparam; -1 = [0] */
    fx32 rev_level;        /* mRevLevel fx12 of the start (0..0x1000) */
    int swing_timer;       /* heading swing by excesso of rev */
    fx32 swing_base_yaw;   /* yaw p/ where o swing returns */
    int mushrooms;         /* cogumelos of Time Trial remaining */
    /* fisica original (decompilacao ITCM/kart_motion+velocity): */
    fx32 turn_ratio;       /* mTurnRatio fx12 (-0x1000..0x1000) */
    fx32 drift_angle_rate; /* mDriftHeadingAnglePerFrame, rad fx32 */
    fx32 turn_angle;       /* mTurnAngle assinado, rad fx32 */
    fx32 eased_fwd[3];     /* mEasedTurnedForward (not normalizado) */
    fx32 ground_normal[3]; /* normal do floor current fx12 */
    int surface_kind;      /* KCL kind do floor current */
    int surface_variant;   /* KCL variant do floor current */
    fx32 jump_limit;       /* limit do jump pad (0 = none) */
    fx32 vel_len;          /* mVelocityLength do frame previous */
    int hop_dir;           /* direction escolhida no pulinho/ar */
    int boost_is_item;     /* boost current e' of mushroom (limit) */
    /* contact original (ApplyKartContact, phase 9): */
    fx32 hit_vel[3];       /* mHitVelocity: bounce somado a vel. */
    fx32 hit_factor;       /* mSpeedLimitHitFactor (0 = 1) */
    fx32 heading_rate;     /* mHeadingAnglePerFrame, rad fx32 */
    int was_contact;       /* tocando wall no frame previous */
    fx32 contact_nx, contact_nz; /* normal do contact more background */
    int contact_touch;     /* tocou wall in this frame */
    fx32 hop_start_yaw;    /* heading no start do pulinho */
    /* phase 10 front A (esfera/contato original): */
    fx32 prev_pos[3];      /* mPrevPos: position before of mover */
    int contact_kind;      /* KCL kind of the wall more funda */
    int contact_variant;   /* variant dessa wall */
    fx32 hit_vel_prev[3];  /* mPrevHitVelocity */
    fx32 hit_vel_prev2[3]; /* mPrevPrevHitVelocity (enters in the vel.) */
    int cannon;            /* voo do canhao (kind15 -> KTPC) */
    s32 pull_speed;        /* attractor kind17: fx12 world */
    fx32 pull_dir[3];      /* direction unitaria fx12 do attractor */
    /* fase 11 frente A: estado DS conjunto (kart_motion/velocity/
     * ground_contact/with_course). Quaternions fx12 (x,y,z,w);
     * rot_row = linhas da matriz de rotacao (0 lado, 1 up,
     * 2 frente) do frame anterior (AdvanceKartDrawState);
     * draw_pos = mDrawMatrixPos (pos final do frame anterior). */
    fx32 tilt_quat[4];     /* mTiltQuaternion */
    fx32 air_tilt_quat[4]; /* mAirTiltQuaternion (target do blend) */
    fx32 rot_row[3][3];    /* mRotationRow0/1/2 */
    fx32 draw_pos[3];      /* mDrawMatrixPos */
    fx32 quat_blend;       /* mQuaternionBlendFactor fx12 */
    fx32 ground_factor;    /* mSpeedLimitGroundFactor fx12 */
    fx32 fwd[3];           /* mForward */
    fx32 turned_fwd[3];    /* mTurnedForward */
    fx32 signed_turned_fwd[3]; /* mSignedTurnedForward */
    fx32 push_vel[3];      /* mCollisionPushVelocity (model) */
    fx32 point_motion[3];  /* mPointMotion (model) */
    fx32 vel_scale;        /* mVelocityScaleFactor fx12 */
    fx32 vel_dir[3];       /* mVelocityDirection fx12 */
    int air_tilt_angle;    /* mAirTiltAngle (units u16) */
    int ds_init;           /* state DS inicializado (spawn) */
    fx32 contact_normal[3];/* normal 3D do contact (secondNormal) */
    int course_hit_timer;  /* mCourseHitTimer */
    int landing_timer;     /* mLandingTimer */
    fx32 hop_start_fwd[3]; /* mHopStartForward */
    fx32 hop_start_up[3];  /* mHopStartUp */
    fx32 turn_goal;        /* mTurnHeadingAnglePerFrameGoal, rad fx32 */
    int drift_armed;       /* KART_MOTION_DRIFT_ARMED */
    int boost_floor;       /* KART_DRIVE_BOOST_SPEED_FLOOR (kind18) */
    int attractor_on;      /* KART_EFFECT_ATTRACTOR + pull active */
    /* fase 12 frente A: estado DS sem truncamento (D1 params fx12
     * mundo do trailer GHO1 + giro/heading em unidades u16/volta).
     * Os campos legados (speed/yaw/turn_angle em rad fx32 modelo)
     * sao sincronizados a partir destes quando os toggles DS12_*
     * do race.c estao ligados; escrita externa nos legados e'
     * detectada e reancora o estado preciso. */
    s32 speed_x;           /* mForwardSpeed fx12 world */
    s32 speed_limit_x;     /* mSpeedLimit fx12 world */
    s32 vel_len_x;         /* mVelocityLength fx12 world */
    int heading_x;         /* mHeadingAngle+32768 (unid./volta,
                              sinal do yaw: + = left) */
    s32 turn_goal_x;       /* mTurnHeadingAnglePerFrameGoal unid. */
    s32 turn_rate_x;       /* mTurnHeadingAnglePerFrame unid. */
    s32 turn_angle_x;      /* mTurnAngle unid., sinal nosso
                              (+ = drift p/ left) */
    s32 drift_rate_x;      /* mDriftHeadingAnglePerFrame unid. */
    s32 heading_rate_x;    /* mHeadingAnglePerFrame unid. */
    fx32 ease_factor;      /* mTurnedForwardEaseFactor fx12 */
    int respawn_wait;      /* frames in the wait of respawn (D2) */
    int respawn_slot;      /* mRespawnSlot (-1 = none) */
    fx32 respawn_vel_scale;/* mRespawnWaitVelocityScale fx12 */
    int respawn_fall;      /* KART_DRIVE_RESPAWN_FALL (kind10/11) */
    int respawn_slow_stop; /* KART_DRIVE_SLOWING_STOP (kind10) */
    int respawn_landing;   /* KART_DRIVE_RESPAWN_LANDING (drop) */
    int sink_frames;       /* mSinkFrames (drop -0x19a/f, 65f) */
    int respawn_water;     /* kind11 variant 0/1: gravidade 0 */
    s32 vert_x;            /* mVerticalSpeed fx12 world */
    int ds12_sync;         /* state preciso inicializado */
    /* fase 13 frente A: posicao/velocidade subpixel fx12 mundo
     * (mPos/mVelocity do DS; modelo fx = mundo>>4). pos[]/vel[]
     * legados sao pos_x>>4/vel_x>>4; escrita externa em pos[]
     * reancora o eixo (snap de chao/teleporte mandam). */
    s32 pos_x[3];          /* mPos fx12 world */
    s32 prev_pos_x[3];     /* mPrevPos fx12 world */
    s32 vel_x[3];          /* mVelocity fx12 world (y = total) */
    int pos_x_sync;        /* pos_x inicializado */
    /* phase 19F */
    int state;             /* RaceKartState */
    int cp_total;          /* checkpoints cruzados (monotonico;
                              rank usa lap/cp_total/-dist, nao o
                              indice que volta a 0 no ramo) */
    int bullet_prev;       /* bullet ativo no frame anterior
                              (reancora o cursor EPOI na entrada) */
    int respawn_streak;    /* frente 9: respawns seguidos sem
                              avancar checkpoint (loop de queda) */
    int respawn_streak_cp; /* checkpoint do streak (-1 = none) */
    int item_variant;      /* variant a/b/c do kart p/ roulette
                              (0 neutro; main can setar 1/2) */
    /* frente 7: slipstream (mAhead* do original; ver
     * slipstream.h) + timer de contato kart-kart p/ faisca */
    SlipState ahead;
    int kart_contact_timer; /* frames since batida kart-kart */
} RaceKart;

/* Frente 41 (inclinacao no terreno): linhas de orientacao VISUAL
 * do kart (0 lado, 1 up, 2 frente), as mesmas mRotationRow0/1/2
 * que a fisica ja mantem (tilt quaternion suavizado rumo a
 * normal do chao KCL x heading, ds_orientation) e que o original
 * usa na mDrawMatrix (AdvanceKartDrawState). O desenho usava so
 * o yaw: kart reto em rampa/banking. Retorna 1 com tilt; 0 =
 * fallback reto pelo yaw (rot_row ainda nao inicializado/degene-
 * rado, ex. antes do 1o tick). Jogador e bots: mesmo caminho. */
int race_kart_visual_rows(const RaceKart *k, float row[3][3]);
/* Linhas a partir de yaw + normal do chao (fantasma/Award, sem
 * tilt_quat): frente projetada no plano da normal, up = normal.
 * Normal degenerada/virada p/ baixo (underside, parede vertical
 * kind15) ou frente paralela a normal -> reto pelo yaw (0). */
int race_rows_from_yaw_normal(float yaw, const float normal[3],
                              float row[3][3]);

#define RACE_END_FIELD  0
#define RACE_END_WINNER 1
#define RACE_END_NONE   2
/* frente 19: graca apos o 1o terminar / teto absoluto (frames
 * 60 Hz). O original nao tem timer pos-1o no GP (espera o
 * humano; so o Wi-Fi corta em 5 min) -- salvaguarda do port
 * p/ bot travado/jogador parado nao travar a corrida. */
#define RACE_END_AFTER_FIRST_FRAMES (180 * 60)
#define RACE_END_ABSOLUTE_FRAMES    (600 * 60)
#define RACE_DNF_CAP_FRAMES         0x57e40 /* 100 min, original */
#define RACE_EV_HOP        0x01
#define RACE_EV_DRIFT_READY 0x02
#define RACE_EV_BOOST      0x04
#define RACE_EV_COLLISION  0x08
#define RACE_EV_ITEM       0x10
#define RACE_MAX_IPOI 256 /* fase 19 frente E: IPOI real vai ate
                             128 (t13); o teto 64 descartava a rota
                             de item inteira em 15/32 pistas */

/* ---- Fase 17 frente MapObj: estado dos objetos do curso ----
 * Movimento por path (GroupFollower da decompilacao: Bezier cubica
 * por segmento PATH/POIT, ping-pong ou wrap) e IA dos kinds
 * moveis, colisao kart x MapObj (shape/extents do grpconf ou do
 * KindData, tabelas de resposta por centena/efeito) e pools dos
 * projeteis/criaturas gerados (basabasa, teresa, cuspe do pakkun,
 * NsKiller2, fireball do sol). Posicoes internas em fx12 MUNDO DS
 * (modelo = mundo>>4), como o original; rot_deg/scale/alpha sao o
 * visual final p/ o main desenhar (scene SCENE_MAPOBJ_STATE).
 * Instancia por OBJI (mesma ordem de rd.obji, ate RACE_MAX_OBJI);
 * kind sem logica = estatico na posicao do OBJI. */
#define RACE_MAPOBJ_POOL_BASABASA 32
#define RACE_MAPOBJ_POOL_TERESA 40
#define RACE_MAPOBJ_POOL_SPIT 8
#define RACE_MAPOBJ_POOL_NSKILLER 4
#define RACE_MAPOBJ_POOL_SUNFIRE 16
typedef struct {
    int kind;              /* kind OBJI */
    int obji;              /* index in rd.obji */
    int active;            /* has logica/estado (senao static) */
    int disabled;          /* not colide (flag DISABLED do DS) */
    int visible;           /* draw (parked/sumido = 0) */
    int collidable;        /* push-out posicional (mCollidable) */
    int shape;             /* shape resolvido 0..5 */
    s32 extent[3];         /* extents fx12 world (with scale) */
    s32 pos[3];            /* center fx12 world */
    s32 prev_pos[3];
    s32 step[3];           /* mPosStep fx12 mundo/frame */
    float rot_deg[3];      /* rotacao visual final (degrees) */
    float scale[3];        /* scale visual final */
    int alpha;             /* 0..31 (31 = opaque) */
    int state;             /* state internal do kind */
    int timer;             /* timer generic do kind */
    int hit_mask;          /* karts that already dispararam o callback */
    int kart_timer[8];     /* cooldown by kart (bound/flipper/...) */
    /* follower of path (GroupFollower) */
    int group;             /* group PATH or -1 */
    int group_start;       /* 1o POIT do group */
    int entry_count, wraps, seg_count;
    int seg;               /* segment current */
    int forward;           /* sentido do follower */
    int from_entry, to_entry; /* indices locais no group */
    s32 progress;          /* fx24: 0..0x1000000 no segment */
    s32 prog_step;         /* fx24/frame */
    s32 speed;             /* speed fx12 mundo/frame */
    s32 seg_pts[4][3];     /* Bezier do segment, fx12 world */
    s32 prog_len, inv_len; /* curveLength / inverso fx12 */
    s32 base_speed;        /* WithSpeeds: speed base */
    int speed_percent;     /* WithSpeeds: percentual settings */
    s32 from_speed, to_speed; /* WithSpeeds: velocidades in the pontas */
    /* auxiliares by kind (reusados; see race.c) */
    s32 aux[8];
    s32 aux_pos[3];        /* centro/base/posicao target fx12 world */
    s32 aux_vel[3];
    int aux_timer[4];
    float aux_f[4];        /* alturas/escalas visuais of partes */
    /* front 21: pecas do sanbo espalhadas (sanbo_launch.c) */
    s32 piece_pos[4][3];   /* fx12 world */
    s32 piece_vel[4][3];
    s32 piece_rot[4];      /* angle Z u16 DS */
    s32 piece_rot_step[4];
} RaceMapObj;
/* Projetil/criatura of pool (without OBJI own). */
typedef struct {
    int kind;              /* 415 basabasa, 315 teresa, 427 spit,
                              418 ns_killer2, 430 sun fireball */
    int active;
    int disabled;
    int state, timer;
    s32 pos[3], step[3];   /* fx12 world */
    s32 vel[3];
    float rot_deg[3];
    float scale[3];
    int alpha;
    int hit_mask;
    int owner;             /* index do MapObj gerador or -1 */
    s32 aux[6];
    int follower_group;    /* spit: group PATH seguido */
    int follower_seg, follower_forward;
    int follower_from, follower_to;
    s32 follower_progress, follower_step, follower_speed;
    s32 seg_pts[4][3];
    s32 prog_len, inv_len;
    int group_start, entry_count, wraps, seg_count;
} RaceMapObjPool;

typedef struct {
    const RaceData *data;
    RaceKart karts[RACE_KARTS];
    int cc;                /* 50, 100 or 150 (scale do limit original) */
    int active_karts;      /* 1..8 (TT=1, Battle/VS configuravel) */
    int laps;              /* laps (default 3; Battle=99) */
    int items_enabled;     /* boxes OBJI 101/201 ligadas */
    int shell_hit_kart;    /* last kart atingido by the shell (-1) */
    int param_row;         /* line do kartphysicalparam (0 = default) */
    int ipoi_timer[RACE_MAX_IPOI]; /* respawn das caixas: contagem
        regressiva 128..0 (original: framesSinceHit 0..128, some
        ate 64, fade 64..128, colide de novo apos 96) */
    struct { int active; fx32 pos[3], vel[3]; int life; } shell;
    ItemsState items;      /* items completos + roulette (phase 5) */
    int item_events;       /* ITEM_EV_* do frame (audio/HUD) */
    int item_table;        /* ItemTableKind (main define by mode) */
    /* phase 6 */
    int ai_difficulty;     /* F6_AI_* (GP: by cc; VS: rule) */
    int ai_is_gp;
    int gp_points[8];      /* p/ table indices no GP (0 = 1a race) */
    u32 ai_rng;
    int score_first_frames, score_mini_turbos, score_item_hits;
    int score_surface, score_contacts, score_mapobj, score_respawns;
    int score_start_boost;
    const u8 *staff_ghost; /* buffer ghost_*.bin (asset external) */
    u32 staff_ghost_size;
    int staff_ghost_kart;  /* kart controlado by the ghost (-1) */
    int staff_ghost_ready; /* attach already aplicado (params/spawn) */
    int staff_ghost_prev_keys; /* teclas do frame previous (-1) */
    int player_prev_item;  /* edge do button of item do player */
    u32 frame;             /* frames since o GO (60 Hz) */
    int countdown;         /* frames until o GO (180 = 3 s) */
    /* phase 17 front MapObj */
    RaceMapObj mapobj[RACE_MAX_OBJI];
    int mapobj_count;
    RaceMapObjPool pool_basabasa[RACE_MAPOBJ_POOL_BASABASA];
    RaceMapObjPool pool_teresa[RACE_MAPOBJ_POOL_TERESA];
    RaceMapObjPool pool_spit[RACE_MAPOBJ_POOL_SPIT];
    RaceMapObjPool pool_nskiller[RACE_MAPOBJ_POOL_NSKILLER];
    RaceMapObjPool pool_sunfire[RACE_MAPOBJ_POOL_SUNFIRE];
    u32 mapobj_rng;        /* RNG proprio dos MapObj (original tem
                              GetMapObjectRandom separado do da IA) */
    u32 mapobj_frame;      /* frames de update MapObj (inclui a
                              contagem: objetos se movem na largada) */
    int mapobj_bob_angle;  /* angle global do bob of the box 201 */
    int player_finished;
    u32 player_finish_frame;
    /* frente 19: fim de corrida sem depender do jogador.
     * end_rule: 0 campo (GP/VS: encerra quando so resta 1 sem
     * terminar -- condicao do VS original --, 180 s apos o 1o
     * a terminar, ou teto absoluto de 10 min), 1 vencedor
     * (VS Win Count original: 1o a terminar encerra), 2 nenhum
     * (TT/Battle/missao tem fim proprio). race_over congela a
     * classificacao: quem nao cruzou vira DNF por progresso. */
    int end_rule;
    int race_over;
    u32 race_over_frame;
    u32 first_finish_frame; /* 0 = ninguem finished still */
    int phase;             /* RacePhase (phase 19F) */
    int battle_item_rank[8]; /* fase 19F: rank 1..3 Battle p/
                              roleta (modes seta; 0 = deriva da
                              posicao clamp 1..3) */
} Race;

/* Entry do player 1x/frame (DualShock 2 already mapeado by the runtime). */
typedef struct {
    fx32 steer;            /* -4096..4096, + = left */
    s8 steer_pressed;      /* edge: -1 right, +1 left, 0 nothing */
    s8 tilt;               /* vertical no ar: +1 up, -1 down */
    u8 accel, brake, drift, item_use;
} RaceInput2;

/* Olho da camera atras do kart sem atravessar parede/chao (fase 5):
 * tenta dist/height pedidos e encurta a distancia ate o segmento
 * kart->olho nao cruzar parede KCL, o olho ficar fora do raio das
 * paredes e acima do chao. Retorna a distancia usada; eye_out em
 * unidades de modelo. Integrar com mesh_camera_behind_eye. */
float race_camera_eye(const RaceData *rd, const float kart_pos[3],
                      float kart_yaw, float dist, float height,
                      float eye_out[3]);
/* Progresso continuo p/ posicao/minimapa (volta*checkpoints+fracao);
 * maior = mais a frente. Exposto p/ HUD/teste. */
float race_kart_progress(const Race *race, const RaceKart *k);
/* StartKartBoost da decompilacao (fase 19F): turbo_frames =
 * max(atual, novo), nunca soma; is_item (cogumelo/painel/largada)
 * so LIGA a flag -- mini-turbo nao desliga, e e isso que faz o
 * PRB (MT liberado com boost de item ativo mantem o limite da
 * base cheia no offroad ate o timer acabar). Nao liga em
 * respawn/killer. Retorna 1 se ligou. */
int race_boost_start(Race *race, int kart_idx, int frames, int is_item);

/* Camera chase anti-chicote (fase 19F, host-testavel; o main
 * troca o bloco cam_eye por isto). yaw_visual = heading do kart
 * (com turn_angle/snaking); yaw_camera = direcao suavizada da
 * camera, separada: persegue move_yaw com deadzone (snaking nao
 * balanca a camera), offset de drift 5..12 graus, re sem flip
 * de 180, lerp independente de dt (alpha=1-(1-k)^dt_frames,
 * k=0x11f/4096 XZ e 0x11f>>9 Y do UpdateChaseCameraPos),
 * olho encurtado por raycast KCL (race_camera_eye) e look-ahead
 * proporcional a velocidade. dt_frames = frames de 1/60. */
typedef struct {
    float eye[3], look[3], prev_kart[3];
    float yaw_visual, yaw_camera, drift_offset_deg, dist_scale;
    int initialized;
} RaceCamera;
void race_camera_init(RaceCamera *cam, const float kart_pos[3],
                      float kart_yaw, float dist, float height);
void race_camera_step(RaceCamera *cam, const RaceData *rd,
                      const float kart_pos[3], float yaw_visual,
                      float move_yaw, float speed, int drifting,
                      int drift_dir, float dist, float height,
                      float dt_frames);

/* Posiciona 8 karts no grid behind do spawn (KTPS), countdown regressiva. */
void race_start(Race *race, const RaceData *data);
/* Score GP da corrida do jogador (fase 6, contadores do race.c +
 * rank_time do asset). engine 0/1/2 = 50/100/150cc. */
int race_gp_score(const Race *race, int engine);
/* Entry a partir of the teclas of a staff ghost (bits DS). */
void race_input_from_ghost_keys(int keys, RaceInput2 *in);
/* Fase 8 frente C: anexa o staff ghost ao kart dado aplicando o
 * que a reproducao original faz (decompilacao): personagem/kart do
 * header viram as linhas de kartphysicalparam/charphysicalparam,
 * largada no ponto KTPS do Time Trial (o mesmo do jogador, nao o
 * slot do grid GP), 3 cogumelos de TT e teclas alinhadas a
 * contagem (frame 0 do ghost = inicio da contagem, GO = frame
 * 180). Retorna 0 ok, -1 ghost/kart invalido. Se o main so setar
 * staff_ghost/staff_ghost_size/staff_ghost_kart (como hoje), o
 * race_step chama isto sozinho no primeiro frame. */
int race_staff_ghost_attach(Race *race, const u8 *buf, u32 size,
                            int kart_idx);
/* Identidade fisica de um kart (linhas dos .bin da ROM): p/ o main
 * passar o kart/personagem escolhidos do jogador (e dos bots).
 * kart_row 0..param_count-1, char_row 0..char_count-1; -1 mantem. */
void race_set_kart_identity(Race *race, int kart_idx, int kart_row,
                            int char_row);
/* Coloca um kart no ponto de largada KTPS (Time Trial/missao solo
 * no original: offset lateral 0x800 fx12 mundo = 0,03 unid. de
 * modelo, ignorado). P/ o jogador largar junto do ghost no TT. */
void race_place_kart_at_spawn(Race *race, int kart_idx);
/* Cogumelos de Time Trial (original: 3 p/ jogador e ghost). Com
 * items_enabled=0 o botao de item consome daqui (boost 90 frames,
 * KART_KINOKO_BOOST_FRAMES). */
void race_set_time_trial_mushrooms(Race *race, int kart_idx, int n);
/* A step of 1/60 s: player + 7 bots, fisica/colisao/checkpoints. */
void race_step(Race *race, const RaceInput2 *in);
/* Entrada que a IA dos bots geraria p/ o kart kart_idx (0..7),
 * fase 16 frente F (material Claude rodada 1). P/ o autopilot do
 * tracks_host_test dirigir o jogador com a IA real em vez do
 * volante proporcional antigo. Efeitos colaterais iguais aos do
 * bot_input interno (cursor EPOI, recuperacao, sorteios), EXCETO
 * os teleportes de recuperacao (anti-trava/F6_REC_RESPAWN), que
 * nao valem p/ o kart 0: jogador humano nao teleporta e o teste
 * nao pode mascarar pista travada. O jogo nao chama isto (bots
 * usam bot_input direto), entao fisica/comportamento nao mudam. */
void race_ai_input(Race *race, int kart_idx, RaceInput2 *in);
/* Fase 17 frente MapObj: kind desenhado a partir de
 * race.mapobj/pools (main pula a lista anim/estatica dele). */
int race_mapobj_kind_draws_from_state(int kind);

#endif
