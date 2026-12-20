/* items.c - ver include/items.h (o que e 1:1 x aproximacao).
 * Pesos abaixo: Item/ItemSlotList.dat da ROM europeia do usuario,
 * na ordem ITEM_INFO_*; linhas somam 200. Tabelas Wi-Fi do arquivo
 * nao entram (sem online). */
#include <string.h>
#include <math.h>
#include "items.h"
#include "fase6.h"

#define FX_ONE_I 4096
#define FXI(x) ((s32)((x) * 4096.0f))

static const u8 w_gp_human[8][ITEM_COUNT] = {
    {45,0,90,35,0,0,0,0,0,0,30,0,0,0,0,0,0,0},
    {25,55,30,20,30,0,10,0,0,15,15,0,0,0,0,0,0,0},
    {15,40,15,10,40,10,20,0,0,25,5,5,0,0,0,10,5,0},
    {5,25,5,0,45,30,20,10,0,20,0,15,0,0,0,15,10,0},
    {0,20,0,0,40,55,10,20,0,10,0,15,10,0,0,10,10,0},
    {0,10,0,0,35,60,0,15,10,0,0,5,25,15,10,5,10,0},
    {0,0,0,0,10,70,0,0,20,0,0,0,40,35,20,0,5,0},
    {0,0,0,0,0,30,0,0,45,0,0,0,25,55,45,0,0,0},
};
static const u8 w_gp_cpu[8][ITEM_COUNT] = {
    {60,15,50,35,10,0,0,0,0,0,30,0,0,0,0,0,0,0},
    {25,70,35,20,20,0,10,0,0,5,15,0,0,0,0,0,0,0},
    {35,35,25,10,40,15,15,0,0,15,5,0,0,0,0,5,0,0},
    {30,30,20,5,40,25,15,10,0,10,0,0,0,0,0,10,5,0},
    {30,15,15,0,45,35,10,15,0,10,0,0,5,0,0,10,10,0},
    {25,0,15,0,70,40,0,15,0,5,0,0,10,5,0,5,10,0},
    {15,0,5,0,70,45,0,15,0,0,0,0,20,15,10,0,5,0},
    {10,0,0,0,30,55,0,0,25,0,0,0,25,30,25,0,0,0},
};
static const u8 w_vs_human[8][ITEM_COUNT] = {
    {40,0,90,35,0,0,0,0,0,0,35,0,0,0,0,0,0,0},
    {30,60,30,15,25,0,5,0,0,10,20,0,0,0,0,5,0,0},
    {15,45,15,10,35,15,20,0,0,20,5,5,0,0,0,10,5,0},
    {5,30,5,0,45,30,20,10,0,15,0,15,0,0,0,15,10,0},
    {0,20,0,0,40,55,15,20,0,5,0,15,10,0,0,10,10,0},
    {0,10,0,0,35,65,0,20,0,0,0,10,30,15,0,5,10,0},
    {0,5,0,0,10,75,0,10,0,0,0,0,35,45,15,0,5,0},
    {0,0,0,0,0,25,0,0,35,0,0,0,35,60,45,0,0,0},
};
static const u8 w_vs_cpu[8][ITEM_COUNT] = {
    {80,15,45,30,0,0,0,0,0,0,30,0,0,0,0,0,0,0},
    {25,70,30,20,20,0,10,0,0,5,15,0,0,0,0,5,0,0},
    {35,35,25,15,35,10,15,0,0,15,5,0,0,0,0,10,0,0},
    {30,25,20,10,35,25,15,15,0,10,0,0,0,0,0,10,5,0},
    {30,10,15,5,45,35,10,20,0,5,0,0,5,0,0,10,10,0},
    {25,0,10,0,65,45,5,20,0,0,0,0,10,5,0,5,10,0},
    {15,0,5,0,60,55,0,20,0,0,0,0,25,15,0,0,5,0},
    {10,0,0,0,20,60,0,0,25,0,0,0,20,30,35,0,0,0},
};
static const u8 w_balloon_human[3][ITEM_COUNT] = {
    {65,35,45,25,20,0,5,0,0,0,5,0,0,0,0,0,0,0},
    {35,55,15,10,20,10,15,0,0,15,15,0,5,0,0,5,0,0},
    {10,80,0,0,2,13,10,0,0,10,0,20,25,5,0,10,15,0},
};
static const u8 w_balloon_cpu[3][ITEM_COUNT] = {
    {95,35,20,15,25,0,10,0,0,0,0,0,0,0,0,0,0,0},
    {75,55,0,0,20,5,15,0,0,10,0,0,5,0,0,10,5,0},
    {15,80,0,0,15,10,10,0,0,20,0,0,25,0,0,10,15,0},
};
static const u8 w_shine_human[3][ITEM_COUNT] = {
    {60,40,50,25,10,0,15,0,0,0,0,0,0,0,0,0,0,0},
    {35,60,15,10,10,5,20,0,0,25,15,0,0,0,0,5,0,0},
    {5,70,0,0,1,4,15,0,15,10,0,35,25,0,0,5,15,0},
};
static const u8 w_shine_cpu[3][ITEM_COUNT] = {
    {90,40,25,15,20,0,10,0,0,0,0,0,0,0,0,0,0,0},
    {70,65,5,5,15,0,20,0,0,10,0,0,5,0,0,5,0,0},
    {10,85,0,0,8,2,10,0,20,20,0,0,20,0,0,10,15,0},
};
static const u8 w_forced[11][ITEM_COUNT] = {
    {0,0,200,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,200,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,200,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0,0,0,200,0,0,0,0,0},
    {1,0,0,0,0,0,0,0,0,199,0,0,0,0,0,0,0,0},
    {0,0,100,0,100,0,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,1,0,0,9,190,0,0,0,0,0,0,0,0,0,0,0,0},
    {0,1,0,0,9,100,0,0,0,0,0,0,90,0,0,0,0,0},
    {0,0,0,0,0,0,200,0,0,0,0,0,0,0,0,0,0,0},
    {40,0,0,0,0,0,40,0,0,120,0,0,0,0,0,0,0,0},
    {200,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
};


static const char *const item_names[ITEM_COUNT] = {
    "Casco Verde", "Casco Vermelho", "Banana", "Caixa Falsa",
    "Cogumelo", "Cogumelo x3", "Bob-omb", "Casco Espinhoso",
    "Raio", "Casco Verde x3", "Banana x3", "Casco Vermelho x3",
    "Estrela", "Cogumelo Dourado", "Bullet Bill", "Blooper",
    "Boo", "Caixa Saltitante"
};
/* Fase 6B: amostras reais do SSAR0/SEQ (audio_sdat.py SFX_IDS).
 * Casco verde/vermelho/espinhoso sao loops de viagem; banana/fake/
 * bob-omb soltos = 0xda; cogumelo = boost 0x9f (jogador nao tem
 * som proprio no original, so voz 7); estrela = SEQ 0x49 em loop;
 * bullet nao tem som de entrada (so fim 0xfd + voz). */
static const char *const item_sfx[ITEM_COUNT] = {
    "sfx_shell_green", "sfx_shell_red", "sfx_item_drop",
    "sfx_item_drop", "sfx_boost", "sfx_boost",
    "sfx_item_drop", "sfx_spiny", "sfx_thunder",
    "sfx_shell_green", "sfx_item_drop", "sfx_shell_red",
    "sfx_star_music", "sfx_boost", "sfx_effect_end",
    "sfx_blooper_use", "sfx_boo_use", "sfx_item_get"
};
const char *item_name(ItemId id)
{
    if (id < 0 || id >= ITEM_COUNT) return "";
    return item_names[id];
}
const char *item_sfx_name(ItemId id)
{
    if (id < 0 || id >= ITEM_COUNT) return "sfx_item_get";
    return item_sfx[id];
}

static u32 rng_next(u32 *s)
{
    *s = *s * 1664525u + 1013904223u;
    return *s >> 16;
}

int item_battle_rank_balloon(int my_balloons)
{
    int r = 4 - my_balloons;    /* GetBattleItemRank: 3-baloes+1 */
    return r < 1 ? 1 : r > 3 ? 3 : r;
}
int item_battle_rank_shine(int my_count, int highest_count)
{
    int r;
    if (highest_count < 1) highest_count = 1;
    r = (highest_count + 1 - my_count) / 2 + 1;
    return r < 1 ? 1 : r > 3 ? 3 : r;
}

static const u8 *table_row(ItemTableKind t, int is_cpu, int rank)
{
    switch (t) {
    case ITEM_TABLE_VS:
        if (rank < 1 || rank > 8) return NULL;
        return is_cpu ? w_vs_cpu[rank - 1] : w_vs_human[rank - 1];
    case ITEM_TABLE_BALLOON:
        if (rank < 1 || rank > 3) return NULL;
        return is_cpu ? w_balloon_cpu[rank - 1] : w_balloon_human[rank - 1];
    case ITEM_TABLE_SHINE:
        if (rank < 1 || rank > 3) return NULL;
        return is_cpu ? w_shine_cpu[rank - 1] : w_shine_human[rank - 1];
    default: /* GP/Mission */
        if (rank < 1 || rank > 8) return NULL;
        return is_cpu ? w_gp_cpu[rank - 1] : w_gp_human[rank - 1];
    }
}
int item_table_weight(ItemTableKind t, int is_cpu, int rank, ItemId id)
{
    const u8 *row = table_row(t, is_cpu, rank);
    if (!row || id < 0 || id >= ITEM_COUNT) return 0;
    return row[id];
}
int item_forced_weight(int forced_row, ItemId id)
{
    if (forced_row < 1 || forced_row > 11 || id < 0 || id >= ITEM_COUNT)
        return 0;
    return w_forced[forced_row - 1][id];
}

void items_init(ItemsState *st, u32 rng_seed, int race_start_block)
{
    int i;
    memset(st, 0, sizeof(*st));
    st->rng = rng_seed ? rng_seed : 0x4D4B4453u;
    st->last_steal_from = -1;
    for (i = 0; i < ITEM_KARTS; i++) {
        st->karts[i].held = ITEM_NONE;
        st->karts[i].roulette.result = ITEM_NONE;
        st->karts[i].roulette.shown = ITEM_NONE;
        st->karts[i].roulette.shown_prev = ITEM_NONE;
        st->karts[i].roulette.rng = st->rng + (u32)(i * 7919);
    }
    /* Bloqueios do original: raio/espinhoso 1800, blooper 900,
     * +300 quando e o inicio da corrida. */
    st->thunder_block = 1800 + (race_start_block ? 300 : 0);
    st->spiny_block = 1800 + (race_start_block ? 300 : 0);
    st->blooper_block = 900 + (race_start_block ? 300 : 0);
}

ItemId items_pick(ItemsState *st, const ItemPickCtx *ctx)
{
    const u8 *row;
    int weights[ITEM_COUNT];
    int total = 0, i, limit, roll;
    if (ctx->forced_row > 0) {
        if (ctx->forced_row > 11) return ITEM_BANANA;
        row = w_forced[ctx->forced_row - 1];
    } else {
        row = table_row(ctx->table, ctx->is_cpu, ctx->rank);
        if (!row) return ITEM_BANANA;
    }
    /* Segurando triplo, o original sorteia so os indices < 9. */
    limit = ctx->held_is_triple ? ITEM_GREEN_SHELL3 : ITEM_COUNT;
    for (i = 0; i < ITEM_COUNT; i++) {
        int w = (i < limit) ? row[i] : 0;
        if (i == ITEM_LIGHTNING && st->thunder_block > 0) w = 0;
        if (i == ITEM_SPINY_SHELL && st->spiny_block > 0) w = 0;
        if (i == ITEM_BLOOPER && st->blooper_block > 0) w = 0;
        if (i >= ITEM_GREEN_SHELL3 && ctx->forced_row == 0) {
            if (ctx->kart_variant == 1) w >>= 2;       /* variante b */
            else if (ctx->kart_variant == 2) w *= 3;   /* variante c */
        }
        weights[i] = w;
        total += w;
    }
    if (total <= 0) return ITEM_BANANA; /* ReplaceUnavailableItem */
    roll = (int)(rng_next(&st->rng) % (u32)total);
    for (i = 0; i < ITEM_COUNT; i++) {
        if (roll < weights[i]) return (ItemId)i;
        roll -= weights[i];
    }
    return ITEM_BANANA;
}

/* Icones que podem passar na roleta: itens com peso > 0 em alguma
 * linha da tabela do contexto (gItemSlotPossibleItems). */
static int possible_items(const ItemPickCtx *ctx, ItemId out[ITEM_COUNT])
{
    int n = 0, i, r, rows;
    if (ctx->forced_row > 0) {
        for (i = 0; i < ITEM_COUNT; i++)
            if (item_forced_weight(ctx->forced_row, (ItemId)i) > 0)
                out[n++] = (ItemId)i;
        return n;
    }
    rows = (ctx->table == ITEM_TABLE_BALLOON ||
            ctx->table == ITEM_TABLE_SHINE) ? 3 : 8;
    for (i = 0; i < ITEM_COUNT; i++) {
        for (r = 1; r <= rows; r++)
            if (item_table_weight(ctx->table, 0, r, (ItemId)i) > 0 ||
                item_table_weight(ctx->table, 1, r, (ItemId)i) > 0)
                break;
        if (r <= rows) out[n++] = (ItemId)i;
    }
    return n;
}

static ItemId roulette_random_shown(ItemRoulette *r)
{
    ItemId poss[ITEM_COUNT];
    int n = possible_items(&r->ctx, poss);
    ItemId id;
    if (n <= 0) return r->result;
    id = poss[rng_next(&r->rng) % (u32)n];
    if (id == r->shown && n > 1) {  /* original nao repete o mesmo */
        int i;
        for (i = 0; i < n; i++) if (poss[i] == id) break;
        id = poss[(i + 1) % n];
    }
    return id;
}

int items_box_touched(ItemsState *st, int kart, const ItemPickCtx *ctx,
                      int short_spin)
{
    ItemKartState *k;
    ItemRoulette *r;
    if (kart < 0 || kart >= ITEM_KARTS) return 0;
    k = &st->karts[kart];
    if (k->roulette.state != ROULETTE_IDLE) return 0;
    if (k->held != ITEM_NONE && k->gold_timer <= 0) return 0;
    r = &k->roulette;
    r->ctx = *ctx;
    r->result = items_pick(st, ctx);
    r->short_spin = short_spin != 0;
    r->frames = r->short_spin ? ROULETTE_SHORT_START_FRAME : 0;
    r->end_frame = r->short_spin ? ROULETTE_END_FRAME_SHORT
                                 : ROULETTE_END_FRAME_NORMAL;
    r->final_scroll = r->short_spin ? ROULETTE_FINAL_SCROLL_SHORT
                                    : ROULETTE_FINAL_SCROLL;
    r->press_early = 0;
    r->shown_prev = ITEM_NONE;
    r->shown = roulette_random_shown(r);
    r->state = ROULETTE_SPINNING;
    return ITEM_EV_ROULETTE_START;
}

void items_roulette_press(ItemRoulette *r)
{
    if (r && r->state == ROULETTE_SPINNING && !r->short_spin)
        r->press_early = 1;
}

/* Frames em que o icone troca (lista exata do original). */
static int roulette_change_frame(int f)
{
    static const u8 frames[] = {
        1,2,3,4,5,6,8,10,12,14,16,18,22,26,30,34,38,42,46,50,54,58,
        62,66,70,74,78,86,94,102,110,118,134,150,166,182,198,214
    };
    unsigned i;
    for (i = 0; i < sizeof(frames); i++) if (frames[i] == f) return 1;
    return 0;
}

static int held_count_for(ItemId id)
{
    if (id == ITEM_MUSHROOM3 || id == ITEM_GREEN_SHELL3 ||
        id == ITEM_BANANA3 || id == ITEM_RED_SHELL3) return 3;
    return 1;
}

static int roulette_step(ItemsState *st, int kart)
{
    ItemKartState *k = &st->karts[kart];
    ItemRoulette *r = &k->roulette;
    if (r->state == ROULETTE_IDLE) return 0;
    r->frames++;
    if (r->state == ROULETTE_SPINNING) {
        if (roulette_change_frame(r->frames)) {
            r->shown_prev = r->shown;
            r->shown = roulette_random_shown(r);
        }
        if (r->frames > ROULETTE_MIN_SPIN_FRAMES &&
            (r->press_early || r->frames > r->end_frame)) {
            r->state = ROULETTE_SHOWING;
            r->frames = 0;
            r->shown_prev = r->shown;
            r->shown = r->result;   /* pousa no sorteado */
        }
        return 0;
    }
    /* SHOWING: rolagem final; original devolve TRUE apos
     * final_scroll*2 frames e o item entra na mao. */
    if (r->frames > r->final_scroll * 2) {
        int ev = ITEM_EV_GOT |
            (r->result >= ITEM_GREEN_SHELL3
                 ? ITEM_EV_ROULETTE_STOP_TRIPLE : ITEM_EV_ROULETTE_STOP);
        k->held = r->result;
        k->held_count = held_count_for(r->result);
        k->bot_hold_frames = 0;
        r->state = ROULETTE_IDLE;
        r->frames = 0;
        return ev;
    }
    return 0;
}

void items_roulette_hud(const ItemsState *st, int kart,
                        ItemRouletteHud *out)
{
    const ItemKartState *k;
    const ItemRoulette *r;
    memset(out, 0, sizeof(*out));
    out->upper = ITEM_NONE;
    out->lower = ITEM_NONE;
    if (kart < 0 || kart >= ITEM_KARTS) return;
    k = &st->karts[kart];
    r = &k->roulette;
    if (r->state == ROULETTE_IDLE) {
        out->lower = k->held;
        return;
    }
    out->running = 1;
    out->upper = r->shown;
    out->lower = r->shown_prev;
    out->result_locked = (r->state == ROULETTE_SHOWING);
    if (r->state == ROULETTE_SHOWING) {
        /* Rolagem final: 32 px em final_scroll frames, depois para. */
        int f = r->frames > r->final_scroll ? r->final_scroll : r->frames;
        out->scroll_y_px = f * ROULETTE_ROW_HEIGHT_PX / r->final_scroll;
        if (r->frames > r->final_scroll) {
            out->scroll_y_px = 0;
            out->lower = r->result;
            out->upper = ITEM_NONE;
        }
        return;
    }
    /* Scroll por estagio (formula do original, linha de 32 px):
     * ciclos de 2, 4, 8 e 16 frames conforme o giro desacelera. */
    {
        int f = r->frames;
        if (f < 6) out->scroll_y_px = 0;
        else if (f < 0x12) out->scroll_y_px = ((f - 6) & 1) << 4;
        else if (f < 0x4e) out->scroll_y_px = ((f - 0x12) & 3) << 3;
        else if (f < 0x76) out->scroll_y_px = ((f - 0x4e) & 7) << 2;
        else if (f < 0xd6) out->scroll_y_px = ((f - 0x76) & 0xf) << 1;
        else out->scroll_y_px = 0;
    }
}

/* ---- objetos/efeitos ---- */
static s32 fx_mul(s32 a, s32 b) { return (s32)(((s64)a * b) >> 12); }
static s64 dist2_xz(const s32 a[3], const s32 b[3])
{
    s64 dx = (s64)a[0] - b[0], dz = (s64)a[2] - b[2];
    return (dx * dx + dz * dz) >> 12;  /* fx32^2 /4096 */
}

static ItemObject *spawn_object(ItemsState *st, ItemObjectKind kind,
                                int owner, const s32 pos[3],
                                const s32 vel[3], int life)
{
    int i;
    for (i = 0; i < ITEM_MAX_OBJECTS; i++) {
        ItemObject *o = &st->objects[i];
        if (o->kind != OBJ_NONE) continue;
        memset(o, 0, sizeof(*o));
        o->kind = kind;
        o->owner = owner;
        o->target = -1;
        memcpy(o->pos, pos, sizeof(o->pos));
        if (vel) memcpy(o->vel, vel, sizeof(o->vel));
        o->life = life;
        return o;
    }
    return NULL;
}

static void forward_vec(s32 yaw, s32 *fx, s32 *fz)
{
    float y = (float)yaw / 4096.0f;
    *fx = FXI(-sinf(y));
    *fz = FXI(-cosf(y));
}

static int kart_at_position(const ItemWorldView *w, int position)
{
    int i;
    for (i = 0; i < w->active_karts && i < ITEM_KARTS; i++)
        if (w->position[i] == position) return i;
    return -1;
}

static void consume_one(ItemKartState *k)
{
    if (--k->held_count <= 0) {
        k->held = ITEM_NONE;
        k->held_count = 0;
        k->held_behind = 0;
    }
    k->bot_hold_frames = 0;
}

int items_hold_behind(ItemsState *st, int kart, int hold)
{
    ItemKartState *k;
    if (kart < 0 || kart >= ITEM_KARTS) return 0;
    k = &st->karts[kart];
    if (k->held == ITEM_BANANA || k->held == ITEM_BANANA3 ||
        k->held == ITEM_GREEN_SHELL || k->held == ITEM_GREEN_SHELL3 ||
        k->held == ITEM_RED_SHELL || k->held == ITEM_RED_SHELL3 ||
        k->held == ITEM_FAKE_BOX)
        k->held_behind = hold != 0;
    else
        k->held_behind = 0;
    return k->held_behind;
}

int items_use(ItemsState *st, int kart, int dir,
              const ItemWorldView *world)
{
    ItemKartState *k;
    ItemId id;
    s32 fx, fz, pos[3], vel[3];
    int ev = ITEM_EV_USED, i;
    if (kart < 0 || kart >= ITEM_KARTS || !world) return 0;
    k = &st->karts[kart];
    /* Dourado ativo: cada aperto e um boost ate a janela acabar. */
    if (k->gold_timer > 0 && k->held == ITEM_GOLD_MUSHROOM) {
        if (k->gold_delay > 0) return 0; /* reuso a cada 12 frames */
        k->boost_timer = F6_KINOKO_BOOST_FRAMES;
        k->gold_delay = F6_GOLD_REUSE_DELAY;
        return ITEM_EV_USED | ITEM_EV_BOOST;
    }
    if (k->held == ITEM_NONE || k->roulette.state != ROULETTE_IDLE)
        return 0;
    id = k->held;
    forward_vec(world->yaw[kart], &fx, &fz);
    memcpy(pos, world->pos[kart], sizeof(pos));
    memset(vel, 0, sizeof(vel));

    switch (id) {
    case ITEM_MUSHROOM: case ITEM_MUSHROOM3: case ITEM_BOUNCING_BOX:
        k->boost_timer = F6_KINOKO_BOOST_FRAMES;
        ev |= ITEM_EV_BOOST;
        consume_one(k);
        break;
    case ITEM_GOLD_MUSHROOM:
        k->gold_timer = F6_GOLD_WINDOW_FRAMES; /* 0x1c2 extraido */
        k->gold_delay = F6_GOLD_REUSE_DELAY;
        k->boost_timer = F6_KINOKO_BOOST_FRAMES;
        ev |= ITEM_EV_BOOST;            /* nao consome ate expirar */
        break;
    case ITEM_STAR:
        k->star_timer = F6_STAR_FRAMES; /* contador >450 encerra */
        ev |= ITEM_EV_STAR;
        consume_one(k);
        break;
    case ITEM_BULLET_BILL:
        k->bullet_timer = 480;          /* KART_KILLER_MAX_FRAMES */
        ev |= ITEM_EV_BOOST;
        consume_one(k);
        break;
    case ITEM_LIGHTNING:
        st->thunder_block = 1800;       /* bloqueio do original */
        for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++) {
            if (i == kart || items_invincible(st, i)) continue;
            /* gThunderShrinkTimerByRank: 510..90 por posicao */
            st->karts[i].shrink_timer =
                f6_thunder_shrink_frames(world->position[i]);
            st->karts[i].held = ITEM_NONE;  /* raio derruba o item */
            st->karts[i].held_count = 0;
        }
        ev |= ITEM_EV_LIGHTNING;
        consume_one(k);
        break;
    case ITEM_BLOOPER:
        st->blooper_block = 900;
        for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++) {
            if (i == kart) continue;
            if (world->position[i] < world->position[kart])
                st->karts[i].ink_timer = 450; /* KART_GESSO_END_FRAME */
        }
        ev |= ITEM_EV_BLOOPER;
        consume_one(k);
        break;
    case ITEM_BOO: {
        int victim = -1;
        k->boo_timer = 450;             /* KART_TERESA_MAX_FRAMES */
        st->last_steal_from = -1;
        for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++) {
            if (i == kart || st->karts[i].held == ITEM_NONE) continue;
            if (world->position[i] < world->position[kart] &&
                (victim < 0 ||
                 world->position[i] > world->position[victim]))
                victim = i;             /* o mais perto a frente */
        }
        if (victim >= 0) {
            st->last_steal_from = victim;
            k->held = st->karts[victim].held;
            k->held_count = st->karts[victim].held_count;
            st->karts[victim].held = ITEM_NONE;
            st->karts[victim].held_count = 0;
            ev |= ITEM_EV_STEAL;
        } else {
            consume_one(k);
        }
        ev |= ITEM_EV_BOO;
        break;
    }
    case ITEM_BANANA: case ITEM_BANANA3: case ITEM_FAKE_BOX: {
        ItemObjectKind kind = id == ITEM_FAKE_BOX ? OBJ_FAKE_BOX
                                                  : OBJ_BANANA;
        if (dir > 0) {                  /* arremessa p/ frente */
            pos[0] += fx_mul(fx, FXI(1.5f));
            pos[2] += fx_mul(fz, FXI(1.5f));
            vel[0] = fx_mul(fx, FXI(0.55f));
            vel[2] = fx_mul(fz, FXI(0.55f));
        } else {                        /* solta atras */
            pos[0] -= fx_mul(fx, FXI(1.5f));
            pos[2] -= fx_mul(fz, FXI(1.5f));
        }
        spawn_object(st, kind, kart, pos, vel, 60 * 60);
        consume_one(k);
        break;
    }
    case ITEM_GREEN_SHELL: case ITEM_GREEN_SHELL3:
    case ITEM_RED_SHELL: case ITEM_RED_SHELL3:
    case ITEM_SPINY_SHELL: {
        ItemObjectKind kind = id == ITEM_SPINY_SHELL ? OBJ_SPINY_SHELL
            : (id == ITEM_RED_SHELL || id == ITEM_RED_SHELL3)
                  ? OBJ_RED_SHELL : OBJ_GREEN_SHELL;
        ItemObject *o;
        s32 speed = kind == OBJ_SPINY_SHELL ? FXI(0.85f) : FXI(0.75f);
        int sgn = dir < 0 ? -1 : 1;
        if (id == ITEM_SPINY_SHELL) st->spiny_block = 1800;
        pos[0] += sgn * fx_mul(fx, FXI(1.5f));
        pos[2] += sgn * fx_mul(fz, FXI(1.5f));
        vel[0] = sgn * fx_mul(fx, speed);
        vel[2] = sgn * fx_mul(fz, speed);
        o = spawn_object(st, kind, kart, pos, vel,
                         kind == OBJ_GREEN_SHELL ? 600 : 1800);
        if (o && kind == OBJ_RED_SHELL)
            o->target = kart_at_position(world, world->position[kart] - 1);
        if (o && kind == OBJ_SPINY_SHELL) {
            o->target = kart_at_position(world, 1);
            if (o->target == kart)
                o->target = kart_at_position(world, 2);
        }
        consume_one(k);
        break;
    }
    case ITEM_BOBOMB: {
        ItemObject *o;
        if (dir > 0) {
            pos[0] += fx_mul(fx, FXI(1.5f));
            pos[2] += fx_mul(fz, FXI(1.5f));
            vel[0] = fx_mul(fx, FXI(0.5f));
            vel[2] = fx_mul(fz, FXI(0.5f));
        } else {
            pos[0] -= fx_mul(fx, FXI(1.5f));
            pos[2] -= fx_mul(fz, FXI(1.5f));
        }
        o = spawn_object(st, OBJ_BOBOMB, kart, pos, vel,
                         ITEM_BOBOMB_FUSE);
        if (o) o->armed = 1;
        consume_one(k);
        break;
    }
    default:
        return 0;
    }
    return ev;
}

