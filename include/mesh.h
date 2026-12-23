/* mesh.h - renderer 3D prototipo MKDS-PS2 (fase 1, tarefa B)
 *
 * Transform/clip/backface/frustum em software no EE + triangulos
 * texturizados em lista via gsKit (STQ = perspectiva correta no GS).
 * Sem VU1 nesta fase: justificativa e orcamento em ../ANALISE.md.
 *
 * Convencoes de mundo (iguais as do DS/GX):
 *   - mao direita: X direita, Y cima, Z em direcao ao observador.
 *   - frente do triangulo = vertices em sentido anti-horario (CCW)
 *     vistos de frente (normal pela regra da mao direita).
 *   - unidade de mundo = unidade do jogo (fx32 do DS / 4096). O kart
 *     tem ~1-2 unidades; pistas tem centenas de unidades.
 *
 * Z do GS: gsKit usa ZTST=GEQUAL (z maior vence) e gsKit_clear grava
 * z=0. Por isso iz aqui e' proporcional a 1/z_view: perto = 65535.
 * ATENCAO integracao: HUD desenhado depois precisa de iz ~65535 ou
 * Z test desligado, senao fica atras do 3D (o HUD atual usa z=100).
 */
#ifndef MKDS_MESH_H
#define MKDS_MESH_H

#include <tamtypes.h>
#include <gsKit.h>
#include <gsTexture.h>
#include <gsInline.h>

/* ================= formato binario de entrada (v1, little-endian) ======
 * Gerado no PC pelo conversor (NSBMD -> este formato, fase 1/2).
 * Todos os offsets sao a partir do inicio do arquivo/buffer.
 *
 * MeshFileHeader (64 bytes):
 *   u32 magic          'MKM1' = 0x314D4B4D
 *   u16 version        1
 *   u16 header_size    64
 *   u32 vertex_count   <= 65535 (indices u16; pista = varios chunks)
 *   u32 index_count    multiplo de 3
 *   u32 range_count
 *   u32 texture_count  (informativo: maior texture_id + 1)
 *   f32 origin[3]      origem do chunk em unidades de mundo
 *   f32 scale          unidades de mundo por LSB da posicao quantizada
 *   f32 bbox_min[3]    em unidades de mundo (relativo a origin)
 *   f32 bbox_max[3]
 *   --- vertices em header_size, depois indices, depois ranges ---
 *
 * MeshVertex (16 bytes):
 *   s16 x, y, z        posicao quantizada: mundo = origin + q*scale
 *                      (chunk de pista: scale 1/64, alcance +-512 unid.,
 *                       resolucao 0,0156; kart: scale 1/1024)
 *   s16 u, v           texcoord em texels * 16 (s12.4, igual ao DS);
 *                      pode passar do tamanho da textura (wrap REPEAT)
 *   u8  r, g, b        cor de vertice 0..128 (128 = neutro/opaco GS;
 *                      cor DS 0..31 -> *128/31 no conversor)
 *   u8  a              alpha 0..128 (128 = opaco)
 *   u16 flags          reservado, 0
 *
 * Indices: u16[index_count], triangulos (sem strip nesta versao).
 *
 * MeshRange (16 bytes): um lote = 1 textura, 1 estado.
 *   u32 index_start, u32 index_count
 *   u16 texture_id     indice no array GSTEXTURE do chamador
 *   u16 flags          MESH_RANGE_* abaixo
 *   f32 sort_depth     profundidade media p/ ordenacao (alpha); 0 se nao
 * O conversor emite ranges opacos primeiro e alpha por ultimo
 * (ordenados de tras p/ frente entre si). O renderer nao reordena.
 *
 * Texturas NAO vao neste arquivo (sao compartilhadas entre meshes):
 * o conversor emite arquivos .mkt separados (ver mesh_texture_upload):
 *   'MKT1', u16 w, u16 h, u8 psm (0=CT32, 1=PSMT8), u8 flags,
 *   u16 reservado, u32 data_size, u32 clut_size, depois dados e CLUT.
 *   PSMT8: dados = 1 byte/texel (linha a linha, sem swizzle: o GS
 *   recebe via BITBLTBUF e faz o swizzle), CLUT = 256 entradas CT32
 *   RGBA (alpha 0..128) em ordem LINEAR; o upload faz o swizzle CSM1.
 *   Dimensoes devem ser potencia de 2 (exigencia do TEX0 do GS:
 *   tw/th sao log2). NSBTX do DS ja e' potencia de 2.
 */
