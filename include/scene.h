/* scene.h - loader/renderer dos binarios MK2M convertidos no PC.
 *
 * O conversor (tools/extractor/converter.py) gera, da ROM do usuario,
 * um .mk2m por pista e um por kart/personagem: modelos, materiais,
 * batches (soup de triangulos agrupada por material) e texturas ja
 * paletizadas p/ o GS (PSMT8/PSMT4 + CLUT). Este modulo valida o
 * arquivo, sobe as texturas p/ a VRAM com filtro NEAREST (igual ao
 * DS; bilinear sem mipmap borrava/cintilava) e desenha via mesh.c
 * (transform/clip no EE, STQ perspectiva-correta, alpha blending
 * nativo do GS, sem dithering).
 *
 * O buffer do arquivo precisa continuar vivo enquanto a cena existir
 * (as texturas sao enviadas por DMA a partir dele). */
#ifndef MKDS_SCENE_H
#define MKDS_SCENE_H

#include <tamtypes.h>
#include <gsKit.h>
#include "mesh.h"

#define SCENE_MAX_MODELS 32

typedef struct {
    Mesh mesh;                 /* vertices/indices/ranges convertidos */
    MeshVertex *verts;         /* malloc (soup, 16 B/vertice) */
    u16 *indices;              /* malloc (ordenado by chunk espacial) */
    MeshRange *ranges;         /* malloc (1 by batch) */
    MeshChunk *chunks;         /* malloc (chunks espaciais p/ culling) */
    /* phase 6 stage A */
    s8 *normals;               /* 3 s8/vertice (iluminacao DS) */
    u8 *vert_nodes;            /* no+1/vertice (0 = without no) */
    MeshRangeEx *range_ex;     /* material DS by range */
    int *range_mat;            /* index global do material by range */
    int *range_tex_w, *range_tex_h; /* dimensoes of the texture do material */
    u32 flags;                 /* bit0 skybox, bit1 translucido, bit2 MapObj local */
    char name[17];
    /* Frente 10: modelo kart_tire_<S|M|L> (pneu redondo assado x4,
     * no por roda em vert_nodes 1..4): centro de cada roda em
     * coords locais p/ giro/esterco via node_mats. 0 = nao e pneu. */
    float tire_center[4][3];
    int tire_wheels;
} SceneModel;

/* Animacoes MK2M v2 (fase 6): deltas de no por frame (NSBCA assado) e
 * animacoes de material (NSBTP=0 padrao, NSBTA=1 SRT UV, NSBMA=2 cor).
 * Fase 11 frente B (chefes): SCENE_MAX_ANIMS 8 -> 16 (bomb_king tem
 * 11 NSBCA, iwante 10; com 8 as ultimas eram descartadas em silencio)
 * e formato quantizado de deltas. Registro de animacao no arquivo
 * (32 B): name16, frames, nodes, ofs_dados, formato. formato:
 *   0 = float32, 48 B/no/frame (fases 6-10);
 *   1 = s16 quantizado, 24 B/no/frame, dados = [f32 escala_rot]
 *       [f32 escala_trans][s16 frames*nodes*12]; valor = q*escala
 *       (rot p/ colunas 0..2, trans p/ coluna 3). Erro medido nos
 *       deltas reais dos chefes: rot <=2,1e-5, trans <=9,4e-5 unid.
 *       -- metade do arquivo/RAM sem perda visivel. Passo de frame
 *       (downsample) foi medido e REJEITADO: interpolar matrizes a
 *       cada 2 frames erra ate 0,71 (iwante damage/dead).
 * Com todas as animacoes assadas em s16, o maior modelo de chefe
 * (bomb_king) tem ~221 KiB e iwante ~210 KiB: NAO cabe no buffer de
 * 128 KiB do main (MISSION_MODEL_BUF) nem com passo 2 em tudo
 * (bomb: 132.688 > 131.072 B, e passo 2 erra demais). Buffer de
 * 256 KiB cobre todos em s16 passo 1. Deltas float/s16 sao
 * zero-copy (apontam p/ dentro do buf do arquivo, que ja precisa
 * ficar vivo p/ as texturas) quando alinhados; owned=1 so quando
 * foi preciso copiar (desalinhado). Antes cada animacao era
 * duplicada em malloc (iwante 1 anim = +65 KB; todas = +391 KB). */
