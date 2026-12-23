/* mem_blocks.h - arquitetura de blocos de memoria (pedido do
 * ADRIANO 2026-12-22 15:43, a "Mega Man door"):
 *
 *   [loading] -> BLOCO DO MENU residente (arena exclusiva)
 *   confirmar pista -> [portinha: limpa cache/arena do menu]
 *                   -> BLOCO DA CORRIDA (toda a RAM/VRAM p/ ela)
 *   voltar -> [loading: limpa bloco da corrida]
 *          -> BLOCO DO MENU recarregado
 *
 * Este modulo e' puro (sem gsKit/PS2SDK, roda no host test):
 * arena bump com orcamento explicito, estado do bloco atual,
 * contadores de transicao e registro antes/depois p/ detectar
 * vazamento entre idas e voltas. Quem carrega/libera de verdade
 * continua sendo main.c/menu.c/assets.c; aqui ficam as contas
 * e as regras (nunca dois blocos residentes ao mesmo tempo). */
#ifndef MKDS_MEM_BLOCKS_H
#define MKDS_MEM_BLOCKS_H

#include <tamtypes.h>

/* Orcamentos dentro dos 32 MB do EE (reserva de 10 MB do
 * asset_stream: ELF/BSS, DMA gsKit, stack, IOP, fragmentacao;
 * budget de assets = 22 MB).
 *
 * Arena do menu (medido nos assets reais, frente 32):
 *   11 bundles ui/NAME.mk2u (sem hud) 3.833.120 B
 *   27 previews karts/kNN.mk2m      1.515.424 B (upscale frente 28;
 *     a conta antiga de 822.816 B ficou velha e o bloco real de
 *     5.348.544 B ja estourava a arena de 5 MB: os ultimos
 *     previews falhavam em silencio, diag "5105/5120KB")
 *   alinhamento 64 B x 38 arquivos      ~2.4 KB
 *   total                            ~6.06 MB
 * ATENCAO (frente 32, PCSX2): subir a arena p/ 5,5-6,5 MB (todos
 * os previews residentes) adianta o crash latente da selecao de
 * cc->personagem (com 5 MB ele so aparece personagem->kart).
 * Arena fica em 5 MB ate a frente da selecao fechar a causa;
 * o upscale limpo 2x de titulo/fundo (+1.007.808 B, script
 * tools/extractor/upscale_ui_frente32.py --upscale) so entra
 * junto com a arena maior depois disso. Se um arquivo nao
 * couber, o loading marca aquele item como ausente (fallback)
 * em vez de estourar a RAM.
 * Fora da arena, compartilhados (vivem nos dois blocos, nao
 * contam como vazamento): font.mk2f 478.800 B, audio_buf
 * 2,2 MB, manifest ~66 KB, buffers de preview 2x128 KB. */
#define MB_MENU_ARENA_BYTES (5u * 1024u * 1024u)
/* Teto contabil do bloco da corrida (buffers + HUD + cenas):
 * medido ~8-10 MB; 16 MB deixa folga sem invadir a reserva. */
#define MB_RACE_BUDGET_BYTES (16u * 1024u * 1024u)

typedef enum {
    MB_NONE = 0,   /* boot / door (none block resident) */
    MB_MENU = 1,
    MB_RACE = 2
} MbBlock;

typedef struct {
    u8 *base;      /* regiao of the arena (do chamador) */
    u32 cap;
    u32 used;
    u32 peak;
    int allocs;
    int fails;     /* pedidos that not couberam */
} MbArena;

/* Arena bump: alloc devolve NULL (e conta fail) se nao couber;
 * nunca escreve fora. align e' potencia de dois (0/1 = sem). */
void mb_arena_init(MbArena *a, void *base, u32 cap);
void *mb_arena_alloc(MbArena *a, u32 bytes, u32 align);
void mb_arena_reset(MbArena *a);        /* used=0 (peak stays) */
/* Leitura de arquivo de tamanho desconhecido p/ dentro da
 * arena: reserve devolve o ponteiro alinhado e a capacidade
 * restante; depois da leitura, commit avanca so os bytes
 * reais (sem desperdicar o teto). commit(0) = desiste. */
void *mb_arena_reserve(MbArena *a, u32 align, u32 *cap_out);
int mb_arena_commit(MbArena *a, void *ptr, u32 bytes);
u32 mb_arena_free_bytes(const MbArena *a);

/* State global of the blocos. */
void mb_init(void);
MbBlock mb_current(void);
const char *mb_block_name(MbBlock b);
/* Marca o inicio da portinha: bloco atual -> MB_NONE, guarda o
 * residente "before" p/ comparar com o "after" (vazamento). */
void mb_transition_begin(u32 resident_before);
/* Marca o fim: bloco novo residente com resident_after bytes.
 * Retorna a diferenca depois-antes da ULTIMA ida-e-volta
 * completa do mesmo bloco (0 = sem vazamento medido), ou
 * 0x7fffffff se ainda nao ha volta completa p/ comparar. */
int mb_transition_end(MbBlock now, u32 resident_after);
int mb_transition_count(void);          /* doors concluidas */
int mb_menu_loads(void);
int mb_race_loads(void);
/* Last resident medido of each block (0 = never carregou). */
u32 mb_last_resident(MbBlock b);
/* Linha curta p/ tela: "bloco MENU arena 4.66/5.00MB portinhas 2
 * vazamento 0KB" (vazamento so apos ida-e-volta completa). */
int mb_diag_line(char *out, int cap, const MbArena *menu_arena);

#endif
