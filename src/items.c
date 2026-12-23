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
    "Green Shell", "Red Shell", "Banana", "Fake Item Box",
    "Mushroom", "Mushroom x3", "Bob-omb", "Spiny Shell",
    "Lightning", "Green Shell x3", "Banana x3", "Red Shell x3",
    "Star", "Golden Mushroom", "Bullet Bill", "Blooper",
    "Boo", "Bouncing Box"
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
        st->karts[i].shrink_scale = FX_ONE_I;
        st->karts[i].bullet_radius = FX_ONE_I;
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

int items_held_is_triple(ItemId held)
{
    /* StartItemSlot: item em uso com indice >= KOURA_G_THREE (9)
     * limita o sorteio a <9. Cogumelo x3 (5) NAO entra; triplo
     * com 1 uso restante continua contando. */
    return held >= ITEM_GREEN_SHELL3 && held < ITEM_COUNT;
}

int items_held_is_throwable(ItemId held)
{
    /* StartItemInUse/END_USE do original: apertar poe atras ou
     * em orbita, soltar lanca. Espinhoso fica fora (lanca no
     * aperto); cogumelo/estrela/raio/etc. tambem. */
    return held == ITEM_BANANA || held == ITEM_BANANA3 ||
           held == ITEM_FAKE_BOX ||
           held == ITEM_GREEN_SHELL || held == ITEM_GREEN_SHELL3 ||
           held == ITEM_RED_SHELL || held == ITEM_RED_SHELL3 ||
           held == ITEM_BOBOMB;
}