#define MESH_MAGIC   0x314D4B4Du /* 'MKM1' */
#define MESH_VERSION 1

#define MESH_RANGE_ALPHA    0x0001 /* blending; draw by last   */
#define MESH_RANGE_NO_CULL  0x0002 /* double face (cercas, bandeiras)  */
#define MESH_RANGE_CUTOUT   0x0004 /* alpha test (trees): see note  */
#define MESH_RANGE_CLAMP_S  0x0008 /* wrap DS without repeat in S: clamp  */
#define MESH_RANGE_CLAMP_T  0x0010 /* wrap DS without repeat in T: clamp  */

typedef struct {
    s16 x, y, z;
    s16 u, v;
    u8 r, g, b, a;
    u16 flags;
} MeshVertex; /* 16 bytes */

typedef struct {
    u32 index_start;
    u32 index_count;
    u16 texture_id;
    u16 flags;
    float sort_depth;
} MeshRange; /* 16 bytes */

/* Chunk espacial (fase 5): subconjunto contiguo de triangulos de um
 * range, com esfera envolvente em coords locais do modelo. O
 * scene_load ordena os triangulos de cada range por celula espacial
 * e emite chunks de ~32 tris; o mesh_draw descarta chunk fora do
 * frustum SEM transformar os vertices dele (antes transformava o
 * modelo inteiro todo frame: pista+karts = ~11,6 mil vertices/frame
 * p/ ~880 triangulos visiveis na Figure-8). Chunks do mesmo range
 * vem consecutivos (textura/estado nao trocam entre eles). */
typedef struct {
    u32 index_start, index_count;
    u32 range_idx;
    float center[3];
    float radius;
} MeshChunk;

/* Matriz modelo 3x4 (linha maior): p' = M * p + t, p em mundo local
 * (antes de origin/scale do mesh: origin entra via mesh_draw). */
typedef struct { float m[3][4]; } MeshMat34;

/* Extensao de range (fase 6 etapa A; fase 7 frente C): material DS p/
 * iluminacao por normais, fog e animacao de material. Array paralelo a
 * ranges (NULL = sem extensao, comportamento da fase 5). Cores 0..128.
 *
 * Censo da ROM europeia (fase 7, todos os NSBMD: 2038 materiais):
 * poly_mode SEMPRE 0 (sem decal/toon/shadow em material; a tabela toon
 * animada do race.c nao e usada por material nenhum e a sombra e quad
 * texturizado mode 0), DIF_AMB bit15 SEMPRE 1, SPEC_EMI bit15
 * (shininess) SEMPRE 0, specular != 0 em 1 material so (boss_donketu,
 * missao), mascara de luzes so 0/1 nos modelos de corrida/kart/MapObj
 * (3 e 15 aparecem fora da corrida). Por isso os defaults zero dos
 * campos novos abaixo ja sao a verdade da ROM. */
typedef struct {
    u8 lights;                 /* mask of luzes DS (poly_attr bits0-3) */
    u8 fog;                    /* poly_attr bit15 (flag do material) */
    u8 poly_mode;              /* 0 modulation, 1 decal, 2 toon, 3 shadow
                                  (na ROM so existe 0; 1/2/3 caem em
                                  modulation -- ver censo acima) */
    u8 has_uv_anim;            /* uv_mat valid in this frame */
    u8 has_col_anim;           /* diffuse/ambient/specular/emission
                                  animados (NSBMA) validos neste frame */
    u8 shininess;              /* SPEC_EMI bit15: 1 = specular passa pela
                                  tabela de shininess do MeshEnv (no MKDS
                                  a tabela e zerada no G3X_InitTable e
                                  nunca escrita: specular some) */
    u8 dif_amb_no_vtx;         /* 0 = DIF_AMB bit15 setado (diffuse semeia
                                  a cor do vertice; caso de TODA a ROM),
                                  1 = bit15 limpo */
    u8 pad;
    u8 diffuse[4], ambient[4], specular[4], emission[4];
    float uv_mat[6];           /* u' = a*u + b*v + tx (texels), idem v' */
} MeshRangeEx;