static void record_hit(ItemsState *st, int victim, int attacker)
{
    if (st->hit_count < ITEM_KARTS) {
        st->hit_victim[st->hit_count] = victim;
        st->hit_attacker[st->hit_count] = attacker;
        st->hit_count++;
    }
}

int items_invincible(const ItemsState *st, int kart)
{
    const ItemKartState *k;
    if (kart < 0 || kart >= ITEM_KARTS) return 0;
    k = &st->karts[kart];
    return k->star_timer > 0 || k->boo_timer > 0 || k->bullet_timer > 0;
}
int items_ink_on_screen(const ItemsState *st, int kart)
{
    if (kart < 0 || kart >= ITEM_KARTS) return 0;
    return st->karts[kart].ink_timer > 0;
}
s32 items_speed_factor(const ItemsState *st, int kart)
{
    const ItemKartState *k;
    s32 f = FX_ONE_I;
    if (kart < 0 || kart >= ITEM_KARTS) return f;
    k = &st->karts[kart];
    if (k->boost_timer > 0) f = FXI(1.35f);
    if (k->star_timer > 0 && f < FXI(1.25f)) f = FXI(1.25f);
    if (k->bullet_timer > 0) f = FXI(1.60f);
    if (k->shrink_timer > 0) f = fx_mul(f, F6_SHRINK_FACTOR_FX);
    return f;
}

