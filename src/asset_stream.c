/* asset_stream.c - ver asset_stream.h.
 * Registro fixo em BSS (sem malloc): o gerenciador de memoria nao
 * pode ser fonte de fragmentacao. Todas as funcoes rodam na thread
 * principal (mesmo contrato do assets.c); sem locks. */
#include <stdio.h>
#include <string.h>
#include "asset_stream.h"

static AsEntry g_entries[AS_MAX_ENTRIES];
static u32 g_cat_bytes[AS_CAT_COUNT];    /* agregado (cache etc.) */
static u32 g_budget[AS_CAT_COUNT];
static u32 g_peak;
static u32 g_vram_used;
static u32 g_frame;
static int g_loads, g_evictions, g_load_failures, g_alloc_failures;
static int g_dup_prevented;

typedef struct {
    char name[AS_NAME_MAX];
    u8 category;
    u8 priority;
    u8 used;
    u32 est_bytes;
    u32 seq;                /* FIFO inside of the same prioridade */
    AsLoadFn load_fn;
    void *ctx;
    int entry_id;
} AsJob;

static AsJob g_queue[AS_MAX_QUEUE];
static u32 g_queue_seq;

static const char *const cat_names[AS_CAT_COUNT] = {
    "ui", "font", "preview", "track", "karts", "audio", "cache",
    "buffers"
};
static const char *const state_names[] = {
    "absent", "queued", "loading", "resident", "evicted",
    "failed"
};

const char *as_category_name(AsCategory cat)
{
    return (cat >= 0 && cat < AS_CAT_COUNT) ? cat_names[cat] : "?";
}

const char *as_state_name(AsState st)
{
    return (st >= AS_ABSENT && st <= AS_FAILED) ? state_names[st]
                                                : "?";
}

void as_init(void)
{
    memset(g_entries, 0, sizeof(g_entries));
    memset(g_queue, 0, sizeof(g_queue));
    memset(g_cat_bytes, 0, sizeof(g_cat_bytes));
    memset(g_budget, 0, sizeof(g_budget));
    /* Tetos por categoria (configuraveis via as_set_budget):
     * UI sob demanda com no maximo ~4 bundles residentes; fonte
     * unica; cache ja tem cap proprio de 2 MB no assets.c. */
    g_budget[AS_CAT_UI] = 2u * 1024u * 1024u;
    g_budget[AS_CAT_FONT] = 768u * 1024u;
    g_budget[AS_CAT_CACHE] = 2u * 1024u * 1024u;
    g_peak = 0;
    g_vram_used = 0;
    g_frame = 0;
    g_loads = g_evictions = g_load_failures = g_alloc_failures = 0;
    g_dup_prevented = 0;
    g_queue_seq = 0;
}

void as_tick(void) { g_frame++; }
u32 as_frame(void) { return g_frame; }

static int valid_id(int id)
{
    return id >= 0 && id < AS_MAX_ENTRIES && g_entries[id].used;
}

int as_find(const char *name, AsCategory cat)
{
    if (!name) return -1;
    for (int i = 0; i < AS_MAX_ENTRIES; i++)
        if (g_entries[i].used && g_entries[i].category == cat &&
            strcmp(g_entries[i].name, name) == 0)
            return i;
    return -1;
}

int as_register(const char *name, AsCategory cat)
{
    if (!name || !name[0] || cat < 0 || cat >= AS_CAT_COUNT)
        return -1;
    int id = as_find(name, cat);
    if (id >= 0) {
        if (g_entries[id].state == AS_RESIDENT ||
            g_entries[id].state == AS_LOADING ||
            g_entries[id].state == AS_QUEUED)
            g_dup_prevented++;
        return id;
    }
    for (int i = 0; i < AS_MAX_ENTRIES; i++) {
        if (g_entries[i].used) continue;
        memset(&g_entries[i], 0, sizeof(g_entries[i]));
        snprintf(g_entries[i].name, AS_NAME_MAX, "%s", name);
        g_entries[i].category = (u8)cat;
        g_entries[i].state = AS_ABSENT;
        g_entries[i].used = 1;
        g_entries[i].last_used = g_frame;
        return i;
    }
    g_alloc_failures++;
    return -1;
}

const AsEntry *as_entry(int id)
{
    return valid_id(id) ? &g_entries[id] : NULL;
}

void as_touch(int id)
{
    if (valid_id(id)) g_entries[id].last_used = g_frame;
}

void as_ref(int id)
{
    if (valid_id(id)) {
        g_entries[id].refs++;
        g_entries[id].last_used = g_frame;
    }
}

void as_unref(int id)
{
    if (valid_id(id) && g_entries[id].refs > 0)
        g_entries[id].refs--;
}

void as_set_pinned(int id, int pinned)
{
    if (valid_id(id)) g_entries[id].pinned = pinned ? 1 : 0;
}

static u32 resident_total(void)
{
    u32 total = 0;
    for (int c = 0; c < AS_CAT_COUNT; c++) total += g_cat_bytes[c];
    for (int i = 0; i < AS_MAX_ENTRIES; i++)
        if (g_entries[i].used &&
            g_entries[i].state == AS_RESIDENT)
            total += g_entries[i].bytes;
    return total;
}