/* Flags de MeshVertex.flags (fase 7; default 0 = comportamento atual).
 * O conversor/scene ainda nao preenchem: ver relatorio da frente C. */
#define MESH_VERT_COLOR_CMD 0x0001 /* COLOR depois do NORMAL na DL: a cor
                                      do vertice vence, nao iluminar */
#define MESH_VERT_NO_COLOR  0x0002 /* sem COLOR na DL: cor = seed diffuse
                                      (DIF_AMB bit15) se nao iluminado */

/* Forcamento de fog por modelo (fase 7): o original NAO usa so a flag
 * do material. InitCourseModelsFogEnableFlags (course_models.c):
 * course_model de mansion/desert/mini_stage2 mantem as flags originais
 * (restore), nas outras pistas forca fog=1 em todos os materiais;
 * course_model_V so e salvo em rainbow (restore), nas outras fica com
 * as flags originais. StartFadeFog forca course+V=1 e kart=0; no fim
 * do fade, course volta ao estado do init, V volta ao salvo em rainbow
 * e vai p/ 0 nas outras (!), kart vai p/ 1 (permanente apos 1o fade).
 * MapObj/item/efeito: flag original, salvo objetos especificos que o
 * original desliga (balao, modelos de missao, espinhoso) -- quem desenha
 * usa MESH_FOG_FORCE_OFF nesses casos. */
#define MESH_FOG_MATERIAL  0   /* uses MeshRangeEx.fog (default, memset) */
#define MESH_FOG_FORCE_ON  1
#define MESH_FOG_FORCE_OFF 2

typedef struct {
    int course_id;             /* COURSE_ID original (race_setup_block.h) */
    int phase;                 /* 0 init, 1 fade active, 2 pos-fade */
} MeshFogForce;
/* Init tambem espelha o estado dentro de mesh.c (p/ scene.c aplicar o
 * forcamento do course_V/kart sem o chamador trocar o env no meio do
 * scene_draw) e zera o fade fog, como o InitRaceFog. */
void mesh_fog_force_init(MeshFogForce *ff, int course_id);
/* Legado fase 7: so troca a fase do forcamento (nao mexe nos
 * parametros do fade). P/ o fade de verdade use mesh_fade_fog_start. */
void mesh_fog_force_set_fade(MeshFogForce *ff, int fade_active);
/* MESH_FOG_* p/ course_model (is_v=0) or course_model_V (is_v=1). */
int mesh_fog_force_course(const MeshFogForce *ff, int is_v);
/* MESH_FOG_* p/ kart+character (models 0/1/2 do SetKartModelsFogEnable). */
int mesh_fog_force_kart(const MeshFogForce *ff);
/* Idem, do estado espelhado (init + fade). Sem init previo devolvem
 * MESH_FOG_MATERIAL (preview/menu nao herdam forcamento de corrida). */
int mesh_fog_force_current_course(int is_v);
int mesh_fog_force_current_kart(void);
/* Fog force do env corrente (scene.c troca/restaura by model). */
int mesh_env_fog_force(void);
void mesh_env_set_fog_force(int force);

/* Fade fog do trovao (fase 8, race.c da decompilacao): StartFadeFog
 * forca course+V fog=1 e kart fog=0 e poe a tabela achatada em 72
 * (densidade 72/127 em qualquer profundidade) com cor cheia preta
 * (gFadeFogFullColor/FullAlpha nunca sao escritos na decompilacao:
 * valem 0) e offset 0. Segura 72 frames de update, depois desce
 * remaining 72,68,...,4 interpolando tabela/cor/alpha/offset p/ o fog
 * da pista (BuildFadeFog; sem fog na pista a tabela achatada so
 * desce), e no 0 encerra: kart fog=1 permanente e course/V voltam
 * pelo SetCourseModelsFogEnableFlags(0) (ver MeshFogForce).
 * Integracao (fora desta frente): chamar mesh_fade_fog_start() onde o
 * raio e aplicado e mesh_fade_fog_tick() 1x por frame de update da
 * corrida. Enquanto ativo, mesh_set_env substitui os parametros de
 * fog do env pelos do fade (inclusive ligando fog em pista sem fog),
 * preservando fog_force/luzes de quem chama. */