/* Aplica hit num kart; retorna eventos. */
static int apply_hit(ItemsState *st, int victim, int attacker,
                     int spin_frames, int can_shield)
{
    ItemKartState *v = &st->karts[victim];
    if (items_invincible(st, victim))
        return ITEM_EV_SHIELD_BLOCK;
    if (can_shield && v->held_behind && v->held != ITEM_NONE) {
        consume_one(v);                 /* escudo absorve */
        return ITEM_EV_SHIELD_BLOCK;
    }
    if (v->spin_timer <= 0) {
        v->spin_timer = spin_frames;
        record_hit(st, victim, attacker);
        return ITEM_EV_HIT;
    }
    return 0;
}

static int object_step(ItemsState *st, ItemObject *o,
                       const ItemWorldView *world)
{
    int ev = 0, i;
    /* homing simples (vermelho/espinhoso): curva p/ o alvo */
    if ((o->kind == OBJ_RED_SHELL || o->kind == OBJ_SPINY_SHELL) &&
        o->target >= 0 && o->target < world->active_karts) {
        float dx = (float)(world->pos[o->target][0] - o->pos[0]) / 4096.0f;
        float dz = (float)(world->pos[o->target][2] - o->pos[2]) / 4096.0f;
        float d = sqrtf(dx * dx + dz * dz);
        if (d > 0.01f) {
            s32 speed = o->kind == OBJ_SPINY_SHELL ? FXI(0.85f)
                                                   : FXI(0.75f);
            s32 want_x = FXI(dx / d * (float)speed / 4096.0f);
            s32 want_z = FXI(dz / d * (float)speed / 4096.0f);
            /* mistura: nao vira instantaneo (aprox. do original) */
            o->vel[0] += (want_x - o->vel[0]) / 6;
            o->vel[2] += (want_z - o->vel[2]) / 6;
        }
    }
    o->pos[0] += o->vel[0];
    o->pos[1] += o->vel[1];
    o->pos[2] += o->vel[2];
    /* banana/fake arremessados param; bob-omb idem */
    if (o->kind == OBJ_BANANA || o->kind == OBJ_FAKE_BOX ||
        o->kind == OBJ_BOBOMB) {
        o->vel[0] = fx_mul(o->vel[0], FXI(0.90f));
        o->vel[2] = fx_mul(o->vel[2], FXI(0.90f));
    }
    if (--o->life <= 0) {
        if (o->kind == OBJ_BOBOMB && o->armed) {
            ev |= ITEM_EV_EXPLOSION;
            /* raio exato da bomba (fase 10): 4,35 unid. modelo
             * = 69,60 mundo (F6_BOMB_EXPLOSION_RADIUS_FX32,
             * fase6.h; antes 4 unid./64 mundo). dist2_xz ja
             * vem >>12, dai o limiar tambem >>12. Mesmo raio
             * das bombas dos chefes no fase6.c. */
            for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++)
                if (dist2_xz(o->pos, world->pos[i]) <=
                    ((s64)F6_BOMB_EXPLOSION_RADIUS_FX32 *
                     F6_BOMB_EXPLOSION_RADIUS_FX32 >> 12))
                    ev |= apply_hit(st, i, o->owner, 120, 0);
        }
        o->kind = OBJ_NONE;
        return ev;
    }
    /* colisao com karts (distancia XZ < 1,2 unidade) */
    for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++) {
        int spin;
        if (i == o->owner && o->kind != OBJ_BOBOMB) continue;
        if (dist2_xz(o->pos, world->pos[i]) >= FXI(1.44f)) continue;
        if (o->kind == OBJ_BOBOMB) {
            /* encostar detona na hora (fuse curto do original) */
            if (o->life > 90) o->life = 90;
            continue;
        }
        spin = o->kind == OBJ_BANANA ? 60 : 90;
        if (o->kind == OBJ_SPINY_SHELL) {
            ev |= ITEM_EV_EXPLOSION;
            {
                int j;
                for (j = 0; j < world->active_karts && j < ITEM_KARTS; j++)
                    if (dist2_xz(o->pos, world->pos[j]) < FXI(9.0f))
                        ev |= apply_hit(st, j, o->owner, 120, 1);
            }
        } else {
            ev |= apply_hit(st, i, o->owner, spin, 1);
        }
        o->kind = OBJ_NONE;
        break;
    }
    return ev;
}