#define SCENE_MAX_ANIMS 16
#define SCENE_ANIM_FMT_F32 0
#define SCENE_ANIM_FMT_S16 1
typedef struct {
    char name[17];
    int frames, nodes;
    float *deltas;             /* f32: frames*nodes*12; s16: idem em
                                  s16 apos 8 B de escalas (ver acima) */
    int format;                /* SCENE_ANIM_FMT_* */
    int owned;                 /* deltas e malloc nosso (senao e o buf) */
    float scale_rot, scale_trans; /* format s16 */
} SceneNodeAnim;
typedef struct {
    char name[17];
    int frames, kind, entries;
    int *mat_idx;              /* material global by entry */
    u8 *data;                  /* by entry: frames*(2|24|16) bytes */
} SceneMatAnim;

typedef struct {
    SceneModel models[SCENE_MAX_MODELS];
    int model_count;
    GSTEXTURE *textures;       /* malloc, texture_count+1 (last = white 8x8) */
    u32 white_data[64];        /* texture white p/ material without texture */
    int texture_count;
    u32 total_tris;
    u32 vram_bytes;            /* textures+CLUTs alocadas in the VRAM */
    float bounds_min[3], bounds_max[3]; /* uniao of the models (without skybox) */
    SceneNodeAnim node_anims[SCENE_MAX_ANIMS];
    int node_anim_count;
    SceneMatAnim mat_anims[SCENE_MAX_ANIMS];
    int mat_anim_count;
    int valid;
} Scene;

/* Animacao (fase 6): indice por nome (-1 = nao tem), frames, aplicar
 * frame de animacao de material (frame<0 limpa) e desenhar modelo com
 * deltas de no do frame. */
int scene_find_node_anim(const Scene *sc, const char *name);
/* Animacao do chefe por estado (fase 11): nome da NSBCA original p/
 * kind OBJI (501..509, segmentos 600/601) + script F6BossScript
 * (include/fase6.h; valores passados como int p/ nao acoplar).
 * Mapa conferido nos .prm da ROM (indices *AnimationEntry x ordem
 * do dict NSBCA) + decompilacao: ex. bomb THROW_RING usa a animacao
 * "start" (211f, mThrowBombsAnimationEntry=2), BOUNCE="struggle",
 * STOPPED="stand_up"; kuriking GROW="anger", THROW_RING="spawn";
 * teresa SHOW_COINS="damage". NULL = sem mapa (usa o fallback).
 * scene_find_boss_anim: indice na cena, com fallback p/ "anim"
 * (asset antigo de 1 animacao) e depois p/ a animacao 0; -1 se a
 * cena nao tem animacao de no. Integracao no main: trocar
 * scene_find_node_anim(sc,"anim") por
 * scene_find_boss_anim(sc, boss.kind, boss.script) e reiniciar a
 * fase quando (script,anim) mudar. */
const char *scene_boss_anim_name(int kind, int script);
int scene_find_boss_anim(const Scene *sc, int kind, int script);
int scene_find_mat_anim(const Scene *sc, const char *name);
void scene_set_mat_anim(Scene *sc, int anim_idx, int frame);
void scene_draw_node_anim(Scene *sc, GSGLOBAL *gs, int model_idx,
                          int anim_idx, int frame,
                          const MeshMat34 *model, const MeshCamera *cam,
                          MeshStats *stats);
/* Como scene_draw_kart, mas skip_driver pula o piloto E_* (jogador usa
 * o P_* animado do bundle drivers/dNN.mk2m). */