ItemId items_pick(ItemsState *st, const ItemPickCtx *ctx)
{
    const u8 *row;
    int weights[ITEM_COUNT];
    int total = 0, i, limit, roll;
    if (ctx->forced_row > 0) {
        if (ctx->forced_row > 11) return ITEM_MUSHROOM;
        row = w_forced[ctx->forced_row - 1];
    } else {
        row = table_row(ctx->table, ctx->is_cpu, ctx->rank);
        if (!row) return ITEM_MUSHROOM; /* fallback phase 19F */
    }
    /* Segurando triplo, o original sorteia only os indices < 9. */
    limit = ctx->held_is_triple ? ITEM_GREEN_SHELL3 : ITEM_COUNT;
    for (i = 0; i < ITEM_COUNT; i++) {
        int w = (i < limit) ? row[i] : 0;
        if (i == ITEM_LIGHTNING && st->thunder_block > 0) w = 0;
        if (i == ITEM_SPINY_SHELL && st->spiny_block > 0) w = 0;
        if (i == ITEM_BLOOPER && st->blooper_block > 0) w = 0;
        if (i >= ITEM_GREEN_SHELL3 && ctx->forced_row == 0) {
            if (ctx->kart_variant == 1) w >>= 2;       /* variant b */
            else if (ctx->kart_variant == 2) w *= 3;   /* variant c */
        }
        weights[i] = w;
        total += w;
    }
    if (total <= 0) return ITEM_MUSHROOM; /* fallback phase 19F */
    roll = (int)(rng_next(&st->rng) % (u32)total);
    for (i = 0; i < ITEM_COUNT; i++) {
        if (roll < weights[i]) return (ItemId)i;
        roll -= weights[i];
    }
    return ITEM_MUSHROOM; /* fallback phase 19F */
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
    if (id == r->shown && n > 1) {  /* original not repete o same */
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
    if (k->held != ITEM_NONE) return 0; /* golden active ocupa a hand: before a roulette sobrescrevia held e o gold_timer ficava orfao */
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

/* Frames in that o icon switch (list exact do original). */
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
        /* Rolagem final: 32 px in final_scroll frames, after para. */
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
        o->age = 0;
        o->route_idx = -1;
        o->ground_y = pos[1]; /* pouso do arco in the height do spawn */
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

/* Velocidade do kart p/ o arremesso (fx modelo/frame), clampada
 * no teto do kart (0xd000 mundo >>4 = 0xd00): world->speed vem
 * do vel_len do race.c e pode passar disso em boost/painel. */
static s32 throw_kart_speed(const ItemWorldView *world, int kart)
{
    s32 s = world->speed[kart];
    if (s < 0) s = 0;
    if (s > 0xd00) s = 0xd00;
    return s;
}

static int kart_at_position(const ItemWorldView *w, int position)
{
    int i;
    for (i = 0; i < w->active_karts && i < ITEM_KARTS; i++)
        if (w->position[i] == position) return i;
    return -1;
}

static int pool_has_free(const ItemsState *st)
{
    int i;
    for (i = 0; i < ITEM_MAX_OBJECTS; i++)
        if (st->objects[i].kind == OBJ_NONE) return 1;
    return 0;
}
/* Correcao2: pool nao satura. Banana/fake vivem ~p/ sempre e
 * os bots soltam a corrida inteira: ao encher os 32, NADA
 * nascia (nem casco) e o item ficava na mao. Limite por kind
 * como o pool original (banana 12, fake 3) reciclando o mais
 * velho; se mesmo assim o pool estiver cheio, recicla a
 * banana/fake mais velha p/ qualquer spawn novo. Sem
 * banana/fake p/ reciclar, o uso continua atomico (nao
 * consome), como antes. */
static int kind_limit(ItemObjectKind kind)
{
    return kind == OBJ_BANANA ? 12
         : kind == OBJ_FAKE_BOX ? 3 : 0;
}
static ItemObject *oldest_of(const ItemsState *st,
                             ItemObjectKind kind, int any_stale)
{
    ItemObject *best = NULL;
    int i;
    for (i = 0; i < ITEM_MAX_OBJECTS; i++) {
        const ItemObject *o = &st->objects[i];
        int match = any_stale
            ? (o->kind == OBJ_BANANA || o->kind == OBJ_FAKE_BOX)
            : o->kind == kind;
        if (!match) continue;
        if (!best || o->age > best->age)
            best = (ItemObject *)o;
    }
    return best;
}
static int pool_make_room(ItemsState *st, ItemObjectKind kind)
{
    int limit = kind_limit(kind), count = 0, i;
    if (limit > 0) {
        for (i = 0; i < ITEM_MAX_OBJECTS; i++)
            if (st->objects[i].kind == kind) count++;
        if (count >= limit) {
            ItemObject *old = oldest_of(st, kind, 0);
            if (old) old->kind = OBJ_NONE;
        }
    }
    if (!pool_has_free(st)) {
        ItemObject *old = oldest_of(st, OBJ_NONE, 1);
        if (old) old->kind = OBJ_NONE;
    }
    return pool_has_free(st);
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
        k->held == ITEM_FAKE_BOX || k->held == ITEM_BOBOMB)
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
    /* Golden active: each aperto e a boost until a window acabar. */
    if (k->gold_timer > 0 && k->held == ITEM_GOLD_MUSHROOM) {
        if (k->gold_delay > 0) return 0; /* reuso a each 12 frames */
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
        ev |= ITEM_EV_BOOST;            /* not consome until expirar */
        break;
    case ITEM_STAR:
        k->star_timer = F6_STAR_FRAMES; /* counter >450 encerra */
        ev |= ITEM_EV_STAR;
        consume_one(k);
        break;
    case ITEM_BULLET_BILL: {
        /* StartKartKiller: cancela estrela/boo/tinta e reseta a
         * escala (ResetKartScaleEffects); end_rank pelo rank e
         * pelo numero de karts (gKartKillerEndRankOffsets). */
        static const int end_off[8] = {1, 1, 1, 1, 2, 2, 3, 3};
        int nk = world->active_karts;
        if (nk < 1) nk = 1;
        if (nk > 8) nk = 8;
        k->bullet_timer = ITEM_BULLET_MAX_FRAMES +
                          ITEM_BULLET_ENDING_FRAMES;
        k->bullet_frames = 0;
        k->bullet_ending = 0;
        k->bullet_contact_count = 0;
        k->bullet_contact_hold = 0;
        k->bullet_radius = FX_ONE_I;
        k->bullet_end_rank = world->position[kart] - end_off[nk - 1];
        if (k->bullet_end_rank < 1) k->bullet_end_rank = 1;
        k->star_timer = 0;
        k->boo_timer = 0;
        k->ink_timer = 0;
        k->shrink_timer = 0;
        k->shrink_recover = 0;
        k->shrink_scale = FX_ONE_I;
        k->spin_timer = 0;
        k->hit_reaction = ITEM_REACT_NONE;
        ev |= ITEM_EV_BOOST;
        consume_one(k);
        break;
    }
    case ITEM_LIGHTNING:
        st->thunder_block = 1800;       /* bloqueio do original */
        for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++) {
            if (i == kart || items_invincible(st, i)) continue;
            /* gThunderShrinkTimerByRank: 510..90 by position */
            int sf = f6_thunder_shrink_frames(world->position[i]);
            /* StartKartThunderShrink poe o timer cheio de novo
             * (re-hit renova) e zera o indice da tabela; a escala
             * base continua de onde estava rumo a 0,5. */
            st->karts[i].shrink_timer = sf;
            st->karts[i].shrink_recover = 0;
            if (st->karts[i].shrink_scale <= 0)
                st->karts[i].shrink_scale = FX_ONE_I;
            /* StartKartThunderShrink: shrink E TrySpinKart(kart,2)
             * (spin de 2 voltas ~= 70f + end 10f). Sem record_hit:
             * hit registrado estouraria balao/drop de shine de
             * todos no Battle (battle_hit); o race.c sincroniza
             * spin_timer p/ a fisica (com corte de velocidade). */
            if (st->karts[i].spin_timer < ITEM_HIT_SPIN_LIGHTNING)
                st->karts[i].spin_timer = ITEM_HIT_SPIN_LIGHTNING;
            st->karts[i].hit_reaction = ITEM_REACT_SPIN2;
            st->karts[i].held = ITEM_NONE;  /* radius derruba o item */
            st->karts[i].held_count = 0;
            st->karts[i].held_behind = 0;
            st->karts[i].gold_timer = 0;    /* without timer orfao */
            st->karts[i].gold_delay = 0;
        }
        ev |= ITEM_EV_LIGHTNING;
        consume_one(k);
        break;
    case ITEM_BLOOPER:
        st->blooper_block = 900;
        for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++) {
            if (i == kart || items_invincible(st, i)) continue;
            if (world->position[i] < world->position[kart] &&
                st->karts[i].ink_timer < 450)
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
                victim = i;             /* o more near a front */
        }
        if (victim >= 0) {
            st->last_steal_from = victim;
            k->held = st->karts[victim].held;
            k->held_count = st->karts[victim].held_count;
            st->karts[victim].held = ITEM_NONE;
            st->karts[victim].held_count = 0;
            st->karts[victim].held_behind = 0;
            st->karts[victim].gold_timer = 0;
            ev |= ITEM_EV_STEAL;
        } else {
            consume_one(k);
        }
        ev |= ITEM_EV_BOO;
        break;
    }
    case ITEM_BANANA: case ITEM_BANANA3: case ITEM_FAKE_BOX: {
        ItemObjectKind kind;
        ItemObject *o;
        kind = id == ITEM_FAKE_BOX ? OBJ_FAKE_BOX : OBJ_BANANA;
        /* correcao2: limit by kind reciclando o more old */
        if (!pool_make_room(st, kind)) return 0;
        if (dir > 0) {                  /* arremessa p/ front, in arco */
            /* ThrowBouncingItem: base 0x4000 mundo + velocidade
             * do kart x 0x1b33/4096, subida 0x3000 mundo; em fx
             * modelo (>>4): 0x400 + ks*0x1b33/4096, vel_y 0x300.
             * Gravidade/pouso em object_step. */
            s32 spd = 0x400 + fx_mul(throw_kart_speed(world, kart),
                                     0x1b33);
            pos[0] += fx_mul(fx, FXI(1.5f));
            pos[2] += fx_mul(fz, FXI(1.5f));
            vel[0] = fx_mul(fx, spd);
            vel[1] = 0x300;
            vel[2] = fx_mul(fz, spd);
        } else {                        /* solta behind, stopped */
            pos[0] -= fx_mul(fx, FXI(1.5f));
            pos[2] -= fx_mul(fz, FXI(1.5f));
        }
        o = spawn_object(st, kind, kart, pos, vel, 0x3fffffff);
        if (o && dir > 0) o->falling = 1; /* without prazo */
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
        s32 speed;
        int sgn;
        /* correcao2: pool full of banana/fake not bloqueia shell */
        if (!pool_make_room(st, kind)) return 0;
        /* ComputeItemThrowForward: base 0x5000 mundo + movimento
         * do kart; em fx modelo (>>4) 0x500 + kart_speed. Antes
         * era fixo 0,75/0,85 e o dono em velocidade maxima
         * (0,8125) alcancava o proprio casco. A convergencia p/
         * o alvo por kind (0x84c/0x880/0xd00) e em object_step. */
        speed = 0x500 + throw_kart_speed(world, kart);
        sgn = dir < 0 ? -1 : 1;
        /* espinhoso NOT reinicia o bloqueio (only start, decomp.) */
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
        if (!pool_make_room(st, OBJ_BOBOMB)) return 0;
        if (dir > 0) {
            pos[0] += fx_mul(fx, FXI(1.5f));
            pos[2] += fx_mul(fz, FXI(1.5f));
            vel[0] = fx_mul(fx, FXI(0.5f));
            vel[2] = fx_mul(fz, FXI(0.5f));
        } else {
            pos[0] -= fx_mul(fx, FXI(1.5f));
            pos[2] -= fx_mul(fz, FXI(1.5f));
        }
        /* item_bomb.c: solta atras (baixo/sem cima) fuse curto
         * 0x5a=90; arremessada p/ frente fuse cheio 300. */
        o = spawn_object(st, OBJ_BOBOMB, kart, pos, vel,
                         dir > 0 ? ITEM_BOBOMB_FUSE
                                 : ITEM_BOBOMB_FUSE_SHORT);
        if (o) o->armed = 1;
        consume_one(k);
        break;
    }
    default:
        return 0;
    }
    return ev;
}

