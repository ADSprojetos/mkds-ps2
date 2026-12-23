/* MKDS-PS2 - base de runtime nativo offline (sem assets Nintendo).
 * Port em construcao: este cabecalho define o contrato entre os modulos.
 * O jogo completo NAO esta portado ainda; ver docs/ROADMAP.md. */
#ifndef MKDS_PS2_H
#define MKDS_PS2_H

#include <tamtypes.h>
#include <gsKit.h>
#include <gsFontM.h>

/* ---- Tela unica 4:3 CRT (TV de tubo da epoca do PS2) ----
 * Saida NTSC interlaced 640x448i (GS_MODE_NTSC + GS_INTERLACED +
 * GS_FIELD, aspecto 4:3, sem widescreen). Plano B documentado:
 * 512x448i (compilar com -DMKDS_SCREEN_W=512) libera ~573 KB de VRAM
 * p/ texturas se uma pista estourar; o HUD acompanha a largura. */
#ifndef MKDS_SCREEN_W
#define MKDS_SCREEN_W   640
#endif
#define MKDS_SCREEN_H   448
#define MKDS_FPS        60    /* logic fixed 60 Hz, equal to the DS */
/* Area safe of CRT (overscan ~5%): HUD/minimapa only inside daqui. */
#define MKDS_SAFE_LEFT  32.0f
#define MKDS_SAFE_RIGHT ((float)MKDS_SCREEN_W - 40.0f) /* margem extra: LAP/START cortavam */
#define MKDS_SAFE_TOP   22.0f
#define MKDS_SAFE_BOT   426.0f

/* ---- Entry DualShock 2 (libpad) ---- */
typedef struct {
    u16 buttons;        /* mask PAD_* (0 = pressionado, convencao libpad already invertida here) */
    u16 pressed;        /* edge of rising in this frame */
    float lx, ly;       /* analog esquerdo  -1..1 (direction / cursor do emblem) */
    float rx, ry;       /* analogico direito   -1..1 (sem funcao;
                           olhar p/ tras e' Triangulo/R3, pad_map.h) */
    int connected;
} MkdsPad;

int  pad_input_init(void);
void pad_input_poll(MkdsPad *out);
void pad_input_set_rpc_allowed(int allowed); /* phase 21 */
/* Frente 26: pulso de vibracao (motor grande 0..255 por N
 * frames de poll; quem chama gateia pela opcao save.options[3]).
 * Sem actuator/RPC pausado = silencio. Ver pad_input.c. */
void pad_input_rumble_pulse(int big, int frames);
void pad_input_rumble_stop(void);

/* ---- State of race p/ HUD (phase 2: values reais of the fisica) ---- */
typedef struct {
    int   frame;            /* frames of race (60 Hz) */
    int   lap;              /* 1..3 */
    int   position;         /* 1..8 */
    int   item;             /* legado: 0=none 1=mushroom 2=shell */
    int   item_id;          /* ITEM_* of items.h (19=none) */
    int   roulette_running, roulette_upper, roulette_lower;
    int   roulette_scroll;  /* 0..32 px DS (roulette original) */
    int   countdown;        /* frames until o GO (0 = correndo) */
    int   finished;         /* player cruzou a finish */
    int   drifting, boosting;
    float kart_x[8], kart_y[8]; /* minimap normalizado 0..1, [0]=player */
    const float *map_pts;   /* tracado real (EPOI) normalizado x,y... */
    int   map_pt_count;
    /* Frente 15: duas vistas no SELECT (minimap.h):
     * 0=cabecinhas+itens sobre o tracado, 1=tracado limpo. */
    int   minimap_mode;
    int   kart_char[8];     /* character do menu 0..11 (cabecinha) */
    int   kart_rank[8];     /* position 1..8 (ordem/stagger no map) */
    int   kart_held[8];     /* ITEM_* na mao/efeito ativo do oponente
                               (badge); 19=nenhum, -2=roleta girando */
    int   active_karts;     /* 1..8: only esses has cabecinha (TT=1) */
    /* Objetos de item no mundo (casco/banana/bomba/boo...) p/ a
     * vista das cabecinhas, normalizados como os karts.
     * threat=1: mirando/chegando no jogador (anel pulsante). */
    struct { float x, y; int item_id; int threat; } map_items[16];
    int   map_item_count;
    int   laps_total;       /* laps of the race (3; Battle=0 without LAP) */
    float map_aspect;       /* largura/altura do tracado (0=vertical) */
    char  extra[64];        /* line of mode (Battle/Mission/TT) */
    char  status[48];
} MkdsRaceState;

