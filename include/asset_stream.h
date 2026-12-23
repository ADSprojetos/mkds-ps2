/* asset_stream.h - streaming de assets + gerenciamento de memoria
 * nativo PS2 (32 MB RAM EE / 4 MB VRAM GS).
 *
 * Por que cooperativo e nao thread nova: no PS2 o gargalo e' o IOP
 * (loadfile/RPC serializado). Thread EE extra disputando o mesmo
 * loadfile ja travou titulo/input neste projeto (fases 20/21 do
 * audio). Entao a fila e' processada de forma incremental no loop
 * principal, com orcamento de bytes/jobs por frame, reaproveitando
 * a leitura fatiada existente (assets_read_begin/step, 32 KB/frame).
 * O efeito pratico e' o mesmo do streaming classico de PS2: nada
 * carrega tudo no boot, a tela atual tem prioridade, o provavel
 * proximo entra em segundo plano e o que saiu de uso e' evictado.
 *
 * O modulo nao aloca memoria propria (registro fixo em BSS) e nao
 * depende de gsKit/PS2SDK: roda igual no host test. Quem carrega de
 * verdade continua sendo assets.c/ui_assets.c; aqui ficam o
 * registro central, os budgets, a fila e os diagnosticos. */
#ifndef MKDS_ASSET_STREAM_H
#define MKDS_ASSET_STREAM_H

#include <tamtypes.h>

#define AS_RAM_TOTAL_BYTES   (32u * 1024u * 1024u)
#define AS_VRAM_TOTAL_BYTES  (4u * 1024u * 1024u)
/* Reserva fora do budget de assets: ELF/BSS (~4,0 MB), buffers DMA
 * do gsKit (Os_AllocSize 2 MB), stack, threads de audio/IOP e
 * fragmentacao do heap. Assets residentes nao devem passar do
 * restante. */
#define AS_RAM_RESERVED_BYTES (10u * 1024u * 1024u)
#define AS_ASSET_BUDGET_BYTES (AS_RAM_TOTAL_BYTES - AS_RAM_RESERVED_BYTES)

typedef enum {
    AS_CAT_UI = 0,     /* bundles .mk2u of menu/HUD */
    AS_CAT_FONT,       /* font.mk2f */
    AS_CAT_PREVIEW,    /* previews of kart/personagem (cache) */
    AS_CAT_TRACK,      /* pista/cena of the race */
    AS_CAT_KART,       /* karts of the race */
    AS_CAT_AUDIO,      /* MK2A resident (musica/vozes) */
    AS_CAT_CACHE,      /* cache of conteudo do assets.c */
    AS_CAT_BUFFER,     /* buffers fixos (manifest, reserva etc.) */
    AS_CAT_COUNT
} AsCategory;

typedef enum {
    AS_ABSENT = 0,
    AS_QUEUED,
    AS_LOADING,
    AS_RESIDENT,
    AS_EVICTED,
    AS_FAILED
} AsState;

/* Prioridade of the queue: screen current > likely next > opcional. */
typedef enum {
    AS_PRIO_ESSENTIAL = 0,
    AS_PRIO_NEXT = 1,
    AS_PRIO_OPTIONAL = 2
} AsPriority;

#define AS_MAX_ENTRIES 96
#define AS_MAX_QUEUE   48
#define AS_NAME_MAX    48

typedef struct {
    char name[AS_NAME_MAX];
    u8 category;
    u8 state;
    u8 pinned;         /* never evictar (ex.: ui/menu no menu) */
    u8 used;
    int refs;          /* >0 = in uso, not evictar */
    u32 bytes;         /* RAM resident (0 if not resident) */
    u32 last_used;     /* frame do last toque (LRU) */
    int load_count;
    int evict_count;
} AsEntry;

typedef struct {
    u32 ram_total;
    u32 ram_reserved;
    u32 asset_budget;
    u32 resident_bytes;                 /* sum of the categories */
    u32 resident_by_cat[AS_CAT_COUNT];
    u32 budget_by_cat[AS_CAT_COUNT];    /* 0 = without cap own */
    u32 peak_bytes;
    u32 vram_budget;
    u32 vram_used;                      /* informado by the chamador */
    int resident_count;
    int queued_count;
    int loads;
    int evictions;
    int load_failures;
    int alloc_failures;
    int dup_prevented;                  /* cargas duplicadas evitadas */
    u32 frame;
} AsStats;

void as_init(void);
void as_tick(void);                     /* 1x by frame */
u32 as_frame(void);

/* Registro central: mesmo nome+categoria retorna o mesmo id
 * (prevencao de carga duplicada). -1 se registro cheio. */
int as_register(const char *name, AsCategory cat);
const AsEntry *as_entry(int id);
int as_find(const char *name, AsCategory cat);

void as_touch(int id);
void as_ref(int id);
void as_unref(int id);
void as_set_pinned(int id, int pinned);

/* Transicoes of state (quem loads calls). bytes = RAM real. */
void as_mark_loading(int id);
void as_mark_resident(int id, u32 bytes);
void as_mark_evicted(int id);
void as_mark_failed(int id);
void as_note_alloc_failure(void);

/* Categorias agregadas (cache, buffers): fixa o total residente
 * da categoria sem entrada individual. Nao mistura com entradas
 * individuais da mesma categoria (use uma forma ou outra). */
void as_set_category_bytes(AsCategory cat, u32 bytes);

void as_set_budget(AsCategory cat, u32 bytes);
void as_set_vram_used(u32 bytes);
/* 1 if cabe no budget of the category e no budget general of assets. */
int as_can_reside(AsCategory cat, u32 extra_bytes);

/* Eviction LRU: chama evict_fn(id, ctx) p/ cada candidato
 * residente, sem refs e nao pinned, do menos usado p/ o mais
 * usado, ate liberar need_bytes ou max_evict. evict_fn retorna
 * bytes liberados (>0) ou <=0 se nao pode liberar agora (nesse
 * caso o candidato e' pulado nesta chamada). exclude_id nunca e'
 * evictado (o asset que esta entrando). Retorna bytes liberados. */
typedef int (*AsEvictFn)(int id, void *ctx);
u32 as_evict_lru(AsCategory cat, u32 need_bytes, int max_evict,
                 int exclude_id, AsEvictFn evict_fn, void *ctx);
int as_resident_count(AsCategory cat);

/* ---- Queue of streaming incremental ---- */
/* load_fn(ctx) carrega de verdade (bloqueante curto ou um passo);
 * retorna bytes carregados (>0), 0 = ainda nao (reagenda no fim
 * da mesma prioridade) ou <0 = falhou (sai da fila). */
typedef int (*AsLoadFn)(void *ctx);
int as_queue_push(const char *name, AsCategory cat, AsPriority prio,
                  u32 est_bytes, AsLoadFn load_fn, void *ctx);
int as_queue_pending(void);
int as_queue_pending_prio(AsPriority prio);
/* Processa no maximo max_jobs jobs e ~max_bytes estimados nesta
 * chamada (sempre pelo menos 1 job, p/ nao travar a fila num job
 * maior que o orcamento). Retorna quantos jobs concluiram. */
int as_queue_process(u32 max_bytes, int max_jobs);
void as_queue_clear(void);

void as_stats(AsStats *out);
/* Linha curta p/ tela de loading/menu e printf. Ex.:
 * "mem 6.1/22MB pico 7.0 ui2 fila27 ev0 f0" */
int as_diag_line(char *out, int cap);
const char *as_category_name(AsCategory cat);
const char *as_state_name(AsState st);

#endif