static void record_hit(ItemsState *st, int victim, int attacker,
                       int spin_frames, int reaction)
{
    if (st->hit_count < ITEM_KARTS) {
        st->hit_victim[st->hit_count] = victim;
        st->hit_attacker[st->hit_count] = attacker;
        st->hit_spin[st->hit_count] = spin_frames;
        st->hit_reaction[st->hit_count] = reaction;
        st->hit_count++;
    }
}

/* Fila visual de explosoes (items.h): guarda posicao/tipo/raio
 * antes de o objeto morrer neste mesmo passo. Alem do teto a
 * explosao so perde o visual (dano e ITEM_EV_EXPLOSION intactos). */
static void record_explosion(ItemsState *st, const s32 pos[3],
                             int kind, s32 radius)
{
    if (st->explosion_count < ITEM_MAX_EXPLOSIONS) {
        ItemExplosion *e = &st->explosions[st->explosion_count++];
        e->pos[0] = pos[0];
        e->pos[1] = pos[1];
        e->pos[2] = pos[2];
        e->radius = radius;
        e->kind = kind;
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
    /* Fase 19F: cogumelo/estrela/bullet NAO entram aqui. No
     * original o limite deles parte da base cheia (boost x0x14cd,
     * estrela/killer x0x1333, UpdateKartSpeedLimitGoal), sem o
     * fator de superficie: multiplicar aqui escalava pela
     * superficie (offroad matava cogumelo/estrela) e somava com
     * o boost_timer do race.c. Quem aplica e o race.c
     * (race_boost_start + piso estrela/killer). Aqui so shrink. */
    /* mShrinkFactor 7/10 vale do hit ate o fim da tabela de
     * volta (AdvanceKartThunderShrink so restaura 1,0 depois). */
    if (k->shrink_timer > 0 || k->shrink_recover > 0)
        f = fx_mul(f, F6_SHRINK_FACTOR_FX);
    return f;
}

/* Tabelas de volta do encolhimento (gKartScaleFactor{X,Y,Z}Table,
 * 25 passos fx12; o indice 0 = 0,5 e o ultimo = 1,0 com bounce
 * acima de 1,0 no meio -- o "pop" de crescer de volta). */
static const s32 shrink_tab_x[25] = {
    0x800, 0x6d9, 0x68d, 0x7a3, 0x8e6, 0xa4c, 0xbc8, 0xd4f, 0xed4,
    0x104c, 0x11ac, 0x12e7, 0x13f2, 0x14c0, 0x13f0, 0x119e, 0x1000,
    0xfdd, 0x1040, 0x10c6, 0x1109, 0x10ec, 0x10a5, 0x104f, 0x1000};
static const s32 shrink_tab_y[25] = {
    0x800, 0x8e2, 0xa56, 0xd61, 0x10ee, 0x1389, 0x1520, 0x168c,
    0x17bb, 0x189d, 0x191e, 0x192e, 0x160a, 0x1213, 0x10c1, 0x1032,
    0x1000, 0x1014, 0x1071, 0x10d8, 0x1109, 0x10ec, 0x10a5, 0x104f,
    0x1000};
static const s32 shrink_tab_z[25] = {
    0x800, 0x89f, 0x8ff, 0x8db, 0x8c9, 0x94e, 0xa8d, 0xc2c, 0xdf0,
    0xfa0, 0x1101, 0x11d9, 0x11de, 0x112f, 0x1030, 0xf44, 0xed0,
    0xf15, 0xfce, 0x1096, 0x1109, 0x1101, 0x10b8, 0x1056, 0x1000};

void items_shrink_scale_xyz(const ItemsState *st, int kart,
                            s32 out[3])
{
    const ItemKartState *k;
    out[0] = out[1] = out[2] = FX_ONE_I;
    if (kart < 0 || kart >= ITEM_KARTS) return;
    k = &st->karts[kart];
    if (k->shrink_recover > 0) {
        int idx = k->shrink_recover;
        if (idx > 24) idx = 24;
        out[0] = shrink_tab_x[idx];
        out[1] = shrink_tab_y[idx];
        out[2] = shrink_tab_z[idx];
    } else if (k->shrink_timer > 0) {
        s32 s = k->shrink_scale > 0 ? k->shrink_scale : FX_ONE_I;
        out[0] = out[1] = out[2] = s;
    }
}

/* Aplica hit num kart; returns eventos. */
static int apply_hit(ItemsState *st, int victim, int attacker,
                     int spin_frames, int can_shield, int reaction)
{
    ItemKartState *v = &st->karts[victim];
    if (items_invincible(st, victim))
        return ITEM_EV_SHIELD_BLOCK;
    if (can_shield && v->held_behind && v->held != ITEM_NONE &&
        v->held != ITEM_BOBOMB) {       /* bomba behind not e escudo */
        consume_one(v);                 /* escudo absorve */
        return ITEM_EV_SHIELD_BLOCK;
    }
    if (v->spin_timer <= 0) {           /* hit repetido not reinicia */
        v->spin_timer = spin_frames;
        v->hit_reaction = reaction;
        record_hit(st, victim, attacker, spin_frames, reaction);
        return ITEM_EV_HIT;
    }
    return 0;
}

static int object_step(ItemsState *st, ItemObject *o,
                       const ItemWorldView *world)
{
    int ev = 0, i;
    o->age++;
    /* Fase 19F: alvo recalculado todo frame por posicao (antes
     * congelava no lancamento: se o dono passava o alvo ou o 1o
     * mudava, o casco perseguia o kart errado p/ sempre). */
    if (o->kind == OBJ_RED_SHELL && o->owner >= 0 &&
        o->owner < world->active_karts) {
        int ahead = world->position[o->owner] - 1;
        o->target = ahead >= 1 ? kart_at_position(world, ahead) : -1;
    } else if (o->kind == OBJ_SPINY_SHELL) {
        o->target = kart_at_position(world, 1);
        if (o->target == o->owner)
            o->target = kart_at_position(world, 2);
    }
    /* Convergencia da velocidade do casco (AdvanceItemObject-
     * Motion): nasceu 0x500+kart_speed e tende ao alvo do kind
     * (verde 0x84cd, vermelho reto 0x8800, azul 0xd000 mundo;
     * >>4 em fx modelo) a 0x29/4096 da diferenca por frame.
     * Preserva a direcao; o homing abaixo usa o modulo atual. */
    if (o->kind == OBJ_GREEN_SHELL || o->kind == OBJ_RED_SHELL ||
        o->kind == OBJ_SPINY_SHELL) {
        s32 target = o->kind == OBJ_GREEN_SHELL ? 0x84c
                   : o->kind == OBJ_RED_SHELL ? 0x880 : 0xd00;
        float vx = (float)o->vel[0], vz = (float)o->vel[2];
        float mag = sqrtf(vx * vx + vz * vz);
        if (mag > 1.0f) {
            float nmag = mag + ((float)target - mag) * (0x29 / 4096.0f);
            o->vel[0] = (s32)(vx * nmag / mag);
            o->vel[2] = (s32)(vz * nmag / mag);
        }
    }
    /* homing (vermelho/espinhoso): com rota ITPO e alvo longe,
     * mira o proximo ponto da rota (nao corta a curva U em linha
     * reta p/ a outra perna); perto do alvo, homing direto. */
    if ((o->kind == OBJ_RED_SHELL || o->kind == OBJ_SPINY_SHELL) &&
        o->target >= 0 && o->target < world->active_karts) {
        float tx = (float)world->pos[o->target][0] / 4096.0f;
        float tz = (float)world->pos[o->target][2] / 4096.0f;
        float tdx = tx - (float)o->pos[0] / 4096.0f;
        float tdz = tz - (float)o->pos[2] / 4096.0f;
        if (world->route && world->route_count > 1 &&
            tdx * tdx + tdz * tdz > 15.0f * 15.0f) {
            if (o->route_idx < 0 || o->route_idx >= world->route_count) {
                float best = 1e30f;
                o->route_idx = 0;
                for (i = 0; i < world->route_count; i++) {
                    float dx = (float)world->route[i][0] / 4096.0f -
                               (float)o->pos[0] / 4096.0f;
                    float dz = (float)world->route[i][2] / 4096.0f -
                               (float)o->pos[2] / 4096.0f;
                    if (dx * dx + dz * dz < best) {
                        best = dx * dx + dz * dz;
                        o->route_idx = i;
                    }
                }
            }
            {
                float dx = (float)world->route[o->route_idx][0] / 4096.0f -
                           (float)o->pos[0] / 4096.0f;
                float dz = (float)world->route[o->route_idx][2] / 4096.0f -
                           (float)o->pos[2] / 4096.0f;
                if (dx * dx + dz * dz < 6.0f * 6.0f)
                    o->route_idx = (o->route_idx + 1) % world->route_count;
                tx = (float)world->route[o->route_idx][0] / 4096.0f;
                tz = (float)world->route[o->route_idx][2] / 4096.0f;
            }
        }
        float dx = tx - (float)o->pos[0] / 4096.0f;
        float dz = tz - (float)o->pos[2] / 4096.0f;
        float d = sqrtf(dx * dx + dz * dz);
        if (d > 0.01f) {
            /* module current (already convergindo), not more fixed */
            float mag = sqrtf((float)o->vel[0] * o->vel[0] +
                              (float)o->vel[2] * o->vel[2]);
            s32 speed = mag > 1.0f ? (s32)mag
                        : (o->kind == OBJ_SPINY_SHELL ? 0xd00 : 0x880);
            s32 want_x = FXI(dx / d * (float)speed / 4096.0f);
            s32 want_z = FXI(dz / d * (float)speed / 4096.0f);
            /* mistura: not vira instantaneo (aprox. do original) */
            o->vel[0] += (want_x - o->vel[0]) / 6;
            o->vel[2] += (want_z - o->vel[2]) / 6;
        }
    }
    o->pos[0] += o->vel[0];
    o->pos[1] += o->vel[1];
    o->pos[2] += o->vel[2];
    if (o->falling) {
        /* AdvanceBouncingItem: gravidade 0x1ec mundo/frame^2
         * (>>4 = 0x1e fx modelo) no arremesso p/ frente; ao
         * voltar a altura do lancamento pousa e para de vez
         * (antes deslizava no chao com decaimento x0,90). */
        o->vel[1] -= 0x1e;
        if (o->vel[1] < 0 && o->pos[1] <= o->ground_y) {
            o->pos[1] = o->ground_y;
            o->vel[0] = o->vel[1] = o->vel[2] = 0;
            o->falling = 0;
        }
    } else if (o->kind == OBJ_BOBOMB) {
        /* bob-omb arremessada desliza e for (without arco here) */
        o->vel[0] = fx_mul(o->vel[0], FXI(0.90f));
        o->vel[2] = fx_mul(o->vel[2], FXI(0.90f));
    }
    if (--o->life <= 0) {
        if (o->kind == OBJ_BOBOMB && o->armed) {
            ev |= ITEM_EV_EXPLOSION;
            record_explosion(st, o->pos, ITEM_EXPLOSION_BOBOMB,
                             F6_BOMB_EXPLOSION_RADIUS_FX32);
            /* raio exato da bomba (fase 10): 4,35 unid. modelo
             * = 69,60 mundo (F6_BOMB_EXPLOSION_RADIUS_FX32,
             * fase6.h; antes 4 unid./64 mundo). dist2_xz ja
             * vem >>12, dai o limiar tambem >>12. Mesmo raio
             * das bombas dos chefes no fase6.c. */
            for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++)
                if (world->pos[i][1] - o->pos[1] < FXI(2.5f) &&
                    o->pos[1] - world->pos[i][1] < FXI(2.5f) &&
                    dist2_xz(o->pos, world->pos[i]) <=
                    ((s64)F6_BOMB_EXPLOSION_RADIUS_FX32 *
                     F6_BOMB_EXPLOSION_RADIUS_FX32 >> 12))
                    ev |= apply_hit(st, i, o->owner,
                                    ITEM_HIT_SPIN_EXPLOSION, 0,
                                    ITEM_REACT_LAUNCH_DOUBLE);
        }
        o->kind = OBJ_NONE;
        return ev;
    }
    /* collision with karts (distance XZ < 1,2 unit) */
    for (i = 0; i < world->active_karts && i < ITEM_KARTS; i++) {
        int spin;
        /* graca do dono so no lancamento (30f): depois banana/
         * casco ricocheteado atinge o dono, como no original.
         * Antes o dono era imune p/ sempre. */
        if (i == o->owner && o->kind != OBJ_BOBOMB && o->age <= 30)
            continue;
        if (world->pos[i][1] - o->pos[1] >= FXI(2.5f) ||
            o->pos[1] - world->pos[i][1] >= FXI(2.5f))
            continue; /* ponte/andar diferente not colide */
        if (dist2_xz(o->pos, world->pos[i]) >= FXI(1.44f)) continue;
        if (o->kind == OBJ_BOBOMB) {
            /* ClampItemBombTimerByDistance: kart dentro do raio
             * limita o fuse a ITEM_BOMB_FINAL_FUSE_FRAMES=4
             * (degraus intermediarios por distancia ficam p/
             * depois). Antes limitava a 90: dava p/ encostar e
             * sair andando. */
            /* dono nos primeiros 30f nao encurta: a bomba nasce
             * 1,5 unid. a frente desacelerando e o dono a alcanca
             * em ~6f -- sem graca ela explodia no proprio dono */
            if (!(i == o->owner && o->age <= 30) && o->life > 4) o->life = 4;
            continue;
        }
        /* banana spin 1 lap; casco/fake flip (see items.h) */
        spin = o->kind == OBJ_BANANA ? ITEM_HIT_SPIN_BANANA
                                     : ITEM_HIT_SPIN_SHELL;
        int reaction = o->kind == OBJ_BANANA ? ITEM_REACT_SPIN1
                                             : ITEM_REACT_FLIP;
        if (o->kind == OBJ_SPINY_SHELL) {
            ev |= ITEM_EV_EXPLOSION;
            record_explosion(st, o->pos, ITEM_EXPLOSION_SPINY,
                             FXI(5.44f)); /* raio maximo, ver abaixo */
            {
                int j;
                /* raio maximo do azul ~5,44 unid. modelo
                 * (escala 0x1e000 x mRadius 0x2e66, conversao
                 * >>4); limiar em dist2_xz (ja >>12) = 5,44^2.
                 * Antes FXI(9.0f) = raio 3,0. */
                for (j = 0; j < world->active_karts && j < ITEM_KARTS; j++)
                    if (world->pos[j][1] - o->pos[1] < FXI(2.5f) &&
                        o->pos[1] - world->pos[j][1] < FXI(2.5f) &&
                        dist2_xz(o->pos, world->pos[j]) < FXI(29.6f))
                        ev |= apply_hit(st, j, o->owner,
                                        ITEM_HIT_SPIN_EXPLOSION, 1,
                                        ITEM_REACT_LAUNCH_DOUBLE);
            }
        } else {
            ev |= apply_hit(st, i, o->owner, spin, 1, reaction);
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
    st->explosion_count = 0;
    if (st->thunder_block > 0) st->thunder_block--;
    if (st->spiny_block > 0) st->spiny_block--;
    if (st->blooper_block > 0) st->blooper_block--;
    for (i = 0; i < ITEM_KARTS; i++) {
        ItemKartState *k = &st->karts[i];
        ev |= roulette_step(st, i);
        if (k->boost_timer > 0) k->boost_timer--;
        if (k->gold_delay > 0) k->gold_delay--;
        if (k->star_timer > 0) k->star_timer--;
        /* Raio (AdvanceKartThunderShrink): timer correndo desce a
         * escala base 0x29/f ate 0x800; timer zerado entra na
         * tabela de volta (25 passos) e so entao libera o 0,7. */
        if (k->shrink_timer > 0) {
            k->shrink_timer--;
            if (k->shrink_scale <= 0) k->shrink_scale = FX_ONE_I;
            if (k->shrink_scale > 0x800) {
                k->shrink_scale -= 0x29;
                if (k->shrink_scale < 0x800) k->shrink_scale = 0x800;
            }
            if (k->shrink_timer == 0) {
                k->shrink_recover = 1;
                ev |= ITEM_EV_SHRINK_END;
            }
        } else if (k->shrink_recover > 0) {
            if (++k->shrink_recover > 24) {
                k->shrink_recover = 0;
                k->shrink_scale = FX_ONE_I;
            }
        }
        if (k->ink_timer > 0) k->ink_timer--;
        if (k->boo_timer > 0) k->boo_timer--;
        /* Bullet (AdvanceKartKiller): frames decorridos, fim por
         * rank apos 180f, teto 480f ou contato sustentado 120f;
         * ao disparar o fim entra o ending de ~20f (raio 1,4->1,0
         * a 0,02/f) ainda sob piloto automatico/invencivel, e so
         * no zero vem o ITEM_EV_BULLET_END (som 0xfd + estouro).
         * bullet_timer legado (teste poe 600 direto, sem use):
         * bullet_end_rank=0 desliga o fim por rank e o teto vira
         * o proprio timer, sem encurtar o que foi posto. */
        if (k->bullet_timer > 0) {
            k->bullet_frames++;
            if (!k->bullet_ending) {
                int rank = (world && i < world->active_karts)
                           ? world->position[i] : 0;
                int contact = (world && i < world->active_karts)
                              ? world->contact[i] : 0;
                if (k->bullet_contact_hold > 0)
                    k->bullet_contact_hold--;
                if (contact) {
                    k->bullet_contact_hold = 5;
                    k->bullet_contact_count++;
                } else if (k->bullet_contact_hold > 0) {
                    k->bullet_contact_count++;
                } else {
                    k->bullet_contact_count = 0;
                }
                if (k->bullet_radius < 5734) { /* 1,4 fx12 */
                    k->bullet_radius += 82;    /* 0,02/f */
                    if (k->bullet_radius > 5734)
                        k->bullet_radius = 5734;
                }
                if ((k->bullet_end_rank > 0 &&
                     k->bullet_frames >
                         ITEM_BULLET_RANK_END_FRAMES &&
                     rank > 0 && rank <= k->bullet_end_rank) ||
                    (k->bullet_end_rank > 0 &&
                     k->bullet_frames > ITEM_BULLET_MAX_FRAMES) ||
                    k->bullet_contact_count >=
                        ITEM_BULLET_CONTACT_END_FRAMES) {
                    k->bullet_ending = 1;
                    if (k->bullet_timer > ITEM_BULLET_ENDING_FRAMES)
                        k->bullet_timer = ITEM_BULLET_ENDING_FRAMES;
                }
            } else if (k->bullet_radius > FX_ONE_I) {
                k->bullet_radius -= 82;
                if (k->bullet_radius < FX_ONE_I)
                    k->bullet_radius = FX_ONE_I;
            }
            if (--k->bullet_timer == 0) {
                k->bullet_ending = 0;
                k->bullet_frames = 0;
                k->bullet_end_rank = 0;
                k->bullet_radius = FX_ONE_I;
                ev |= ITEM_EV_BULLET_END;
            }
        }
        if (k->spin_timer > 0) k->spin_timer--;
        if (k->gold_timer > 0 && --k->gold_timer == 0 &&
            k->held == ITEM_GOLD_MUSHROOM) {
            k->held = ITEM_NONE;
            k->held_count = 0;
        }
        if (k->held != ITEM_NONE) k->bot_hold_frames++;
        /* estrela derruba quem encosta (aprox.: raio 1,2):
         * push flip do original (1 volta no eixo do empurrao);
         * bullet = push double flip (2 voltas, raio maior pelo
         * fator 1,4). Duracao 75 mantida (frente 29 so muda a
         * reacao visual/yaw, nao o balanceamento). */
        if ((k->star_timer > 0 || k->bullet_timer > 0) && world &&
            i < world->active_karts) {
            int j;
            for (j = 0; j < world->active_karts && j < ITEM_KARTS; j++) {
                if (j == i) continue;
                if (world->pos[j][1] - world->pos[i][1] < FXI(2.5f) &&
                    world->pos[i][1] - world->pos[j][1] < FXI(2.5f) &&
                    dist2_xz(world->pos[i], world->pos[j]) <
                        (k->bullet_timer > 0 ? FXI(2.56f)
                                             : FXI(1.44f)))
                    ev |= apply_hit(st, j, i, ITEM_HIT_SPIN_SHELL, 0,
                                    k->bullet_timer > 0
                                        ? ITEM_REACT_PUSH_DOUBLE
                                        : ITEM_REACT_PUSH_FLIP);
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
        if (hold >= 600) {              /* cap: not guarda p/ always */
            if (dir_out) *dir_out = 1;
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

/* ---- Front 29: reacao visual/yaw by kind + win/lose ---- */

/* Soma discreta do angulo (unidades u16/volta) ate `age` frames
 * com passo inicial `step0` decaindo `decay`/frame (flip/push
 * do original), teto `cap` (65536 = 1 volta). No frame em que a
 * soma passa do teto o original zera o angulo (pousou): aqui
 * retorna cap (== 0 mod volta) e fica. */
static int react_angle_units(int age, int step0, int decay, int cap)
{
    int sum = 0, step = step0, f;
    for (f = 0; f < age; f++) {
        sum += step;
        if (sum >= cap) return cap;
        step -= decay;
        if (step < 0) step = 0;
    }
    return sum;
}

void items_hit_reaction_visual(int reaction, int age, int total,
                               float *pitch_deg, float *roll_deg,
                               float *hop)
{
    float pitch = 0.0f, roll = 0.0f, h = 0.0f;
    if (age >= 0 && total > 0 && age < total) {
        /* phase of rotacao aprox. p/ o pulinho (goes up e goes down) */
        float t = (float)age / (float)total;
        float arc = 4.0f * t * (1.0f - t); /* 0..1..0 */
        switch (reaction) {
        case ITEM_REACT_SPIN1:
            roll = 8.0f * sinf(age * 0.55f) * (1.0f - t);
            h = 0.10f * arc;
            break;
        case ITEM_REACT_SPIN2:
            roll = 12.0f * sinf(age * 0.55f) * (1.0f - t);
            h = 0.14f * arc;
            break;
        case ITEM_REACT_FLIP: /* 0x666/f -10/f, 1 lap p/ front */
            pitch = react_angle_units(age, 0x666, 10, 65536)
                    * (360.0f / 65536.0f);
            h = 0.55f * arc;
            break;
        case ITEM_REACT_PUSH_FLIP: /* 0x708/f -5/f, tomba of side */
            roll = react_angle_units(age, 0x708, 5, 65536)
                   * (360.0f / 65536.0f);
            h = 0.70f * arc;
            break;
        case ITEM_REACT_PUSH_DOUBLE: /* 0x898/f -5/f, 2 laps */
            roll = react_angle_units(age, 0x898, 5, 131072)
                   * (360.0f / 65536.0f);
            h = 0.90f * arc;
            break;
        case ITEM_REACT_LAUNCH_DOUBLE: {
            /* 0xfa0/f x0,97 (piso 0xc8), 2 voltas p/ tras
             * (mRotationAngle -= passo) + swing lateral
             * (mLaunchAxisSwing, ate 0xce4 unid. ~18 graus) */
            int sum = 0, step = 0xfa0, f;
            for (f = 0; f < age && sum < 131072; f++) {
                sum += step;
                step = step * 97 / 100;
                if (step < 0xc8) step = 0xc8;
            }
            if (sum > 131072) sum = 131072;
            /* fim: o original mistura o quaternion de volta p/
             * identidade em 30f apos pousar (AdvanceKartLaunch-
             * DoubleFlip); aqui o angulo fecha as 2 voltas nos
             * ultimos 30f da duracao mantida (80f) */
            if (age > total - 30 && total > 30)
                sum += (131072 - sum) * (age - (total - 30)) / 29;
            pitch = -sum * (360.0f / 65536.0f);
            roll = 18.0f * sinf(age * 0.098f) * (1.0f - t);
            h = 1.10f * arc;
            break;
        }
        default:
            break;
        }
    }
    if (pitch_deg) *pitch_deg = pitch;
    if (roll_deg) *roll_deg = roll;
    if (hop) *hop = h;
}

s32 items_hit_reaction_yaw_step(int reaction, int age, int dir)
{
    /* 0x750 unid./volta in rad fx32: 1872*2pi/65536*4096 = 470 */
    const s32 spin_step = 470;
    if (dir < 0) dir = -1; else dir = 1;
    switch (reaction) {
    case ITEM_REACT_SPIN1:
        return age < 35 ? dir * spin_step : 0;
    case ITEM_REACT_SPIN2:
        return age < 70 ? dir * spin_step : 0;
    case ITEM_REACT_FLIP:
    case ITEM_REACT_LAUNCH_DOUBLE:
    case ITEM_REACT_PUSH_FLIP:
    case ITEM_REACT_PUSH_DOUBLE:
        return 0; /* rumo preservado, as o original */
    default:
        return FXI(0.25f); /* legado MapObj, without kind */
    }
}

int items_finish_result(int kart_count, int position)
{
    /* gFinishResultByRank (character_animation.c): linhas
     * n_karts=2..8, colunas posicao=1..8; 0 win 1 neither 2 lose */
    static const s8 table[7][8] = {
        {0, 2, 0, 0, 0, 0, 0, 0},
        {0, 1, 2, 0, 0, 0, 0, 0},
        {0, 0, 1, 2, 0, 0, 0, 0},
        {0, 0, 1, 1, 2, 0, 0, 0},
        {0, 0, 0, 1, 1, 2, 0, 0},
        {0, 0, 0, 1, 1, 2, 2, 0},
        {0, 0, 0, 1, 1, 1, 2, 2}
    };
    if (kart_count < 2 || kart_count > 8 ||
        position < 1 || position > kart_count)
        return 1;
    return table[kart_count - 2][position - 1];
}