/* ---- HUD unificado 4:3 (engine/hud.c) ---- */
void hud_draw(GSGLOBAL *gs, GSFONTM *font, const MkdsRaceState *st);
/* Caixa de item/HUD originais (ui/hud.mk2u): pre-carrega icones no
 * load da corrida (roleta sem lag) e invalida apos vram_clear. */
void hud_ui_preupload(GSGLOBAL *gs);
void hud_ui_invalidate(void);
void hud_ui_release(void); /* frees hud.mk2u outside of the race */
u32 hud_ui_resident_bytes(void); /* block of the race: diag */
/* Frente 1: icone real do item (roleta, ui/hud.mk2u ja residente)
 * centrado em (cx,cy), meia-largura/altura em px, no z dado.
 * 1 = desenhou; 0 = sem bundle/icone (fallback do chamador).
 * item_id = ITEM_* (0..17). Zero VRAM nova: mesma textura da
 * roleta, pre-carregada no load da corrida. */
int hud_draw_item_icon(GSGLOBAL *gs, int item_id, float cx, float cy,
                       float half_w, float half_h, int z);
void scene_draw_placeholder(GSGLOBAL *gs, const MkdsRaceState *st);
/* Screen without assets: instrucoes + diagnostic of paths tentados. */
/* Menu inicial simple (phase 3; menus completos = phase 4). */
void hud_draw_menu(GSGLOBAL *gs, GSFONTM *font, int cc, int audio_state,
                   const char *audio_diag);
/* Screen of boot with a stage current (never screen black without diagnostic). */
void hud_draw_boot(GSGLOBAL *gs, GSFONTM *font, const char *etapa);
void hud_draw_no_assets(GSGLOBAL *gs, GSFONTM *font, const char *report,
                        int have_track, int have_kart, int have_race);

/* ---- Save Memory Card mc0:/mc1: (src/save_mc.c) ----
 * Formato proprio versionado (NAO e o save do DS), serializado em
 * bytes little-endian campo a campo (sem depender de padding da
 * struct): v1 = layout original; v2 = atual (desbloqueios,
 * trofeus/estrelas por cilindrada x copa, recordes TT com
 * personagem/kart, ranking de missoes, emblema, opcoes).
 * save_deserialize aceita v1 (migra p/ v2) e v2, sempre com
 * checksum. As funcoes puras (sem libmc) rodam no host test. */
#define MKDS_SAVE_MAGIC   0x4D4B4453u /* 'MKDS' */
#define MKDS_SAVE_VERSION 2u
#define MKDS_SAVE_V1_SIZE 816u  /* bytes do file v1 (layout EE) */
#define MKDS_SAVE_V2_SIZE 1024u /* bytes do file v2 (with folga) */

/* Indices of cilindrada usados in trophy/stars/cc_unlocked. */
enum { MKDS_CC_50 = 0, MKDS_CC_100, MKDS_CC_150, MKDS_CC_MIRROR,
       MKDS_CC_COUNT };
/* Trophy: 0=none 1=bronze 2=silver 3=ouro. Stars: 0..3. */