int items_step(ItemsState *st, const ItemWorldView *world)
{
    int ev = 0, i;
    st->frame++;
    st->hit_count = 0;
    if (st->thunder_block > 0) st->thunder_block--;
    if (st->spiny_block > 0) st->spiny_block--;
    if (st->blooper_block > 0) st->blooper_block--;
    for (i = 0; i < ITEM_KARTS; i++) {
        ItemKartState *k = &st->karts[i];
        ev |= roulette_step(st, i);
        if (k->boost_timer > 0) k->boost_timer--;
        if (k->gold_delay > 0) k->gold_delay--;
        if (k->star_timer > 0) k->star_timer--;
        if (k->shrink_timer > 0) k->shrink_timer--;
        if (k->ink_timer > 0) k->ink_timer--;
        if (k->boo_timer > 0) k->boo_timer--;
        if (k->bullet_timer > 0) k->bullet_timer--;
        if (k->spin_timer > 0) k->spin_timer--;
        if (k->gold_timer > 0 && --k->gold_timer == 0 &&
            k->held == ITEM_GOLD_MUSHROOM) {
            k->held = ITEM_NONE;
            k->held_count = 0;
        }
        if (k->held != ITEM_NONE) k->bot_hold_frames++;
        /* estrela derruba quem encosta (aprox.: raio 1,2) */
        if (k->star_timer > 0 && world && i < world->active_karts) {
            int j;
            for (j = 0; j < world->active_karts && j < ITEM_KARTS; j++) {
                if (j == i) continue;
                if (dist2_xz(world->pos[i], world->pos[j]) < FXI(1.44f))
                    ev |= apply_hit(st, j, i, 90, 0);
            }
        }
    }
    if (world)
        for (i = 0; i < ITEM_MAX_OBJECTS; i++)
            if (st->objects[i].kind != OBJ_NONE)
                ev |= object_step(st, &st->objects[i], world);
    return ev;
}