void mesh_fade_fog_start(void);
void mesh_fade_fog_tick(void);
int mesh_fade_fog_active(void);
/* Nivel corrente do fade 0..72 (72 = escurecimento cheio do
 * raio, 0 = sem fade). O main usa p/ escurecer a cor de clear
 * junto: clear azul fixo atras da pista fogada translucida era
 * o artefato azul do raio. */
int mesh_fade_fog_level(void);

/* Ambiente DS (fase 6; fase 7 frente C): luzes + fog da pista.
 * mesh_set_env(NULL) desliga. Direcao = vetor da luz GX (direcao DA luz;
 * difuso = max(0,-dot(normal,dir))). Cores 0..128.
 * Fog GX (W-buffering, FrustumW do original): o depth de 15 bits e a
 * distancia em 12.3 (8*profundidade de view), e o indice da tabela e
 *   x = (8*z - fog_offset) >> (10 - fog_slope)
 * com interpolacao linear entre entradas (x fracionario). Prova: rainbow
 * offset=800 (100 unid.), slope=6 -> fog comeca em 100 unid. e satura
 * em ~164, o far original dela e 162. A calibracao antiga (4*z, shift
 * slope) nunca ligava o fog do rainbow. Densidade/127 mistura a cor p/
 * fog_color e o alpha p/ fog_alpha/31 (fog_alpha NAO e forca da cor).
 * fog_force: MESH_FOG_* aplicado a TODOS os ranges deste desenho; quem
 * chama troca o env entre pista/V/kart/MapObj (ver MeshFogForce).
 *
 * Fase 8: a mistura de COR nao e mais na cor do vertice (pre-textura,
 * sub-aplicava em textura escura). Usa o fog nativo do GS (PRIM.FGE +
 * FOGCOL + coeficiente F por vertice no XYZF2), que o GS aplica DEPOIS
 * da funcao de textura, como o GX: C = (F*Cfrag + (255-F)*FOGCOL)/255
 * com F = 255*(1-densidade/127). O que resta de aproximacao: F e
 * interpolado por vertice (Gouraud), nao recalculado por pixel da
 * profundidade como no DS; triangulo grande com densidade variando
 * muito e subdividido (ver mesh.c) p/ aproximar o por-pixel. O alpha
 * continua misturado por vertice (o fog do GS nao toca alpha; no DS
 * ele mistura p/ fog_alpha). */
typedef struct {
    int lights_on;
    float light_dir[4][3];
    u8 light_color[4][3];
    int fog_on;
    u8 fog_table[32];
    int fog_slope;             /* STAG mFogSlope (registrador, 0..10) */
    int fog_offset;            /* mFogOffset/512 (registrador GX) */
    u8 fog_color[3];           /* 0..128 */
    u8 fog_alpha;              /* 0..31 */
    int fog_force;             /* MESH_FOG_* (0 = flag do material) */
    u8 shininess_table[128];   /* 0..255; zerada = MKDS (see above) */
    float alpha_scale;         /* phase 9: 0 = 1; Teresa alpha/31 */
    u8 tint[3];                /* frente 17: modulacao RGB do vertice
                                  (128 = neutro, 0/0/0 = neutro);
                                  estrela arco-iris no kart/piloto */
} MeshEnv;
void mesh_set_env(const MeshEnv *env);
/* Fase 17: alpha_scale do env corrente sem trocar o resto
 * (MapObj com alpha proprio: teresa/basabasa/itembox). 0 = 1. */
void mesh_env_set_alpha_scale(float scale);
/* Frente 17: tinte do env corrente sem trocar o resto (128 =
 * neutro por canal; 0/0/0 volta ao neutro). Quem chama restaura
 * depois do desenho tingido: mesh_set_env com env zerado tambem
 * limpa, pois copia a struct inteira. */
void mesh_env_set_tint(int r, int g, int b);