static void note_peak(void)
{
    u32 total = resident_total();
    if (total > g_peak) g_peak = total;
}

void as_mark_loading(int id)
{
    if (valid_id(id)) g_entries[id].state = AS_LOADING;
}

void as_mark_resident(int id, u32 bytes)
{
    if (!valid_id(id)) return;
    AsEntry *e = &g_entries[id];
    if (e->state != AS_RESIDENT) g_loads++;
    e->state = AS_RESIDENT;
    e->bytes = bytes;
    e->load_count++;
    e->last_used = g_frame;
    note_peak();
}

void as_mark_evicted(int id)
{
    if (!valid_id(id)) return;
    AsEntry *e = &g_entries[id];
    if (e->state == AS_RESIDENT) {
        g_evictions++;
        e->evict_count++;
    }
    e->state = AS_EVICTED;
    e->bytes = 0;
    e->refs = 0;
}

void as_mark_failed(int id)
{
    if (!valid_id(id)) return;
    g_entries[id].state = AS_FAILED;
    g_entries[id].bytes = 0;
    g_load_failures++;
}

void as_note_alloc_failure(void) { g_alloc_failures++; }

void as_set_category_bytes(AsCategory cat, u32 bytes)
{
    if (cat < 0 || cat >= AS_CAT_COUNT) return;
    g_cat_bytes[cat] = bytes;
    note_peak();
}

void as_set_budget(AsCategory cat, u32 bytes)
{
    if (cat >= 0 && cat < AS_CAT_COUNT) g_budget[cat] = bytes;
}

void as_set_vram_used(u32 bytes) { g_vram_used = bytes; }

static u32 category_resident(AsCategory cat)
{
    u32 total = g_cat_bytes[cat];
    for (int i = 0; i < AS_MAX_ENTRIES; i++)
        if (g_entries[i].used &&
            g_entries[i].category == cat &&
            g_entries[i].state == AS_RESIDENT)
            total += g_entries[i].bytes;
    return total;
}

int as_can_reside(AsCategory cat, u32 extra_bytes)
{
    if (cat < 0 || cat >= AS_CAT_COUNT) return 0;
    if (g_budget[cat] &&
        category_resident(cat) + extra_bytes > g_budget[cat])
        return 0;
    return resident_total() + extra_bytes <= AS_ASSET_BUDGET_BYTES;
}

int as_resident_count(AsCategory cat)
{
    int n = 0;
    for (int i = 0; i < AS_MAX_ENTRIES; i++)
        if (g_entries[i].used &&
            g_entries[i].category == cat &&
            g_entries[i].state == AS_RESIDENT)
            n++;
    return n;
}

u32 as_evict_lru(AsCategory cat, u32 need_bytes, int max_evict,
                 int exclude_id, AsEvictFn evict_fn, void *ctx)
{
    if (!evict_fn || max_evict <= 0) return 0;
    u32 freed = 0;
    int done = 0;
    /* Selecao repetida do LRU: registro pequeno (96), sem ordenar
     * nem alocar. Candidato que nao libera e' marcado p/ nao
     * tentar de novo nesta chamada (last_used temporario nao:
     * usa um bitmap local). */
    u8 tried[AS_MAX_ENTRIES / 8];
    memset(tried, 0, sizeof(tried));
    while (done < max_evict && freed < need_bytes) {
        int best = -1;
        for (int i = 0; i < AS_MAX_ENTRIES; i++) {
            AsEntry *e = &g_entries[i];
            if (!e->used || e->category != cat ||
                e->state != AS_RESIDENT || e->pinned ||
                e->refs > 0 || i == exclude_id ||
                (tried[i / 8] & (1u << (i % 8))))
                continue;
            if (best < 0 ||
                e->last_used < g_entries[best].last_used)
                best = i;
        }
        if (best < 0) break;
        tried[best / 8] |= (u8)(1u << (best % 8));
        int got = evict_fn(best, ctx);
        if (got > 0) {
            freed += (u32)got;
            done++;
        }
    }
    return freed;
}

/* ---- queue ---- */

int as_queue_push(const char *name, AsCategory cat, AsPriority prio,
                  u32 est_bytes, AsLoadFn load_fn, void *ctx)
{
    if (!name || !load_fn) return -1;
    for (int i = 0; i < AS_MAX_QUEUE; i++) {
        if (g_queue[i].used && g_queue[i].category == cat &&
            strcmp(g_queue[i].name, name) == 0) {
            g_dup_prevented++;
            return 0; /* already this in the queue: not duplica */
        }
    }
    int id = as_register(name, cat);
    if (id >= 0 && g_entries[id].state == AS_RESIDENT) {
        g_dup_prevented++;
        return 0; /* already resident: nothing a do */
    }
    for (int i = 0; i < AS_MAX_QUEUE; i++) {
        if (g_queue[i].used) continue;
        AsJob *j = &g_queue[i];
        memset(j, 0, sizeof(*j));
        snprintf(j->name, AS_NAME_MAX, "%s", name);
        j->category = (u8)cat;
        j->priority = (u8)prio;
        j->est_bytes = est_bytes;
        j->seq = ++g_queue_seq;
        j->load_fn = load_fn;
        j->ctx = ctx;
        j->entry_id = id;
        j->used = 1;
        if (id >= 0 && g_entries[id].state != AS_RESIDENT)
            g_entries[id].state = AS_QUEUED;
        return 1;
    }
    g_alloc_failures++;
    return -1;
}