int items_bot_wants_use(const ItemsState *st, int kart,
                        s32 target_ahead_dist, s32 target_behind_dist,
                        int *dir_out)
{
    const ItemKartState *k;
    int hold;
    if (dir_out) *dir_out = 0;
    if (kart < 0 || kart >= ITEM_KARTS) return 0;
    k = &st->karts[kart];
    if (k->held == ITEM_NONE || k->roulette.state != ROULETTE_IDLE)
        return 0;
    hold = k->bot_hold_frames;
    switch (k->held) {
    case ITEM_GOLD_MUSHROOM:
        if (k->gold_timer > 0)
            return k->boost_timer < 30;
        return hold >= 60;
    case ITEM_MUSHROOM: case ITEM_MUSHROOM3: case ITEM_BOUNCING_BOX:
        return hold >= 120;
    case ITEM_STAR: case ITEM_BULLET_BILL: case ITEM_BOO:
    case ITEM_BLOOPER: case ITEM_LIGHTNING:
        return hold >= 60;
    case ITEM_BANANA: case ITEM_BANANA3: case ITEM_FAKE_BOX:
        if (dir_out) *dir_out = -1;
        return hold >= 240 ||
               (target_behind_dist >= 0 &&
                target_behind_dist < FXI(10.0f) && hold >= 30);
    case ITEM_GREEN_SHELL: case ITEM_GREEN_SHELL3:
    case ITEM_RED_SHELL: case ITEM_RED_SHELL3:
    case ITEM_SPINY_SHELL: case ITEM_BOBOMB:
        if (target_ahead_dist >= 0 && target_ahead_dist < FXI(25.0f) &&
            hold >= 30) {
            if (dir_out) *dir_out = 1;
            return 1;
        }
        if (target_behind_dist >= 0 && target_behind_dist < FXI(8.0f) &&
            hold >= 30 && k->held != ITEM_SPINY_SHELL) {
            if (dir_out) *dir_out = -1;
            return 1;
        }
        if (hold >= 600) {              /* teto: nao guarda p/ sempre */
            if (dir_out) *dir_out = 1;
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}