/* Densidade de fog GX 0..127 p/ profundidade de view z (unidades de
 * mundo), com interpolacao entre entradas da tabela. Exposta p/ teste. */
float mesh_fog_density(const MeshEnv *env, float z);
/* Erro maximo EXATO (0..127) do fog Gouraud do GS num triangulo
 * de profundidades z[3] e densidades de vertice d[3] (fase 11):
 * o maximo esta sempre numa aresta (fixado 1/z, o erro so varia
 * pelo termo linear) e em cada aresta e calculado analiticamente
 * nos nos da tabela GX + raiz da derivada -- sem amostragem. O
 * estimador amostrado das fases 9/10 subestimava ate 26,8/127.
 * E o criterio da subdivisao adaptativa. Exposto p/ teste. */
float mesh_fog_tri_error(const MeshEnv *env, const float z[3],
                         const float d[3]);
/* Fase 17: vies minimax por triangulo p/ o F do GS: devolve o
 * delta a somar as 3 densidades emitidas (centra os extremos
 * com sinal do erro Gouraud; limitado p/ nao sair de [0,127])
 * e o residuo pos-vies exato em residual_out (pre-quantizacao
 * do F u8). E o que o emit_tri aplica; exposto p/ teste. */
float mesh_fog_tri_bias(const MeshEnv *env, const float z[3],
                        const float d[3], float *residual_out);
/* Coeficiente F do GS (255 = sem fog, 0 = cor cheia do fog) p/ uma
 * densidade GX 0..127, e o valor do registrador FOGCOL (RGB 0..255 a
 * partir do fog_color 0..128). Expostos p/ teste no host. */
int mesh_fog_gs_f(float density127);
u32 mesh_fogcol_value(const MeshEnv *env);

typedef struct {
    const MeshVertex *vertices;
    const u16 *indices;
    const MeshRange *ranges;
    const MeshRangeEx *range_ex; /* paralelo a ranges or NULL */
    const s8 *normals;         /* 3 s8 by vertex (-127..127) or NULL */
    const u8 *vert_nodes;      /* no+1 by vertex (animacao) or NULL */
    const MeshMat34 *node_mats;/* deltas by no deste frame or NULL */
    int node_count;
    const MeshChunk *chunks;   /* NULL = 1 chunk implicito by range */
    u32 vertex_count;
    u32 index_count;
    u32 range_count;
    u32 chunk_count;
    u32 texture_count;
    float origin[3];
    float scale;
    float bbox_min[3];
    float bbox_max[3];
    int soup;                  /* indices sequenciais: vertice usado 1x,
                                  transforma direto no triangulo (sem
                                  cache escreve/copia) */
} Mesh;

/* Valid e aponta Mesh for inside of buf (without copy). 0 = ok. */
int mesh_load(Mesh *out, const void *buf, u32 size);

/* ================= camera ============================================ */
typedef struct {
    float pos[3];
    float right[3], up[3], fwd[3]; /* base ortonormal, fwd = p/ front */
    float fov_y_deg;                /* MKDS uses ~ FOV vertical generoso */
    float near_z, far_z;            /* units of world, near >= 0.5   */
    int width, height;              /* 640x448                          */
    float center_x, center_y;       /* ponto principal em px; 0 = centro
                                       da tela (preview desloca p/ o
                                       retangulo do menu) */
    float clip_x0, clip_x1;         /* retangulo de clip em px; x1<=x0 =
                                       tela inteira (preview nao vaza
                                       p/ cima do texto do menu) */
    float clip_y0, clip_y1;
} MeshCamera;

/* Camera atras do kart: yaw em radianos (0 = kart olhando p/ -Z,
 * positivo gira p/ esquerda/CCW visto de cima, convencao DS). */
/* Fase 19B: aspecto. O framebuffer 640x448 e' exibido em 4:3
 * (PAR do pixel = (4/3)/(640/448) = 0,9333); com focal unico
 * (pixel quadrado) o mundo aparecia espremido 6,7% na
 * horizontal e o FOV-X ficava maior que o do DS (256x192 4:3,
 * half-fov-y 0x157c). focal_x = focal_y*(W/H)/(4/3) restaura
 * o aspecto fisico e o FOV-X original: tan(fov_x/2) =
 * tan(fov_y/2)*4/3. Vale p/ qualquer W (512x448 incluso). */