typedef struct {
    u32 magic;
    u32 version;              /* always MKDS_SAVE_VERSION in memory */
    u8  cups_unlocked;        /* legado v2: OR of the 4 classes
                                 (build old le only this byte) */
    u8  cups_unlocked_by_cc[MKDS_CC_COUNT]; /* frente 25: copa
                                 desbloqueia POR cilindrada, como
                                 o original (flags 0..15 da
                                 decompilacao); folga 996..999 */
    u8  kart_appear_level;    /* frente 25: 1..4 (kart_appear.ktbl);
                                 folga 1000. 2=3o kart proprio,
                                 3=7 karts, 4=todos (menu ainda
                                 so lista os 3 proprios) */
    u8  cc_unlocked;          /* bitmask MKDS_CC_* */
    u16 chars_unlocked;       /* bitmask 12 characters */
    u64 karts_unlocked;       /* bitmask 36 karts (char*3+slot) */
    u8  trophy[MKDS_CC_COUNT][8]; /* [cc][cup] 0..3 */
    u8  stars[MKDS_CC_COUNT][8];  /* [cc][cup] 0..3 stars */
    u8  mission_rank[63];     /* 7 fases x 9 (8 missoes + chefe):
                                 grade-1 (1..6 = C,B,A,1*,2*,3*),
                                 0 = sem nota (fase 6, inalterado) */
    u32 best_lap_ms[32];      /* Time Trials, 0 = without record */
    u32 best_total_ms[32];
    u8  tt_char[32];          /* character do record, 0xFF = none */
    u8  tt_kart[32];          /* kart (0..35) do record, 0xFF = none */
    u8  emblem[32 * 32 / 2];  /* emblem 32x32, 4bpp (nibble alto=esq) */
    u8  options[8];           /* [0]musica 0..10 [1]efeitos 0..10
                                 [2]minimapa 0=cabecinhas 1=tracado
                                 (legado 2=oculto) [3]vibracao 0/1
                                 [4]=0xA5 som migrado/ligado */
    u8  last_mode, last_cc, last_char, last_kart; /* resume selection */
    u32 checksum;             /* only no file; in memory e ignorado */
} MkdsSave;

/* Functions puras of serializacao (without libmc; host-testaveis). */
void save_defaults(MkdsSave *out); /* new game: 8 chars, 4 copas... */
/* Frente 25: sanea campos e RE-deriva desbloqueios da matriz de
 * trofeus (copas por classe, personagens secretos, Mirror, nivel
 * de karts), sem nunca re-trancar bit ja gravado. E' a migracao
 * do save antigo (mascara unica de copas) e o reparo de save com
 * trofeu ouro sem o bit correspondente. Chamado no deserialize;
 * o main chama apos gravar trofeu novo no fim da copa. */
void save_recompute_unlocks(MkdsSave *save);
u32  save_serialized_size(void);   /* == MKDS_SAVE_V2_SIZE */
/* Serializa v2 in buf; returns bytes escritos or <0 if not couber. */
int  save_serialize(const MkdsSave *in, u8 *buf, u32 cap);
/* Le v1 (migra) or v2 of buf[0..size); 0=ok, <0=invalido/checksum. */
int  save_deserialize(MkdsSave *out, const u8 *buf, u32 size);

int save_mc_init(void);
int save_mc_load(MkdsSave *out);          /* 0=ok, <0=without save/erro */
int save_mc_store(const MkdsSave *in);    /* 0=ok, <0=error */
/* Ghost TT no Memory Card (MKDSPS2/GHOSTnn.GHO, format modes.h). */
int ghost_mc_store_file(const char *filename, const u8 *buf, u32 len);
int ghost_mc_load_file(const char *filename, u8 *buf, u32 cap);

/* ---- Assets externos (assets.c): folder do ELF, host:, mass:, mc0: ---- */
void assets_init(const char *argv0);
void assets_mass_init(void); /* pilha BDM embutida p/ mass: no PS2 real */
/* Fase 15D: familia do aparelho do ELF ("cdrom"/"mass"/"host"/
 * "mc"/""). Audio tenta o audsrv.irx desse aparelho primeiro. */
const char *assets_boot_family(void);
const char *assets_report(void); /* attempts, p/ screen of diagnostic */
/* Correcao2: linha acumulada p/ o titulo: argv0 cru, familia,
 * pilha BDM (quantos IRX subiram/montagem) e pasta de assets
 * que acertou (g_pin). Escreve em buf e devolve buf. */