void scene_draw_kart_ex(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                        const MeshCamera *cam, MeshStats *stats, float dist,
                        int skip_driver);
/* Frente 10: idem + pneu redondo girando (spin rad, eixo X local) e
 * esterçando nas rodas da frente (steer rad, + = esquerda, eixo Y;
 * teto do original 0xce4/65536 volta = 0,316 rad). Pneu longe
 * (dist > 110, mesmo corte do piloto E_*) nao desenha: e' o LOD do
 * original (bot longe sem roda) e compensa os tris a mais do pneu
 * redondo (128) contra a caixa antiga (24-80). Asset antigo sem
 * modelo kart_tire_* desenha igual ao ex. */
void scene_draw_kart_ex2(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                         const MeshCamera *cam, MeshStats *stats, float dist,
                         int skip_driver, float tire_spin, float tire_steer);
/* Frente 10: cores de material do kart/piloto. O NSBMD traz
 * diffuse branco/ambient 0/emission 0, mas o original sobrescreve
 * TODOS os materiais (SetKartModelMaterialColors, karts.c):
 * corrida = kartcrsmat.bin por COURSE_ID (diff/amb/spec/emi;
 * ambient 7/31 + emission 8/31 = piso de ~48% nas laterais --
 * sem isso a lateral do kart/piloto sai preta, so' a luz 0 de
 * cima), menu = diff branco, amb 0x14a5, emi 0x2108. Aplicar na
 * cena do kart e na do piloto P_* apos o scene_load. */
void scene_set_kart_course_colors(Scene *sc, int course_id);
void scene_set_kart_menu_colors(Scene *sc);
/* Filtro das texturas da cena. Frente 10 pos LINEAR em kart/
 * piloto/preview; frente 28 reverte p/ NEAREST: a textura de
 * kart/piloto/item agora e upscale-limpo 2x (upscale.py,
 * zero cores novas, diagonal em meio texel) e bilinear so
 * borrava a borda e inventava cor intermediaria. NEAREST sobre
 * upscale-limpo = limpo/vetorizado no tamanho de tela do PS2.
 * So' troca o campo Filter (TEX1 por desenho), sem re-upload:
 * chamar apos scene_upload_textures, e de novo apos re-upload. */
void scene_set_texture_filter(Scene *sc, int linear);

/* Valida e converte o MK2M em buf (size bytes). Nao sobe textura ainda.
 * Retorna 0 ok, <0 erro (arquivo invalido/sem memoria). */
int scene_load(Scene *sc, const void *buf, u32 size);
/* Frees mallocs of the scene (VRAM: gsKit_vram_clear + re-upload font). */
void scene_free(Scene *sc);

/* Sobe todas as texturas p/ a VRAM (PSMT8/PSMT4/CT32/CT16, NEAREST). Chamar uma
 * vez, depois do gsKit_init_screen. Retorna bytes de VRAM, ou
 * -(n. de texturas que nao couberam) na fase 15D: essas viram a
 * textura branca em vez de Vram=0 (framebuffer = visual bugado). */
int scene_upload_textures(Scene *sc, GSGLOBAL *gs, const void *buf);

/* Desenha todos os modelos com a matriz dada (identidade p/ pista,
 * yaw/posicao p/ kart). Skybox vai primeiro e com o forcamento de
 * fog proprio do course_model_V (fase 8, ver mesh.h). stats acumula. */
void scene_draw(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                const MeshCamera *cam, MeshStats *stats);

/* Instancias MapObj nas posicoes OBJI dadas. ATENCAO (fase 5): so
 * desenha modelos bit2 com "tree" no nome (CrossTree1 etc.). Antes
 * desenhava TODOS os modelos bit2 em CADA posicao: na Figure-8 so
 * ha a arvore, mas em outras pistas viria carro/casa/ovo empilhados
 * na posicao da arvore (e o custo multiplicava). Posicoes devem ser
 * so dos OBJI de arvore. CORRECAO fase 15F: 101 NAO e' arvore,
 * e' a caixa de item (item_box); a arvore da Figure-8 e' o
 * kind 314 (CrossTree1). Desenhar a arvore nas posicoes 101
 * criava as placas verdes atravessando a pista do video. */