float mesh_focal_y(const MeshCamera *cam);
float mesh_focal_x(const MeshCamera *cam);
void mesh_camera_behind(MeshCamera *cam, const float kart_pos[3],
                        float kart_yaw, float dist, float height,
                        float look_ahead, float look_height);
void mesh_camera_look_at(MeshCamera *cam, const float eye[3],
                         const float target[3], const float world_up[3]);
/* Igual mesh_camera_behind, mas com o olho ja calculado pelo
 * chamador (ex.: race_camera_eye, que encurta a distancia p/ a
 * camera nao atravessar parede/chao). Alvo = kart + look_ahead. */
void mesh_camera_behind_eye(MeshCamera *cam, const float kart_pos[3],
                            float kart_yaw, const float eye[3],
                            float look_ahead, float look_height);

void mesh_mat_identity(MeshMat34 *out);
void mesh_mat_yaw_pos(MeshMat34 *out, float yaw, const float pos[3]);
/* Frente 41: matriz a partir das linhas de orientacao do kart
 * (row0 = lado/esquerda local +X, row1 = up local +Y, row2 =
 * frente local +Z do modelo convertido). As linhas viram as
 * COLUNAS da matriz: no plano, row=( (-cos,0,sin), (0,1,0),
 * (-sin,0,-cos) ) reproduz mesh_mat_yaw_pos(pi-yaw) exatamente;
 * em rampa/banking o up inclinado (pitch/roll do terreno) entra
 * junto, como a mDrawMatrix do original (tilt x heading). */
void mesh_mat_rows_pos(MeshMat34 *out, const float row[3][3],
                       const float pos[3]);

/* ================= drawing =========================================== */
typedef struct {
    u32 tris_in;
    u32 tris_frustum_culled;  /* chunk or triangle outside do frustum */
    u32 tris_backface_culled;
    u32 tris_clipped;         /* precisaram of clip (near/laterais) */
    u32 tris_out;             /* triangulos enviados to the GS          */
    u32 verts_out;
    u32 dma_bytes;            /* estimativa: 144 B/tri + 32 B/range */
    u32 ranges_drawn;
    u32 verts_transformed;    /* custo EE real (chunk culled not account) */
    u32 chunks_in, chunks_culled;
    u32 fog_tris;             /* tris enviados with fog nativo do GS */
    u32 fog_subdiv_tris;      /* tris extras of the subdivisao anti-Gouraud */
    u32 fog_max_err_x10;      /* maior erro Gouraud residual x10
                                 (erro exato dos tris emitidos) */
    u32 fog_stop_budget;      /* tris c/ error>limiar without split: budget */
    u32 fog_stop_depth;       /* idem: depth of subdivisao */
    u32 fog_stop_edge;        /* idem: tri small other in screen */
    int overflow;             /* buffer of output estourou (not must)*/
} MeshStats;

/* Desenha um mesh. textures[range.texture_id] ja deve estar na VRAM
 * (mesh_texture_upload). stats pode ser NULL.
 * Buffer interno de saida: 4096 vertices (192 KB BSS), flush por lote.
 * Custo DMA: lista STQ do gsKit = 3 quadwords/vertice = 144 B/tri. */
void mesh_draw(GSGLOBAL *gs, const Mesh *mesh, const MeshMat34 *model,
               const MeshCamera *cam, GSTEXTURE *textures,
               MeshStats *stats);

/* Upload de textura p/ VRAM (aloca via gsKit_vram_alloc).
 * psm: GS_PSM_CT32 (clut=NULL) ou GS_PSM_T8 (clut = 256 x u32 RGBA
 * linear, alpha 0..128; swizzle CSM1 feito aqui).
 * data/clut precisam estar alinhados a 64 bytes (memalign) p/ DMA.
 * Retorna 0 ok, <0 erro. Nao libera data (staging e' do chamador). */
int mesh_texture_upload(GSGLOBAL *gs, GSTEXTURE *tex, int width, int height,
                        int psm, const void *data, const void *clut,
                        int filter_linear);

#endif