void assets_diag_line(char *buf, int cap);
/* Pasta do ELF derivada do argv0 ("mass:/APPS/MKDSPS2/"), com
 * barra final; 1 se derivou, 0 sem argv0/sem ':'/cdrom (ISO ja
 * tem caminhos proprios). Audio usa p/ <pasta>/audsrv.irx. */
int assets_elf_dir(char *out, int cap);
/* Fase 16: ultimo arquivo que falhou, nomeado ("falta tracks/t01.mk2m
 * (nao achado) - copie a pasta assets INTEIRA..."); "" se nenhum.
 * A tela de erro do start_race deve mostrar isto e ESPERAR o
 * jogador (antes a mensagem era sobrescrita no frame seguinte e
 * parecia que "only Figure-8 works"). */
const char *assets_last_missing(void);
int assets_load_file(const char *name, void *buf, u32 buf_size);
/* Leitura fatiada (fase 20, diff Claude): chame begin 1x e step
 * 1x por frame. begin: 0 em andamento, >0 pronto (cache), <0
 * falhou. step: 0 continua, >0 bytes (pronto), -1 falhou, -2
 * grande demais. Uma leitura por vez. */
int assets_read_begin(const char *name, void *buf, u32 buf_size);
int assets_read_step(u32 max_bytes);
int assets_read_busy(void);
void assets_read_cancel(void);
/* Blocos de memoria: limpa o cache de conteudo inteiro (ate
 * 2 MB) na portinha menu<->corrida; devolve bytes liberados. */
u32 assets_cache_clear(void);
u32 assets_cache_bytes(void);
/* Diagnostico/watchdog da leitura fatiada: progresso monotonico
 * (passos de busca + bytes) e nome pedido ("" se livre). */
u32 assets_read_progress(void);
const char *assets_read_name(void);
/* Fase 14 (carregamento): existe sem ler (boot sem pre-carregar a
 * corrida), progresso real por arquivo p/ a tela "Loading... N%"
 * e estatisticas de sondagem/cache p/ diagnostico. O callback roda
 * na thread principal, apos cada assets_load_file; file_bytes<=0 =
 * ausente/grande demais. assets_progress_reset() zera a sessao
 * (chamar no inicio de load_race_assets). */
int assets_exists(const char *name);
typedef void (*AssetsProgressCb)(const char *name, int file_bytes,
                                 u32 session_bytes, int session_files,
                                 void *ctx);
void assets_set_progress_cb(AssetsProgressCb cb, void *ctx);
/* Correcao2 (trava selecao->corrida no PS2 real): pulso DURANTE
 * a leitura sincrona de um arquivo grande (a cada ~256 KB
 * lidos). O progress_cb so dispara no FIM de cada arquivo --
 * num fread de 1,5 MB via USB/BDM a tela ficava congelada o
 * arquivo inteiro, indistinguivel de trava. cb(name, bytes
 * lidos ate agora, ctx); NULL desliga. */
typedef void (*AssetsPulseCb)(const char *name, u32 bytes_read,
                              void *ctx);
void assets_set_pulse_cb(AssetsPulseCb cb, void *ctx);
void assets_progress_reset(void);
void assets_load_stats(int *probes, int *files, u32 *bytes,
                       int *cache_hits, int *neg_hits);

/* ---- Modes offline (modes/modes.c): stubs documentados ---- */
typedef enum {
    MODE_GRAND_PRIX = 0,  /* 50/100/150/Mirror, 8 cups, trofeus/estrelas */
    MODE_TIME_TRIAL,      /* records + ghost no Memory Card */
    MODE_VS_OFFLINE,      /* until 7 bots, rules customizaveis */
    MODE_BATTLE,          /* Balloon (L2 enche) + Shine Runners */
    MODE_MISSION,         /* 7 phases + bosses */
    MODE_EMBLEM_EDITOR    /* 32x32, cursor D-Pad/analogico */
} MkdsMode;

const char *mode_name(MkdsMode m);
int mode_is_implemented(MkdsMode m); /* today: tudo 0, exceto o loop/HUD demo */

#endif