void scene_draw_mapobj(Scene *sc, GSGLOBAL *gs, const MeshCamera *cam,
                       MeshStats *stats, const float *positions, int count,
                       float scale);
/* Instancias de UM modelo bit2 pelo nome (substring, ex. "Tree"),
 * escala XYZ por instancia (scales_xyz pode ser NULL = scale
 * uniforme). Modelo plano (quad, profundidade ~0) vira billboard
 * em Y encarando a camera; modelo com volume mantem yaw 0.
 * Culling por frustum+distancia (320 unid.) por instancia. */
void scene_draw_mapobj_instances(Scene *sc, GSGLOBAL *gs,
                                 const MeshCamera *cam, MeshStats *stats,
                                 const char *model_name,
                                 const float *positions,
                                 const float *scales_xyz, int count,
                                 float scale);
/* Idem, mas nome EXATO do modelo NSBMD (fase 15F): o main monta
 * as listas por kind OBJI (314=CrossTree1 etc., tabela da
 * decompilacao) e passa posicoes+escalas XYZ originais.
 * Fase 16 frente B: se o bundle tem node_anim com o nome do modelo
 * (NSBCA de MapObj assada pelo conversor), aplica o delta do frame;
 * sem frame explicito usa um contador interno que avanca a cada
 * chamada (fase por kind, estavel se a ordem/contagem de chamadas
 * por frame for estavel). Asset antigo sem a animacao: estatico,
 * igual fase 15. Animacao de material (NSBTP/NSBTA/NSBMA assadas)
 * ja entra pelo loop de scene_set_mat_anim do chamador. */
void scene_draw_mapobj_exact(Scene *sc, GSGLOBAL *gs,
                             const MeshCamera *cam, MeshStats *stats,
                             const char *model_name,
                             const float *positions,
                             const float *scales_xyz, int count);

/* ---- Fase 16 frente B: MapObj animados/especiais FIXOS ----
 * Kinds que a fase 15 nao desenhava (so os 29 estaticos do main) e
 * que sao seguros de desenhar na posicao OBJI: posicao fixa no DS,
 * movimento = animacao assada (NSBCA/NSBTP/NSBTA/NSBMA) e/ou angulo
 * procedural dos settings do OBJI (rotary/pendulum/bridge/dram/
 * RainStar/flipper, formulas da decompilacao). Kinds que andam por
 * path/IA (veiculos 405/410/412, kuribo 401, wanwan 406/421,
 * choropu 409, crab 428, pukupuku 411, dossun 403, rock 402/433,
 * sanbo 434, iron ball 432/435, fireball 431, ns_killer 417,
 * bakubaku 316, basabasa 415/416, sman 413, kanoke 414, teresa
 * 315/317, ob_pakkun 422, cover/poo 423, pakkun 426/427, move_tree
 * 419, koopa_block 202, airship 344, shine 107, balloon 105) NAO
 * estao na tabela: desenhar parado no spawn seria errado; as
 * animacoes deles ja vem assadas no bundle p/ quando a logica de
 * movimento existir (race.c). Colisao desses objetos tambem e
 * race.c (flipper/plataforma/attractor): aqui e so o visual.
 * Integracao no main (ponto exato no relatorio da frente B): montar
 * instancias por kind desta tabela a partir de rd.obji/rd.obji_x
 * (pos, escala XYZ, rot_deg = {obji_x.rot_x_deg, obji.yaw_deg,
 * obji_x.rot_z_deg}, settings = obji_x.settings, group_index) e
 * chamar scene_draw_mapobj_kind(..., race.frame) no mesmo lugar do
 * loop de scene_draw_mapobj_exact dos estaticos. Sem obji_x (asset
 * antigo): settings zerados = angulo procedural parado, desenho
 * fixo continua. Instancia com group_index>=0 de bound/burner
 * segue path no DS (InitBoundAndCreamAndBerryObjects/
 * InitMkdEfBurnerObjects): quem chama pode filtrar essas. */
