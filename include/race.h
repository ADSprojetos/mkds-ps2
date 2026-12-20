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
    fx32 v[9];        /* 3 vertices fx32 (unidades de modelo) */
    s16 normal[3];    /* normal da face (dir do prisma KCL), fx12 */
    u16 attr;         /* atributo KCL cru */
    u8 surface;       /* 0 pista, 1 offroad, 2 parede */
    u8 group;         /* grupo de superficie 0..11 (KCL kind->grupo) */
    fx32 minx, maxx, minz, maxz; /* bbox XZ p/ rejeicao rapida */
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
typedef struct { /* kartphysicalparam cru, fx12 mundo/unid. angulo */
    s32 radius, up_extra, behind, base_speed, accel, end_accel;
    s32 drift_accel, drift_end_accel, turn_rate, drift_turn_rate;
    s32 turn_step;
} KartParamsX;
typedef struct { /* CourseMapCheckpoint: numero/slot/links/direcao */
    s16 number; u8 respawn_slot; u8 flags;
    s16 fwd_link, back_link;
    s32 dir_x, dir_z, sum_value;
} RaceCheckpointX;
typedef struct { /* CourseMapRespawn: rotacao completa + slot */
    fx32 rot_x_deg, rot_z_deg;
    u16 point_index, item_point_index; /* item 0xffff = sem */
    s16 slot;                          /* -1 = registro curto */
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
typedef struct { s32 pos[3]; } RaceKclPosX;  /* vertice KCL fx12 mundo */
typedef struct { s16 n[3]; } RaceKclNrmX;    /* normal KCL fx12 */
typedef struct { /* registro de prisma KCL original (ordem da ROM;
                    inclui os descartados na reconstrucao de tris[],
                    NAO e' paralelo a tris[]; validar indices) */
    u32 length;                              /* fx12 mundo */
    u16 pos_idx, dir_idx;
    u16 edge_a, edge_b, edge_c;              /* indices em kcl_nrm_x */
    u16 attr;                                /* atributo KCL cru */
} RaceKclPrismX;
typedef struct { /* KTPS/KTPJ cru: pos fx12 mundo, rot graus fx12
                    (rot[0]=X, rot[1]=Y/yaw, rot[2]=Z) */
    s32 pos[3]; s32 rot[3];
} RaceKtpRaw;
typedef struct { s32 x1, z1, x2, z2; } RaceCpoiRaw; /* fx12 mundo */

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
    int *epoi_next_cnt;    /* frente E: opcoes validas por ponto
                              (1..3 com EPA1; NULL sem) */
    int *epoi_prev;        /* frente E: EPOI anterior real (1a
                              opcao: i-1 na rota; no 1o ponto, o
                              ultimo da 1a rota anterior); so com
                              EPA1, NULL sem (recuperacao usa
                              i-1 cego como antes) */
    RaceEpat *epat; int epat_count; /* rotas EPAT cruas (EPA1) */
    RaceGrpconfRow *grpconf; int grpconf_count; /* GRP1 (fase 17) */
    int *itembox_obji;     /* fase 17: indice OBJI de cada itembox[]
                              (paralelo; p/ posicao movel do 201) */
    RaceCheckpoint *cpoi; int cpoi_count;
    RaceObj *obji; int obji_count;
    RacePoint *ktpj; int ktpj_count; /* pos + radius=yaw_deg */
    KartParams *params; int param_count;      /* MK2R v2 */
    RacePoint *ipoi; int ipoi_count;          /* rota de item da IA
        (IPOI/NKM): NAO sao as caixas -- fase 15F */
    RacePoint *itembox; int itembox_count;    /* caixas de item de
        verdade: OBJI id 101 (item_box) e 201 (group_item_box) da
        decompilacao (view_frustum.c); radius = escala do OBJI */
    /* fase 6 (MK2R v3, secao F6; ausente em assets antigos) */
    s16 *epoi_values;      /* 4 valores por EPOI (drift da IA) */
    F6AiParam ai_params[12]; /* linhas kartAIparam da pista */
    int ai_param_count;
    int rank_time_frames[3]; /* ranktimeGP por cc (score GP) */
    int course_id;           /* COURSE_ID original ou 0 */
    fx32 char_surf_factor;                    /* charphysicalparam[0] */
    /* fase 8 frente C: todas as linhas do charphysicalparam (o
     * conversor ja gravava todas no MK2R; o loader so lia a [0],
     * entao todo kart usava o fator do personagem 0). */
    fx32 char_surf[16];
    int char_count;
    /* fog do STAG (fase 6 etapa A, trailer FOG1 do MK2R) */
    int fog_enabled, fog_mode, fog_slope, fog_offset; /* offset = raw/512 */
    u32 fog_color_alpha;      /* cor 555 bits0-14, alpha bits15-19 */
    int mirrored;             /* race_data_mirror_x ja aplicado */
    /* trailer GHO1 (fase 10 frente D; NULL/0 em asset antigo) */
    KartParamsX *params_x; int param_x_count;
    RaceCheckpointX *cpoi_x;   /* paralelo a cpoi[] */
    RaceKtpjX *ktpj_x;         /* paralelo a ktpj[] */
    RacePlacement *ktpc; int ktpc_count;
    RaceObjX *obji_x;          /* paralelo a obji[] */
    RacePathGroup *path; int path_count;
    RacePoit *poit; int poit_count;
    /* trailer FX14 (fase 14 frente A; NULL/0 em asset antigo) */
    RaceKclPosX *kcl_pos_x; int kcl_pos_x_count;
    RaceKclNrmX *kcl_nrm_x; int kcl_nrm_x_count;
    RaceKclPrismX *kcl_prism_x; int kcl_prism_x_count;
    RaceKtpRaw *ktps_x; int ktps_x_count; /* spawn cru ([0]=corrida) */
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

/* Valida race.mk2r em buf e monta as estruturas (malloc). 0 ok. */
int race_data_load(RaceData *rd, const void *buf, u32 size);
void race_data_free(RaceData *rd);
/* Mirror geometrico (fase 6 etapa A): espelha o mundo em X (colisao,
 * waypoints, checkpoints, objetos, caixas, spawn, bounds) e reconstrói
 * a grade KCL. O desenho da pista usa matriz diag(-1,1,1) p/ casar com
 * o mundo espelhado; minimapa sai espelhado porque le estes dados.
 * Yaw espelhado: yaw' = -yaw (frente (-sin,-cos) -> (sin,-cos)). */
void race_data_mirror_x(RaceData *rd);
/* Chao sob (x,z) com y <= ymax+2: retorna 1 e preenche y/surface. */
int race_ground(const RaceData *rd, fx32 x, fx32 z, fx32 ymax,
                fx32 *y_out, int *surface_out);
/* Grupo de superficie 0..11 sob (x,z), -1 se nada. */
int race_ground_group(const RaceData *rd, fx32 x, fx32 z, fx32 ymax);

typedef struct {
    fx32 pos[3], vel[3];   /* unidades de modelo, por frame */
    fx32 yaw;              /* radianos fx32 */
    fx32 speed;            /* velocidade p/ frente, unid/frame */
    int lap, checkpoint;   /* volta 1.., proximo checkpoint */
    int position;          /* 1..8 */
    int finished;
    u32 finish_frame;
    int drifting, drift_dir, drift_charge; /* mini-turbo: estado 0..4 */
    int drift_tap_timer;   /* frames desde o ultimo toque contado */
    int hopping, prev_drift;
    fx32 speed_limit;      /* limite atual (sobe na hora, cai x0,951) */
    fx32 surf_factor_state;/* fator de superficie suavizado */
    fx32 turn_rate_state;  /* taxa de giro perseguida (ease 0,40) */
    fx32 move_yaw;         /* direcao do movimento (ease de superficie) */
    int boost_timer;
    int spin_timer;        /* atingido por casco */
    int item;              /* legado HUD: 0 nenhum, 1 cogumelo, 2 casco */
    int item_id;           /* ITEM_* (19 = nenhum) */
    int roulette_running, roulette_upper, roulette_lower, roulette_scroll;
    u32 events;            /* RACE_EV_* deste frame (audio/HUD) */
    int surface;           /* 0 pista 1 offroad 2 ar */
    int surface_group;     /* 0..11 */
    int airborne;
    fx32 ground_y;         /* ultimo chao pisado (respawn rapido) */
    int air_frames;        /* frames seguidos sem chao */
    int coll_cooldown;     /* frames ate novo corte de velocidade */
    int epoi_idx;          /* bots: waypoint alvo */
    fx32 skill;            /* legado (fase 6: nao usado; IA fiel) */
    fx32 grid_offset;      /* bots: deslocamento lateral no grid */
    int stuck_frames;      /* bots: frames quase parado */
    fx32 bot_ref_x, bot_ref_z; /* fase 16: ancora anti-trava dos
                                  bots (deslocamento real, nao
                                  speed: encostado na parede o
                                  speed fica 0,31 e a posicao nao
                                  anda) */
    int bot_reverse_frames;    /* frente F: frames restantes de re
                                  de recuperacao (kart 0 via
                                  race_ai_input e IA de arena;
                                  bots de corrida teleportam) */
    int epoi_timer;        /* bots: frames no mesmo waypoint */
    /* fase 6: IA fiel (fase6.h) */
    int table_index;       /* 1..8 rubber-band */
    int is_listed;         /* rival principal (indices 1/2) */
    s32 ai_limit;          /* limite fx12 mundo DS (rubber-band) */
    fx32 side_offset;      /* offset lateral dinamico (modelo) */
    int ai_drift_dir;      /* 0 sem drift, +1 esq, -1 dir */
    int ai_charge_roll;    /* EPOI permite carga */
    int ai_charge_won;     /* sorteio do frame 40 */
    int drift_frames;
    int last_drift_epoi;
    F6Recovery recovery;
    int item_hold_target;  /* frames segurando antes de usar */
    int item_held_seen;    /* ultimo ITEM_* visto na mao */
    int start_boost_level; /* 0 sem boost de largada */
    /* fase 8 frente C (staff ghost deterministico): */
    int param_row;         /* linha kartphysicalparam; -1 = Race */
    int char_row;          /* linha charphysicalparam; -1 = [0] */
    fx32 rev_level;        /* mRevLevel fx12 da largada (0..0x1000) */
    int swing_timer;       /* heading swing por excesso de rev */
    fx32 swing_base_yaw;   /* yaw p/ onde o swing retorna */
    int mushrooms;         /* cogumelos de Time Trial restantes */
    /* fisica original (decompilacao ITCM/kart_motion+velocity): */
    fx32 turn_ratio;       /* mTurnRatio fx12 (-0x1000..0x1000) */
    fx32 drift_angle_rate; /* mDriftHeadingAnglePerFrame, rad fx32 */
    fx32 turn_angle;       /* mTurnAngle assinado, rad fx32 */
    fx32 eased_fwd[3];     /* mEasedTurnedForward (nao normalizado) */
    fx32 ground_normal[3]; /* normal do chao atual fx12 */
    int surface_kind;      /* KCL kind do chao atual */
    int surface_variant;   /* KCL variant do chao atual */
    fx32 jump_limit;       /* limite do jump pad (0 = nenhum) */
    fx32 vel_len;          /* mVelocityLength do frame anterior */
    int hop_dir;           /* direcao escolhida no pulinho/ar */
    int boost_is_item;     /* boost atual e' de cogumelo (limite) */
    /* contato original (ApplyKartContact, fase 9): */
    fx32 hit_vel[3];       /* mHitVelocity: bounce somado a vel. */
    fx32 hit_factor;       /* mSpeedLimitHitFactor (0 = 1) */
    fx32 heading_rate;     /* mHeadingAnglePerFrame, rad fx32 */
    int was_contact;       /* tocando parede no frame anterior */
    fx32 contact_nx, contact_nz; /* normal do contato mais fundo */
    int contact_touch;     /* tocou parede neste frame */
    fx32 hop_start_yaw;    /* heading no inicio do pulinho */
    /* fase 10 frente A (esfera/contato original): */
    fx32 prev_pos[3];      /* mPrevPos: posicao antes de mover */
    int contact_kind;      /* KCL kind da parede mais funda */
    int contact_variant;   /* variant dessa parede */
    fx32 hit_vel_prev[3];  /* mPrevHitVelocity */
    fx32 hit_vel_prev2[3]; /* mPrevPrevHitVelocity (entra na vel.) */
    int cannon;            /* voo do canhao (kind15 -> KTPC) */
    s32 pull_speed;        /* attractor kind17: fx12 mundo */
    fx32 pull_dir[3];      /* direcao unitaria fx12 do attractor */
    /* fase 11 frente A: estado DS conjunto (kart_motion/velocity/
     * ground_contact/with_course). Quaternions fx12 (x,y,z,w);
     * rot_row = linhas da matriz de rotacao (0 lado, 1 up,
     * 2 frente) do frame anterior (AdvanceKartDrawState);
     * draw_pos = mDrawMatrixPos (pos final do frame anterior). */
    fx32 tilt_quat[4];     /* mTiltQuaternion */
    fx32 air_tilt_quat[4]; /* mAirTiltQuaternion (alvo do blend) */
    fx32 rot_row[3][3];    /* mRotationRow0/1/2 */
    fx32 draw_pos[3];      /* mDrawMatrixPos */
    fx32 quat_blend;       /* mQuaternionBlendFactor fx12 */
    fx32 ground_factor;    /* mSpeedLimitGroundFactor fx12 */
    fx32 fwd[3];           /* mForward */
    fx32 turned_fwd[3];    /* mTurnedForward */
    fx32 signed_turned_fwd[3]; /* mSignedTurnedForward */
    fx32 push_vel[3];      /* mCollisionPushVelocity (modelo) */
    fx32 point_motion[3];  /* mPointMotion (modelo) */
    fx32 vel_scale;        /* mVelocityScaleFactor fx12 */
    fx32 vel_dir[3];       /* mVelocityDirection fx12 */
    int air_tilt_angle;    /* mAirTiltAngle (unidades u16) */
    int ds_init;           /* estado DS inicializado (spawn) */
    fx32 contact_normal[3];/* normal 3D do contato (secondNormal) */
    int course_hit_timer;  /* mCourseHitTimer */
    int landing_timer;     /* mLandingTimer */
    fx32 hop_start_fwd[3]; /* mHopStartForward */
    fx32 hop_start_up[3];  /* mHopStartUp */
    fx32 turn_goal;        /* mTurnHeadingAnglePerFrameGoal, rad fx32 */
    int drift_armed;       /* KART_MOTION_DRIFT_ARMED */
    int boost_floor;       /* KART_DRIVE_BOOST_SPEED_FLOOR (kind18) */
    int attractor_on;      /* KART_EFFECT_ATTRACTOR + pull ativo */
    /* fase 12 frente A: estado DS sem truncamento (D1 params fx12
     * mundo do trailer GHO1 + giro/heading em unidades u16/volta).
     * Os campos legados (speed/yaw/turn_angle em rad fx32 modelo)
     * sao sincronizados a partir destes quando os toggles DS12_*
     * do race.c estao ligados; escrita externa nos legados e'
     * detectada e reancora o estado preciso. */
    s32 speed_x;           /* mForwardSpeed fx12 mundo */
    s32 speed_limit_x;     /* mSpeedLimit fx12 mundo */
    s32 vel_len_x;         /* mVelocityLength fx12 mundo */
    int heading_x;         /* mHeadingAngle+32768 (unid./volta,
                              sinal do yaw: + = esquerda) */
    s32 turn_goal_x;       /* mTurnHeadingAnglePerFrameGoal unid. */
    s32 turn_rate_x;       /* mTurnHeadingAnglePerFrame unid. */
    s32 turn_angle_x;      /* mTurnAngle unid., sinal nosso
                              (+ = drift p/ esquerda) */
    s32 drift_rate_x;      /* mDriftHeadingAnglePerFrame unid. */
    s32 heading_rate_x;    /* mHeadingAnglePerFrame unid. */
    fx32 ease_factor;      /* mTurnedForwardEaseFactor fx12 */
    int respawn_wait;      /* frames na espera de respawn (D2) */
    int respawn_slot;      /* mRespawnSlot (-1 = nenhum) */
    fx32 respawn_vel_scale;/* mRespawnWaitVelocityScale fx12 */
    int respawn_fall;      /* KART_DRIVE_RESPAWN_FALL (kind10/11) */
    int respawn_slow_stop; /* KART_DRIVE_SLOWING_STOP (kind10) */
    int respawn_landing;   /* KART_DRIVE_RESPAWN_LANDING (drop) */
    int sink_frames;       /* mSinkFrames (drop -0x19a/f, 65f) */
    int respawn_water;     /* kind11 variant 0/1: gravidade 0 */
    s32 vert_x;            /* mVerticalSpeed fx12 mundo */
    int ds12_sync;         /* estado preciso inicializado */
    /* fase 13 frente A: posicao/velocidade subpixel fx12 mundo
     * (mPos/mVelocity do DS; modelo fx = mundo>>4). pos[]/vel[]
     * legados sao pos_x>>4/vel_x>>4; escrita externa em pos[]
     * reancora o eixo (snap de chao/teleporte mandam). */
    s32 pos_x[3];          /* mPos fx12 mundo */
    s32 prev_pos_x[3];     /* mPrevPos fx12 mundo */
    s32 vel_x[3];          /* mVelocity fx12 mundo (y = total) */
    int pos_x_sync;        /* pos_x inicializado */
} RaceKart;

#define RACE_EV_HOP        0x01
#define RACE_EV_DRIFT_READY 0x02
#define RACE_EV_BOOST      0x04
#define RACE_EV_COLLISION  0x08
#define RACE_EV_ITEM       0x10
#define RACE_MAX_IPOI 64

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
    int obji;              /* indice em rd.obji */
    int active;            /* tem logica/estado (senao estatico) */
    int disabled;          /* nao colide (flag DISABLED do DS) */
    int visible;           /* desenhar (parked/sumido = 0) */
    int collidable;        /* push-out posicional (mCollidable) */
    int shape;             /* shape resolvido 0..5 */
    s32 extent[3];         /* extents fx12 mundo (com escala) */
    s32 pos[3];            /* centro fx12 mundo */
    s32 prev_pos[3];
    s32 step[3];           /* mPosStep fx12 mundo/frame */
    float rot_deg[3];      /* rotacao visual final (graus) */
    float scale[3];        /* escala visual final */
    int alpha;             /* 0..31 (31 = opaco) */
    int state;             /* estado interno do kind */
    int timer;             /* timer generico do kind */
    int hit_mask;          /* karts que ja dispararam o callback */
    int kart_timer[8];     /* cooldown por kart (bound/flipper/...) */
    /* follower de path (GroupFollower) */
    int group;             /* grupo PATH ou -1 */
    int group_start;       /* 1o POIT do grupo */
    int entry_count, wraps, seg_count;
    int seg;               /* segmento atual */
    int forward;           /* sentido do follower */
    int from_entry, to_entry; /* indices locais no grupo */
    s32 progress;          /* fx24: 0..0x1000000 no segmento */
    s32 prog_step;         /* fx24/frame */
    s32 speed;             /* velocidade fx12 mundo/frame */
    s32 seg_pts[4][3];     /* Bezier do segmento, fx12 mundo */
    s32 prog_len, inv_len; /* curveLength / inverso fx12 */
    s32 base_speed;        /* WithSpeeds: velocidade base */
    int speed_percent;     /* WithSpeeds: percentual settings */
    s32 from_speed, to_speed; /* WithSpeeds: velocidades nas pontas */
    /* auxiliares por kind (reusados; ver race.c) */
    s32 aux[8];
    s32 aux_pos[3];        /* centro/base/posicao alvo fx12 mundo */
    s32 aux_vel[3];
    int aux_timer[4];
    float aux_f[4];        /* alturas/escalas visuais de partes */
} RaceMapObj;
/* Projetil/criatura de pool (sem OBJI proprio). */
typedef struct {
    int kind;              /* 415 basabasa, 315 teresa, 427 spit,
                              418 ns_killer2, 430 sun fireball */
    int active;
    int disabled;
    int state, timer;
    s32 pos[3], step[3];   /* fx12 mundo */
    s32 vel[3];
    float rot_deg[3];
    float scale[3];
    int alpha;
    int hit_mask;
    int owner;             /* indice do MapObj gerador ou -1 */
    s32 aux[6];
    int follower_group;    /* spit: grupo PATH seguido */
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
    int cc;                /* 50, 100 ou 150 (escala do limite original) */
    int active_karts;      /* 1..8 (TT=1, Battle/VS configuravel) */
    int laps;              /* voltas (padrao 3; Battle=99) */
    int items_enabled;     /* caixas OBJI 101/201 ligadas */
    int shell_hit_kart;    /* ultimo kart atingido pelo casco (-1) */
    int param_row;         /* linha do kartphysicalparam (0 = padrao) */
    int ipoi_timer[RACE_MAX_IPOI]; /* respawn das caixas: contagem
        regressiva 128..0 (original: framesSinceHit 0..128, some
        ate 64, fade 64..128, colide de novo apos 96) */
    struct { int active; fx32 pos[3], vel[3]; int life; } shell;
    ItemsState items;      /* itens completos + roleta (fase 5) */
    int item_events;       /* ITEM_EV_* do frame (audio/HUD) */
    int item_table;        /* ItemTableKind (main define por modo) */
    /* fase 6 */
    int ai_difficulty;     /* F6_AI_* (GP: por cc; VS: regra) */
    int ai_is_gp;
    int gp_points[8];      /* p/ table indices no GP (0 = 1a corrida) */
    u32 ai_rng;
    int score_first_frames, score_mini_turbos, score_item_hits;
    int score_surface, score_contacts, score_mapobj, score_respawns;
    int score_start_boost;
    const u8 *staff_ghost; /* buffer ghost_*.bin (asset externo) */
    u32 staff_ghost_size;
    int staff_ghost_kart;  /* kart controlado pelo ghost (-1) */
    int staff_ghost_ready; /* attach ja aplicado (params/spawn) */
    int staff_ghost_prev_keys; /* teclas do frame anterior (-1) */
    int player_prev_item;  /* borda do botao de item do jogador */
    u32 frame;             /* frames desde o GO (60 Hz) */
    int countdown;         /* frames ate o GO (180 = 3 s) */
    /* fase 17 frente MapObj */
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
    int mapobj_bob_angle;  /* angulo global do bob da caixa 201 */
    int player_finished;
    u32 player_finish_frame;
} Race;

/* Entrada do jogador 1x/frame (DualShock 2 ja mapeado pelo runtime). */
typedef struct {
    fx32 steer;            /* -4096..4096, + = esquerda */
    s8 steer_pressed;      /* borda: -1 direita, +1 esquerda, 0 nada */
    s8 tilt;               /* vertical no ar: +1 cima, -1 baixo */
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

/* Posiciona 8 karts no grid atras do spawn (KTPS), contagem regressiva. */
void race_start(Race *race, const RaceData *data);
/* Score GP da corrida do jogador (fase 6, contadores do race.c +
 * rank_time do asset). engine 0/1/2 = 50/100/150cc. */
int race_gp_score(const Race *race, int engine);
/* Entrada a partir das teclas de um staff ghost (bits DS). */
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
/* Um passo de 1/60 s: jogador + 7 bots, fisica/colisao/checkpoints. */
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