int as_queue_pending(void)
{
    int n = 0;
    for (int i = 0; i < AS_MAX_QUEUE; i++)
        if (g_queue[i].used) n++;
    return n;
}

int as_queue_pending_prio(AsPriority prio)
{
    int n = 0;
    for (int i = 0; i < AS_MAX_QUEUE; i++)
        if (g_queue[i].used && g_queue[i].priority == prio) n++;
    return n;
}

void as_queue_clear(void)
{
    for (int i = 0; i < AS_MAX_QUEUE; i++) {
        if (!g_queue[i].used) continue;
        int id = g_queue[i].entry_id;
        if (valid_id(id) && g_entries[id].state == AS_QUEUED)
            g_entries[id].state = AS_ABSENT;
        g_queue[i].used = 0;
    }
}

int as_queue_process(u32 max_bytes, int max_jobs)
{
    int done = 0;
    u32 spent = 0;
    while (done < max_jobs) {
        int best = -1;
        for (int i = 0; i < AS_MAX_QUEUE; i++) {
            if (!g_queue[i].used) continue;
            if (best < 0 ||
                g_queue[i].priority < g_queue[best].priority ||
                (g_queue[i].priority == g_queue[best].priority &&
                 g_queue[i].seq < g_queue[best].seq))
                best = i;
        }
        if (best < 0) break;
        AsJob job = g_queue[best];
        if (done > 0 && spent + job.est_bytes > max_bytes)
            break; /* budget do frame acabou */
        g_queue[best].used = 0;
        if (job.entry_id >= 0) as_mark_loading(job.entry_id);
        int rc = job.load_fn(job.ctx);
        spent += job.est_bytes;
        if (rc > 0) {
            if (job.entry_id >= 0)
                as_mark_resident(job.entry_id, (u32)rc);
            done++;
        } else if (rc == 0) {
            /* Ainda nao: volta p/ fila (fim da prioridade). O
             * chamador garante progresso futuro (ex.: leitor
             * ocupado); conta como job do frame p/ nao girar. */
            job.seq = ++g_queue_seq;
            job.used = 1;
            g_queue[best] = job;
            if (job.entry_id >= 0 &&
                g_entries[job.entry_id].state == AS_LOADING)
                g_entries[job.entry_id].state = AS_QUEUED;
            done++;
            break;
        } else {
            if (job.entry_id >= 0) as_mark_failed(job.entry_id);
            done++;
        }
    }
    return done;
}

void as_stats(AsStats *out)
{
    if (!out) return;
    memset(out, 0, sizeof(*out));
    out->ram_total = AS_RAM_TOTAL_BYTES;
    out->ram_reserved = AS_RAM_RESERVED_BYTES;
    out->asset_budget = AS_ASSET_BUDGET_BYTES;
    for (int c = 0; c < AS_CAT_COUNT; c++) {
        out->resident_by_cat[c] = category_resident((AsCategory)c);
        out->budget_by_cat[c] = g_budget[c];
        out->resident_bytes += out->resident_by_cat[c];
    }
    out->peak_bytes = g_peak;
    out->vram_budget = AS_VRAM_TOTAL_BYTES;
    out->vram_used = g_vram_used;
    for (int i = 0; i < AS_MAX_ENTRIES; i++)
        if (g_entries[i].used &&
            g_entries[i].state == AS_RESIDENT)
            out->resident_count++;
    out->queued_count = as_queue_pending();
    out->loads = g_loads;
    out->evictions = g_evictions;
    out->load_failures = g_load_failures;
    out->alloc_failures = g_alloc_failures;
    out->dup_prevented = g_dup_prevented;
    out->frame = g_frame;
}

int as_diag_line(char *out, int cap)
{
    if (!out || cap <= 0) return -1;
    AsStats s;
    as_stats(&s);
    /* MB with 1 house without float printf (EE): whole in decimos. */
    unsigned cur10 = (unsigned)((s.resident_bytes * 10u) /
                                (1024u * 1024u));
    unsigned peak10 = (unsigned)((s.peak_bytes * 10u) /
                                 (1024u * 1024u));
    unsigned bud = (unsigned)(s.asset_budget / (1024u * 1024u));
    return snprintf(out, (size_t)cap,
                    "mem %u.%u/%uMB peak %u.%u ui%d q%d ev%d f%d",
                    cur10 / 10, cur10 % 10, bud,
                    peak10 / 10, peak10 % 10,
                    as_resident_count(AS_CAT_UI),
                    s.queued_count, s.evictions,
                    s.load_failures + s.alloc_failures);
}