enum {
    SCENE_MAPOBJ_FIXED = 0,    /* rot_deg do OBJI */
    SCENE_MAPOBJ_BILLBOARD,    /* plane encarando a camera (Y) */
    SCENE_MAPOBJ_ROTARY,       /* yaw procedural (settings) */
    SCENE_MAPOBJ_PENDULUM,     /* balanco in Z (settings) */
    SCENE_MAPOBJ_BRIDGE,       /* balanco in X + frame NSBCA */
    SCENE_MAPOBJ_DRAM,         /* giro in X (settings, without sorteio) */
    SCENE_MAPOBJ_RAINSTAR,     /* yaw += 0x111/frame (u16 DS) */
    SCENE_MAPOBJ_FLIPPER,      /* angle of repouso +-45 (settings[0]) */
    SCENE_MAPOBJ_WATER,        /* planos A/C + altura/circulo (kind) */
    SCENE_MAPOBJ_STATE         /* phase 17: pos/rot/scale finais do
                                  state (race.mapobj/pools) */
};
typedef struct {
    int kind;                  /* kind OBJI (gMapObjectKindRows) */
    const char *model;         /* model NSBMD exact no bundle */
    const char *model2;        /* 2o model (water C) or NULL */
    int mode;                  /* SCENE_MAPOBJ_* */
    float draw_dist;           /* culling by distance (unid. model) */
    const char *model3;        /* phase 17: 3a parte (part=2) or NULL */
    int billboard;             /* phase 17: quad encarando a camera */
} SceneMapObjKind;
typedef struct {
    float pos[3];              /* OBJI pos (unid. model) */
    float scale[3];            /* OBJI scale XYZ */
    float rot_deg[3];          /* OBJI rotacao X/Y/Z in degrees */
    s16 settings[8];           /* OBJI settings (OBJIX) */
    int group_index;           /* OBJI groupIndex (-1 = without group) */
    int part;                  /* phase 17 STATE: 0=model 1=model2
                                  2=model3 */
    int alpha;                 /* phase 17 STATE: 0..31, 31=opaque;
                                  -1 = not mexer */
    int billboard;             /* phase 17 STATE: force billboard Y */
} SceneMapObjInstance;
extern const SceneMapObjKind scene_mapobj_anim_kinds[];
extern const int scene_mapobj_anim_kind_count;
const SceneMapObjKind *scene_mapobj_kind_info(int kind);
void scene_draw_mapobj_kind(Scene *sc, GSGLOBAL *gs,
                            const MeshCamera *cam, MeshStats *stats,
                            int kind, const SceneMapObjInstance *inst,
                            int count, int frame);
/* Angulos procedurais puros (graus, testaveis no host): rotary =
 * rampa/constante/rampa/pausa invertendo (rotary_state.c; settings
 * [0]=velocidade %, [1]=frames constante, [2]=frames rampa,
 * [3]=frames pausa, [4]=inverte); pendulum = amplitude
 * settings[1] graus, periodo settings[0] (pendulum.c InitPendulum:
 * perFrame=0x640000/settings[0]/0xf0 u16, amplitude=
 * settings[1]*0x1111/100); bridge = balanco settings[0] graus de
 * amplitude, settings[1] frames/ciclo, pausas settings[2]/[3],
 * fase inicial settings[4] (bridge_kind_descriptor.c). */
float scene_mapobj_rotary_angle_deg(const s16 settings[8], int frame);
float scene_mapobj_pendulum_angle_deg(const s16 settings[8], int frame);
float scene_mapobj_bridge_angle_deg(const s16 settings[8], int frame);
/* A model by the index (box of item box/question, phase 15F). */
void scene_draw_model(Scene *sc, GSGLOBAL *gs, int model_idx,
                      const MeshMat34 *model, const MeshCamera *cam,
                      MeshStats *stats);
