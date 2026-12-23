/* mem_blocks.c - see mem_blocks.h. Puro/host-testavel. */
#include <stdio.h>
#include <string.h>
#include "mem_blocks.h"

void mb_arena_init(MbArena *a, void *base, u32 cap)
{
    if (!a) return;
    a->base = (u8 *)base;
    a->cap = base ? cap : 0;
    a->used = 0;
    a->peak = 0;
    a->allocs = 0;
    a->fails = 0;
}

void *mb_arena_alloc(MbArena *a, u32 bytes, u32 align)
{
    if (!a || !a->base || bytes == 0) {
        if (a) a->fails++;
        return NULL;
    }
    u32 off = a->used;
    if (align > 1) {
        u32 mask = align - 1;
        /* align nao-potencia-de-dois: recusa in time of desalinhar */
        if (align & mask) { a->fails++; return NULL; }
        off = (off + mask) & ~mask;
    }
    /* sem overflow de u32: off <= cap sempre, bytes comparado
     * contra o restante, nunca somado antes de checar */
    if (off > a->cap || bytes > a->cap - off) {
        a->fails++;
        return NULL;
    }
    a->used = off + bytes;
    if (a->used > a->peak) a->peak = a->used;
    a->allocs++;
    return a->base + off;
}

void mb_arena_reset(MbArena *a)
{
    if (!a) return;
    a->used = 0;
    a->allocs = 0;
    /* peak/fails ficam: diagnostic of the session */
}

void *mb_arena_reserve(MbArena *a, u32 align, u32 *cap_out)
{
    if (cap_out) *cap_out = 0;
    if (!a || !a->base) return NULL;
    u32 off = a->used;
    if (align > 1) {
        u32 mask = align - 1;
        if (align & mask) return NULL;
        off = (off + mask) & ~mask;
    }
    if (off >= a->cap) return NULL;
    if (cap_out) *cap_out = a->cap - off;
    return a->base + off;
}

int mb_arena_commit(MbArena *a, void *ptr, u32 bytes)
{
    if (!a || !a->base || !ptr) return -1;
    u32 off = (u32)((u8 *)ptr - a->base);
    if (off < a->used || off > a->cap || bytes > a->cap - off) {
        a->fails++;
        return -1;
    }
    a->used = off + bytes;
    if (a->used > a->peak) a->peak = a->used;
    a->allocs++;
    return 0;
}

u32 mb_arena_free_bytes(const MbArena *a)
{
    if (!a || a->used >= a->cap) return 0;
    return a->cap - a->used;
}

static MbBlock g_current;
static int g_transitions;
static int g_menu_loads, g_race_loads;
static u32 g_last_resident[3];
static u32 g_before;        /* resident before of the door */
static int g_leak_valid;    /* already houve ida-e-volta comparavel */
static int g_leak_bytes;    /* depois-antes do same block */

void mb_init(void)
{
    g_current = MB_NONE;
    g_transitions = 0;
    g_menu_loads = 0;
    g_race_loads = 0;
    memset(g_last_resident, 0, sizeof(g_last_resident));
    g_before = 0;
    g_leak_valid = 0;
    g_leak_bytes = 0;
}

MbBlock mb_current(void) { return g_current; }

const char *mb_block_name(MbBlock b)
{
    return b == MB_MENU ? "MENU" : b == MB_RACE ? "RACE" : "-";
}

void mb_transition_begin(u32 resident_before)
{
    g_before = resident_before;
    g_current = MB_NONE;
}

int mb_transition_end(MbBlock now, u32 resident_after)
{
    if (now != MB_MENU && now != MB_RACE) return 0x7fffffff;
    /* Vazamento: mesmo bloco carregado de novo com mais bytes
     * residentes do que da vez anterior = algo da ida anterior
     * nao foi liberado. Comparar com o ultimo residente DESTE
     * bloco (nao com o bloco oposto da portinha). */
    if (g_last_resident[now] > 0) {
        g_leak_bytes = (int)resident_after -
                       (int)g_last_resident[now];
        g_leak_valid = 1;
    }
    g_last_resident[now] = resident_after;
    g_current = now;
    g_transitions++;
    if (now == MB_MENU) g_menu_loads++;
    else g_race_loads++;
    (void)g_before;
    return g_leak_valid ? g_leak_bytes : 0x7fffffff;
}

int mb_transition_count(void) { return g_transitions; }
int mb_menu_loads(void) { return g_menu_loads; }
int mb_race_loads(void) { return g_race_loads; }

u32 mb_last_resident(MbBlock b)
{
    if (b != MB_MENU && b != MB_RACE) return 0;
    return g_last_resident[b];
}

int mb_diag_line(char *out, int cap, const MbArena *menu_arena)
{
    if (!out || cap <= 0) return 0;
    unsigned arena_used_kb = menu_arena
        ? (unsigned)(menu_arena->used / 1024u) : 0;
    unsigned arena_cap_kb = menu_arena
        ? (unsigned)(menu_arena->cap / 1024u) : 0;
    if (g_leak_valid)
        return snprintf(out, (size_t)cap,
            "block %s arena %u/%uKB doors %d leak %dKB",
            mb_block_name(g_current), arena_used_kb, arena_cap_kb,
            g_transitions, g_leak_bytes / 1024);
    return snprintf(out, (size_t)cap,
        "block %s arena %u/%uKB doors %d",
        mb_block_name(g_current), arena_used_kb, arena_cap_kb,
        g_transitions);
}