/* Kart/personagem com LOD por distancia: longe, pula o modelo do
 * piloto (nome E_*) e alem de 260 unid. pula tudo (kart vira
 * <6 px). Perto, identico a scene_draw. dist = distancia camera->
 * kart em unidades de modelo. */
void scene_draw_kart(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                     const MeshCamera *cam, MeshStats *stats, float dist);
/* Preview do menu: enquadra a cena inteira (bounds) no retangulo
 * dado, girando em yaw, com clip no retangulo (nao vaza p/ o texto).
 * scale = escala do modelo (KART_SCALE). Substitui o preview_draw
 * manual do main (camera a 4,6 unid. de um kart de 4,3 de
 * comprimento escalado = rosto gigante clipado). */
void scene_draw_preview(Scene *sc, GSGLOBAL *gs, float yaw,
                        float rect_x, float rect_y, float rect_w,
                        float rect_h, float scale, MeshStats *stats);

/* ---- Cerimonia Award dirigindo (fase 9 frente C) ----
 * No original a cerimonia NAO e podio estatico: e uma corrida
 * RACE_KIND_AWARD no curso Award (c00) com os 3 primeiros como
 * CPU (CopyEntryResultAndSetupAwardRace, race_setup_input.c da
 * decompilacao). Cada kart segue os EPOI do course_map.nkm com
 * a IA AdvanceAwardMissionRunKartAi: sem side offset
 * (SetKartAiLinkPosAndClearSideOffset), na bifurcacao o proximo
 * link e o de indice = posicao do kart
 * (AdvanceAwardPointLinkCursor: nextLinkIndex = mKartIndex),
 * limite = baseSpeedLimit (fator de cilindrada 1,0 no Award,
 * InitKartPhysicalParams) x razao do EPOI values[1]
 * (GetPointLinkSpeedRatio: values[1] x 0x29 fx12, ou seja
 * ~values[1]%), velocidade inicial = baseSpeedLimit
 * (InitKartAiRaceSpeedLimit), animacao do piloto por values[2]
 * via gPointLinkAnimationIndices {0,2,3,1}.
 * O grafo EPAT do Award (lido da ROM europeia, course_map.nkm:
 * 5 rotas) e: rota0 EPOI 0-1 -> rotas 1/2/3 (EPOI 2-38 /
 * 39-75 / 76-112, uma por posicao) -> rota4 EPOI 113-119 ->
 * rota0 (loop de ~982 unid. de modelo; em 1.381 frames o kart
 * anda ~700 e nao fecha a volta). O asset MK2R nao grava EPAT,
 * entao as rotas sao constantes de logica conferidas na ROM e
 * o init exige os 120 EPOI do Award (senao retorna <0 e o
 * chamador mantem o fallback). Posicoes vem do asset do usuario
 * (tracks/c00.mk2r), nada de asset Nintendo no codigo.
 * Fase 10 frente B: drift da IA ligado (PickKartAiDriftAtLink:
 * values[0] 1/2 = esquerda com/sem carga, 3/4 = direita, 5 =
 * solta; no Award mDriftStartRandomLimit = 1,0, entao o sorteio
 * sempre passa, e mDriftChargeRandomLimit = 0, entao nunca ha
 * carga/mini-turbo -- SetupAwardMissionRunKartAi). No c00 real
 * cada faixa tem 2,2,...5: um drift esquerdo por kart. O drift
 * aqui e o modelo do race.c reduzido: pulinho (vy 0x21a2,
 * gravidade 0x2b9), mTurnAngle ate 11000 unid. (1,054 rad)
 * subindo 375/f e decaindo pelo turn_step ao soltar; a direcao
 * do movimento (move_yaw) segue a IA e o yaw desenhado e
 * move_yaw + turn_angle. Colisao com paredes KCL via
 * scene_award_collide_walls (o chamador monta os tris surface=2
 * do c00.mk2r; medido sem colisao: centro dentro de parede em
 * 65-73 dos 1.381 frames).
 * Aproximacoes documentadas: sem superficie/offroad (Y e do
 * chamador via race_ground), heading pela formula da IA (4% do
 * erro/frame x speedFactor, angulo recalculado a cada 8 frames)
 * sem o ease de velocidade do kart_motion e sem as taxas de
 * giro proprias do drift (drift_turn_rate/drift_angle_rate do
 * kartphysicalparam nao entram na assinatura); aceleracao pela
 * curva accel/end_accel do kartphysicalparam (drift_accel nao
 * entra: o limite values[1] ja governa a velocidade na curva). */
#define SCENE_AWARD_POINTS 120
typedef struct {
    float pos[SCENE_AWARD_POINTS][3]; /* units of model */
    float radius[SCENE_AWARD_POINTS];
    s16 values[SCENE_AWARD_POINTS][4]; /* EPOI values[0..3] */
    int count;
} SceneAwardPath;
typedef struct {
    float pos[3];       /* XZ simulado; Y interpolado do EPOI */
    float yaw;          /* rad desenhado (move_yaw + turn_angle) */
    float move_yaw;     /* rad of the direction do movement (IA) */
    float speed;        /* unid. of modelo/frame */
    float dist;         /* distance acumulada */
    float turn_deg;     /* error of heading (recalc. a each 8f) */
    float turn_angle;   /* mTurnAngle do drift (rad, +-1,054) */
    float hop_y;        /* height do pulinho do drift (model) */
    float hop_vy;       /* speed vertical do pulinho */
    int link, prev_link;
    int rank;           /* 0,1,2 = 1o,2o,3o (index do kart) */
    int anim;           /* index of animacao do driver (0/2/3/1) */
    int drift_dir;      /* 0 without drift, +1 left, -1 right */
    int drift_frames;   /* frames since o start do drift */
    int hopping;        /* pulinho do drift in andamento */
} SceneAwardKart;
/* pos3/radius/values4: arrays do chamador (EPOI do c00.mk2r).
 * Retorna 0 ok, <0 se count != 120 (asset nao e o Award). */
int scene_award_path_init(SceneAwardPath *path, const float *pos3,
                          const float *radius, const s16 *values4,
                          int count);
/* Next EPOI no grafo EPAT do Award p/ o kart of rank dado. */
int scene_award_next_link(int link, int rank);
/* Posicao inicial original gKartAwardStartPositions[rank]
 * (course_models.c), yaw do KTPS (90 graus -> -pi/2 em race.h),
 * velocidade inicial = base_speed. */
void scene_award_kart_init(SceneAwardKart *kart, int rank,
                           float base_speed);
/* Um frame de IA Award. base/accel/end_accel/end_ratio vem do
 * kartphysicalparam do kart (unid. de modelo, race.h KartParams). */
void scene_award_kart_step(const SceneAwardPath *path,
                           SceneAwardKart *kart, u32 frame,
                           float base_speed, float accel,
                           float end_accel, float end_ratio);
/* Colisao XZ circulo x triangulos de parede KCL (fase 10):
 * wall_tris = 9 floats por tri (3 vertices XYZ, unid. de
 * modelo; o chamador filtra surface=2 do c00.mk2r). ground_y =
 * Y do chao sob o kart (race_ground do chamador): parede so
 * conta se o intervalo Y dela cruza [ground_y, ground_y+2].
 * Empurra o centro p/ fora ate radius (raio do kartphysical-
 * param) em 2 passadas e devolve quantos tris empurraram.
 * Nao mexe em velocidade/yaw: a IA continua mirando o link e
 * desliza ao longo da parede, como o contato do original. */
int scene_award_collide_walls(SceneAwardKart *kart,
                              const float *wall_tris, int tri_count,
                              float ground_y, float radius);

#endif
