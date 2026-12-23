/* modes.c - logica pura dos modos offline (ver include/modes.h).
 * Sem gsKit/libpad/malloc/rede. Integracao com main.c/race.c e do
 * runtime: ele monta a corrida via ModeRaceConfig e alimenta eventos. */
#include <string.h>
#include <stdio.h>
#include "modes.h"
#include "fase6.h"

const char *mode_name(MkdsMode m)
{
    switch (m) {
    case MODE_GRAND_PRIX:    return "Grand Prix (50/100/150/Mirror, 8 cups)";
    case MODE_TIME_TRIAL:    return "Time Trials (records + ghost on MC)";
    case MODE_VS_OFFLINE:    return "VS offline (up to 7 bots)";
    case MODE_BATTLE:        return "Battle (Balloon: L2; Shine Runners)";
    case MODE_MISSION:       return "Mission Mode (7 levels + bosses)";
    case MODE_EMBLEM_EDITOR: return "Emblem editor 32x32 (D-Pad/analog)";
    }
    return "?";
}

int mode_is_implemented(MkdsMode m)
{
    /* Logica implementada+testada p/ os 5 modos de corrida; menu/
     * render integracao no main.c ainda nao. Emblem: nao. */
    return m >= MODE_GRAND_PRIX && m <= MODE_MISSION;
}

/* ---- class ---- */
int mode_class_valid(ModeCc cc)
{
    return cc == MODE_CC_50 || cc == MODE_CC_100 ||
           cc == MODE_CC_150 || cc == MODE_CC_MIRROR;
}
ModeClass mode_class_of(ModeCc cc)
{
    ModeClass c;
    c.mirror = (cc == MODE_CC_MIRROR);
    c.cc = c.mirror ? 150 : (int)cc;
    return c;
}
static int class_index(ModeClass c) /* 0..3 p/ progress */
{
    if (c.mirror) return 3;
    return c.cc == 50 ? 0 : c.cc == 100 ? 1 : 2;
}

/* ---- Grand Prix ---- */
/* rankpoint.rpt (ROM europeia, MainRace.carc): a 1a linha do
 * arquivo e o cabecalho NKPT; LookupRankPoints le rows+offset+1.
 * Linhas abaixo = arquivo[1..19] na ordem: GP, VS 8..2 karts,
 * equipes desequilibradas 8..2, equipes equilibradas 8..4. */
static const u8 rankpoint_rows[19][MODE_KARTS] = {
    {10, 8, 6, 4, 3, 2, 1, 0},   /* GP (e VS 8 karts: line equal) */
    {10, 8, 6, 4, 3, 2, 1, 0},   /* VS 8 */
    {10, 8, 6, 4, 2, 1, 0, 0},   /* VS 7 */
    {10, 8, 6, 3, 1, 0, 0, 0},   /* VS 6 */
    {10, 8, 5, 2, 0, 0, 0, 0},   /* VS 5 */
    {10, 7, 4, 1, 0, 0, 0, 0},   /* VS 4 */
    {10, 7, 4, 0, 0, 0, 0, 0},   /* VS 3 */
    {10, 5, 0, 0, 0, 0, 0, 0},   /* VS 2 */
    {15, 7, 2, 2, 1, 1, 0, 0},   /* teams deseq. 8 */
    {15, 7, 3, 1, 1, 0, 0, 0},   /* teams deseq. 7 */
    {15, 6, 2, 1, 1, 0, 0, 0},   /* teams deseq. 6 */
    {15, 6, 2, 1, 0, 0, 0, 0},   /* teams deseq. 5 */
    {15, 6, 2, 0, 0, 0, 0, 0},   /* teams deseq. 4 */
    {15, 6, 1, 0, 0, 0, 0, 0},   /* teams deseq. 3 */
    {15, 5, 0, 0, 0, 0, 0, 0},   /* teams deseq. 2 */
    {15, 12, 9, 6, 4, 2, 1, 0},  /* teams equil. 8 (4x4) */
    {15, 12, 9, 6, 3, 1, 0, 0},  /* teams equil. 7 */
    {15, 11, 8, 5, 3, 1, 0, 0},  /* teams equil. 6 */
    {15, 11, 8, 3, 1, 0, 0, 0}   /* teams equil. 5 */
    /* equipes equil. 4 (2x2) = {15,10,6,1}: linha 19 do arquivo,
     * fora da tabela p/ nao deslocar os indices acima; ver
     * rank_points_teams. */
};
int rank_points(int kart_count, int position)
{
    if (kart_count < 1 || kart_count > MODE_KARTS) return 0;
    if (position < 1 || position > kart_count) return 0;
    if (kart_count == 1) return 10; /* without line own no file */
    return rankpoint_rows[1 + (MODE_KARTS - kart_count)][position - 1];
}
int rank_points_teams(int kart_count, int position,
                      int team0_count, int team1_count)
{
    static const u8 equil4[MODE_KARTS] = {15, 10, 6, 1, 0, 0, 0, 0};
    int balanced;
    if (kart_count < 2 || kart_count > MODE_KARTS) return 0;
    if (position < 1 || position > kart_count) return 0;
    /* LookupRankPoints: baseRow 0xf (equil.) so com >3 karts e
     * os dois lados >1; senao baseRow 8 (deseq.). */
    balanced = kart_count > 3 && team0_count > 1 && team1_count > 1;
    if (balanced && kart_count == 4) return equil4[position - 1];
    if (balanced)
        return rankpoint_rows[15 + (MODE_KARTS - kart_count)]
                             [position - 1];
    return rankpoint_rows[8 + (MODE_KARTS - kart_count)][position - 1];
}
int gp_points_for_position(int position)
{
    if (position < 1 || position > MODE_KARTS) return 0;
    return rankpoint_rows[0][position - 1];
}
const char *gp_cup_name(int cup)
{
    static const char *names[MODE_CUPS] = {
        "Mushroom Cup", "Flower Cup", "Star Cup", "Special Cup",
        "Shell Cup", "Banana Cup", "Leaf Cup", "Lightning Cup"
    };
    if (cup < 0 || cup >= MODE_CUPS) return NULL;
    return names[cup];
}
int gp_cup_track(int cup, int index)
{
    if (cup < 0 || cup >= MODE_CUPS || index < 0 || index >= MODE_CUP_TRACKS)
        return -1;
    return cup * MODE_CUP_TRACKS + index;
}
int gp_init(GpState *gp, int cup, ModeCc cc)
{
    if (!gp || cup < 0 || cup >= MODE_CUPS || !mode_class_valid(cc)) return -1;
    memset(gp, 0, sizeof(*gp));
    gp->cup = cup;
    gp->cls = mode_class_of(cc);
    return 0;
}
int gp_current_track(const GpState *gp)
{
    if (!gp || gp->done) return -1;
    return gp_cup_track(gp->cup, gp->race_index);
}
ModeRaceConfig gp_race_config(const GpState *gp)
{
    ModeRaceConfig c;
    memset(&c, 0, sizeof(c));
    c.track_id = gp_current_track(gp);
    c.cc = gp->cls.cc; c.mirror = gp->cls.mirror;
    c.bot_count = 7; c.items_enabled = 1; c.laps = 3;
    return c;
}
static int valid_finish_order(const int order[MODE_KARTS])
{
    int seen[MODE_KARTS] = {0};
    int i;
    for (i = 0; i < MODE_KARTS; i++) {
        if (order[i] < 0 || order[i] >= MODE_KARTS || seen[order[i]]) return 0;
        seen[order[i]] = 1;
    }
    return 1;
}
int gp_record_race_score(GpState *gp, const int finish_order[MODE_KARTS],
                         int race_score)
{
    int r = gp_record_race(gp, finish_order);
    if (r == 0) gp->score_total += race_score;
    return r;
}
int gp_grade(const GpState *gp)
{
    if (!gp) return 0;
    return f6_gp_grade(gp->score_total, gp->points[MODE_PLAYER]);
}
int gp_record_race(GpState *gp, const int finish_order[MODE_KARTS])
{
    int pos;
    if (!gp || gp->done || !valid_finish_order(finish_order)) return -1;
    for (pos = 1; pos <= MODE_KARTS; pos++) {
        int k = finish_order[pos - 1];
        gp->last_position[k] = pos;
        gp->last_points[k] = gp_points_for_position(pos);
        gp->points[k] += gp->last_points[k];
        gp->position_sum[k] += pos;
        if (pos == 1) gp->wins[k]++;
    }
    gp->race_index++;
    if (gp->race_index >= MODE_CUP_TRACKS) gp->done = 1;
    return 0;
}
/* Chave de ordenacao original (race_end.c SetKartCupRanks):
 * total*16 + humano*8 + (8 - posicao na ultima corrida).
 * Sem corrida ainda (last_position 0) vale 9: jogador na frente
 * pelo bit humano, CPUs em ordem de kart. */
static int standings_key(int total, int kart, int last_position)
{
    int pos = last_position >= 1 && last_position <= MODE_KARTS
                  ? last_position : MODE_KARTS + 1;
    return total * 16 + (kart == MODE_PLAYER ? 8 : 0) +
           (MODE_KARTS - pos);
}
static void sort_by_key(const int key[MODE_KARTS],
                        int order[MODE_KARTS])
{
    int i, j;
    for (i = 0; i < MODE_KARTS; i++) order[i] = i;
    for (i = 1; i < MODE_KARTS; i++) {           /* insertion sort */
        int k = order[i];
        for (j = i - 1; j >= 0; j--) {
            int o = order[j];
            if (!(key[k] > key[o] || (key[k] == key[o] && k < o)))
                break;
            order[j + 1] = o;
        }
        order[j + 1] = k;
    }
}
void gp_standings(const GpState *gp, int order[MODE_KARTS])
{
    int key[MODE_KARTS], i;
    for (i = 0; i < MODE_KARTS; i++)
        key[i] = standings_key(gp->points[i], i, gp->last_position[i]);
    sort_by_key(key, order);
}
int gp_rank_of(const GpState *gp, int kart)
{
    int order[MODE_KARTS], i;
    if (!gp || kart < 0 || kart >= MODE_KARTS) return -1;
    gp_standings(gp, order);
    for (i = 0; i < MODE_KARTS; i++) if (order[i] == kart) return i + 1;
    return -1;
}
GpTrophy gp_trophy(const GpState *gp, int kart)
{
    int rank;
    if (!gp || !gp->done) return GP_TROPHY_NONE;
    rank = gp_rank_of(gp, kart);
    if (rank == 1) return GP_TROPHY_GOLD;
    if (rank == 2) return GP_TROPHY_SILVER;
    if (rank == 3) return GP_TROPHY_BRONZE;
    return GP_TROPHY_NONE;
}
int gp_stars(const GpState *gp, int kart)
{
    if (!gp || kart < 0 || kart >= MODE_KARTS || !gp->done) return 0;
    if (kart != MODE_PLAYER) return 0; /* grade e do player (original) */
    return f6_grade_stars(gp_grade(gp));
}
u32 gp_unlocked_mask_after(const GpState *gp, u32 mask)
{
    (void)gp;
    return mask | (1u << 0) | (1u << 1) | (1u << 4) | (1u << 5);
}

/* ---- Progress / serializacao ---- */
void modes_progress_init(ModesProgress *p)
{
    int i;
    memset(p, 0, sizeof(*p));
    for (i = 0; i < 4; i++)
        p->cups_unlocked[i] = (1u<<0)|(1u<<1)|(1u<<4)|(1u<<5);
}
int modes_progress_apply_gp(ModesProgress *p, const GpState *gp)
{
    int ci, improved = 0;
    u32 before;
    if (!p || !gp || !gp->done) return 0;
    ci = class_index(gp->cls);
    if (gp_trophy(gp, MODE_PLAYER) > (GpTrophy)p->trophy[ci][gp->cup]) {
        p->trophy[ci][gp->cup] = (u8)gp_trophy(gp, MODE_PLAYER);
        improved = 1;
    }
    if (gp_stars(gp, MODE_PLAYER) > p->stars[ci][gp->cup]) {
        p->stars[ci][gp->cup] = (u8)gp_stars(gp, MODE_PLAYER);
        improved = 1;
    }
    before = p->cups_unlocked[ci];
    {
        u8 gold[4][MODE_CUPS];
        int a, b;
        for (a = 0; a < 4; a++)
            for (b = 0; b < MODE_CUPS; b++)
                gold[a][b] = p->trophy[a][b] == GP_TROPHY_GOLD;
        p->cups_unlocked[ci] = f6_unlocked_cups(gold, ci);
    }
    if (p->cups_unlocked[ci] != before) improved = 1;
    return improved;
}
/* Layout LE: magic 'MKMP', ver u16, depois campos na ordem da struct,
 * checksum u32 (soma*33) no fim. Tamanho fixo MODES_PROGRESS_BLOB_SIZE. */
static void put32(u8 *b, u32 *o, u32 v)
{
    b[*o] = v; b[*o+1] = v >> 8; b[*o+2] = v >> 16; b[*o+3] = v >> 24;
    *o += 4;
}
static u32 get32(const u8 *b, u32 *o)
{
    u32 v = b[*o] | (b[*o+1] << 8) | ((u32)b[*o+2] << 16) |
            ((u32)b[*o+3] << 24);
    *o += 4;
    return v;
}
static u32 blob_checksum(const u8 *b, u32 n)
{
    u32 s = 0, i;
    for (i = 0; i < n; i++) s = s * 33u + b[i];
    return s;
}
int modes_progress_serialize(const ModesProgress *p, u8 *buf, u32 cap)
{
    u32 o = 0;
    int i, j;
    if (!p || !buf || cap < MODES_PROGRESS_BLOB_SIZE) return -1;
    memset(buf, 0, MODES_PROGRESS_BLOB_SIZE);
    put32(buf, &o, 0x504D4B4Du); /* 'MKMP' LE */
    put32(buf, &o, 1);           /* version */
    for (i = 0; i < 4; i++) put32(buf, &o, p->cups_unlocked[i]);
    for (i = 0; i < 4; i++) for (j = 0; j < MODE_CUPS; j++) buf[o++] = p->trophy[i][j];
    for (i = 0; i < 4; i++) for (j = 0; j < MODE_CUPS; j++) buf[o++] = p->stars[i][j];
    for (i = 0; i < MODE_TRACKS; i++) put32(buf, &o, p->tt_best_lap_frames[i]);
    for (i = 0; i < MODE_TRACKS; i++) put32(buf, &o, p->tt_best_total_frames[i]);
    for (i = 0; i < MODES_MISSION_LEVELS; i++)
        for (j = 0; j < MODES_MISSIONS_PER_LEVEL; j++)
            buf[o++] = p->mission_stars[i][j];
    o = MODES_PROGRESS_BLOB_SIZE - 4;
    put32(buf, &o, blob_checksum(buf, MODES_PROGRESS_BLOB_SIZE - 4));
    return MODES_PROGRESS_BLOB_SIZE;
}
int modes_progress_deserialize(ModesProgress *p, const u8 *buf, u32 len)
{
    u32 o = 0;
    int i, j;
    if (!p || !buf || len < MODES_PROGRESS_BLOB_SIZE) return -1;
    if (blob_checksum(buf, MODES_PROGRESS_BLOB_SIZE - 4) !=
        (u32)(buf[MODES_PROGRESS_BLOB_SIZE-4] |
              (buf[MODES_PROGRESS_BLOB_SIZE-3] << 8) |
              ((u32)buf[MODES_PROGRESS_BLOB_SIZE-2] << 16) |
              ((u32)buf[MODES_PROGRESS_BLOB_SIZE-1] << 24)))
        return -1;
    if (get32(buf, &o) != 0x504D4B4Du || get32(buf, &o) != 1) return -1;
    memset(p, 0, sizeof(*p));
    for (i = 0; i < 4; i++) p->cups_unlocked[i] = get32(buf, &o);
    for (i = 0; i < 4; i++) for (j = 0; j < MODE_CUPS; j++) p->trophy[i][j] = buf[o++];
    for (i = 0; i < 4; i++) for (j = 0; j < MODE_CUPS; j++) p->stars[i][j] = buf[o++];
    for (i = 0; i < MODE_TRACKS; i++) p->tt_best_lap_frames[i] = get32(buf, &o);
    for (i = 0; i < MODE_TRACKS; i++) p->tt_best_total_frames[i] = get32(buf, &o);
    for (i = 0; i < MODES_MISSION_LEVELS; i++)
        for (j = 0; j < MODES_MISSIONS_PER_LEVEL; j++)
            p->mission_stars[i][j] = buf[o++];
    return 0;
}

/* ---- Time Trials ---- */
int tt_init(TtState *tt, int track_id, int laps)
{
    if (!tt || track_id < 0 || track_id >= MODE_TRACKS ||
        laps < 1 || laps > 8) return -1;
    memset(tt, 0, sizeof(*tt));
    tt->track_id = track_id;
    tt->laps_total = laps;
    tt->lap = 1;
    return 0;
}
ModeRaceConfig tt_race_config(const TtState *tt)
{
    ModeRaceConfig c;
    memset(&c, 0, sizeof(c));
    c.track_id = tt->track_id;
    c.cc = 150; c.mirror = 0;
    c.bot_count = 0;           /* sozinho: bots desligados */
    c.items_enabled = 0;
    c.laps = tt->laps_total;
    return c;
}
int tt_on_lap_crossed(TtState *tt, u32 frame)
{
    u32 lap_time;
    if (!tt || tt->finished || frame < tt->lap_start_frame) return 0;
    if (!tt->started) {
        /* Cruzamento da largada (lap 0->1 do race.c): abre a
         * volta 1. Antes fechava uma "lap" de ~30 frames,
         * gravava isso como melhor volta e terminava o TT
         * depois de 2 voltas de verdade. */
        tt->started = 1;
        tt->lap_start_frame = frame;
        return 0;
    }
    lap_time = frame - tt->lap_start_frame;
    tt->lap_frames[tt->lap - 1] = lap_time;
    if (!tt->best_lap_frames || lap_time < tt->best_lap_frames)
        tt->best_lap_frames = lap_time;
    tt->lap_start_frame = frame;
    if (tt->lap >= tt->laps_total) {
        tt->finished = 1;
        tt->total_frames = frame;
        return 2;
    }
    tt->lap++;
    return 1;
}
int tt_apply_records(ModesProgress *p, const TtState *tt)
{
    int flags = 0;
    if (!p || !tt || !tt->finished) return 0;
    if (!p->tt_best_lap_frames[tt->track_id] ||
        tt->best_lap_frames < p->tt_best_lap_frames[tt->track_id]) {
        p->tt_best_lap_frames[tt->track_id] = tt->best_lap_frames;
        flags |= 1;
    }
    if (!p->tt_best_total_frames[tt->track_id] ||
        tt->total_frames < p->tt_best_total_frames[tt->track_id]) {
        p->tt_best_total_frames[tt->track_id] = tt->total_frames;
        flags |= 2;
    }
    return flags;
}

/* ---- Ghost ---- */
int ghost_writer_init(GhostWriter *w, u8 *buf, u32 cap, int track_id)
{
    if (!w || !buf || cap < GHOST_HEADER_SIZE + 17 ||
        track_id < 0 || track_id >= MODE_TRACKS) return -1;
    memset(w, 0, sizeof(*w));
    memset(buf, 0, GHOST_HEADER_SIZE);
    w->buf = buf; w->cap = cap; w->len = GHOST_HEADER_SIZE;
    w->track_id = track_id;
    return 0;
}
static int ghost_put_key(GhostWriter *w, const s32 v[4])
{
    u32 o = w->len;
    int i;
    if (o + 17 > w->cap) return -1;
    w->buf[o++] = 1;
    for (i = 0; i < 4; i++) put32(w->buf, &o, (u32)v[i]);
    w->len = o;
    return 0;
}
int ghost_writer_push(GhostWriter *w, u32 frame, const s32 pos[3], s32 yaw)
{
    s32 v[4];
    int i, need_key;
    if (!w || w->overflowed) return -1;
    if (w->started && frame - w->last_frame < GHOST_SAMPLE_PERIOD)
        return 1;                       /* outside do periodo */
    v[0] = pos[0]; v[1] = pos[1]; v[2] = pos[2]; v[3] = yaw;
    need_key = !w->started;
    if (!need_key)
        for (i = 0; i < 4; i++) {
            s32 d = v[i] - w->last[i];
            if (d < -32768 || d > 32767) need_key = 1;
        }
    if (need_key) {
        if (ghost_put_key(w, v) != 0) { w->overflowed = 1; return -1; }
    } else {
        u32 o = w->len;
        if (o + 9 > w->cap) { w->overflowed = 1; return -1; }
        w->buf[o++] = 0;
        for (i = 0; i < 4; i++) {
            u16 d = (u16)(v[i] - w->last[i]);
            w->buf[o++] = d & 0xFF; w->buf[o++] = d >> 8;
        }
        w->len = o;
    }
    memcpy(w->last, v, sizeof(v));
    w->last_frame = frame;
    w->started = 1;
    w->count++;
    return 0;
}
u32 ghost_writer_finish(GhostWriter *w, u32 total_frames)
{
    u32 o = 0;
    if (!w) return 0;
    put32(w->buf, &o, 0x48474B4Du);     /* 'MKGH' LE */
    put32(w->buf, &o, 1);               /* version */
    put32(w->buf, &o, (u32)w->track_id);
    put32(w->buf, &o, GHOST_SAMPLE_PERIOD);
    put32(w->buf, &o, w->count);
    put32(w->buf, &o, total_frames);
    put32(w->buf, &o, w->last_frame);
    put32(w->buf, &o, blob_checksum(w->buf + GHOST_HEADER_SIZE,
                                    w->len - GHOST_HEADER_SIZE));
    return w->len;
}
int ghost_reader_init(GhostReader *r, const u8 *buf, u32 len)
{
    u32 o = 0, period, last_frame, csum;
    if (!r || !buf || len < GHOST_HEADER_SIZE) return -1;
    if (get32(buf, &o) != 0x48474B4Du || get32(buf, &o) != 1) return -1;
    r->buf = buf; r->len = len;
    r->track_id = (int)get32(buf, &o);
    period = get32(buf, &o);
    r->count = get32(buf, &o);
    r->total_frames = get32(buf, &o);
    last_frame = get32(buf, &o);
    csum = get32(buf, &o);
    (void)last_frame;
    if (period != GHOST_SAMPLE_PERIOD || r->count == 0 ||
        r->track_id < 0 || r->track_id >= MODE_TRACKS) return -1;
    if (blob_checksum(buf + GHOST_HEADER_SIZE, len - GHOST_HEADER_SIZE) != csum)
        return -1;
    return 0;
}
/* Decodifica sample idx (0-based) p/ v[4]; -1 if truncado. */
static int ghost_decode(const GhostReader *r, u32 idx, s32 v[4])
{
    u32 o = GHOST_HEADER_SIZE, i;
    memset(v, 0, 4 * sizeof(s32));
    for (i = 0; i <= idx; i++) {
        int j;
        if (o >= r->len) return -1;
        if (r->buf[o] == 1) {
            o++;
            if (o + 16 > r->len) return -1;
            for (j = 0; j < 4; j++) v[j] = (s32)get32(r->buf, &o);
        } else if (r->buf[o] == 0) {
            o++;
            if (o + 8 > r->len) return -1;
            for (j = 0; j < 4; j++) {
                s16 d = (s16)(r->buf[o] | (r->buf[o+1] << 8));
                o += 2;
                v[j] += d;
            }
        } else return -1;
    }
    return 0;
}
int ghost_reader_at(const GhostReader *r, u32 frame, s32 pos[3], s32 *yaw)
{
    s32 a[4], b[4];
    u32 idx;
    int i;
    if (!r || !pos || !yaw || r->count == 0) return -1;
    idx = frame / GHOST_SAMPLE_PERIOD;
    if (idx >= r->count - 1 || r->count == 1) {
        if (ghost_decode(r, r->count - 1, a) != 0) return -1;
        pos[0] = a[0]; pos[1] = a[1]; pos[2] = a[2]; *yaw = a[3];
        return 0;
    }
    if (ghost_decode(r, idx, a) != 0 || ghost_decode(r, idx + 1, b) != 0)
        return -1;
    {
        s32 frac = (s32)(frame % GHOST_SAMPLE_PERIOD); /* 0 or 1 */
        s32 out[4];
        for (i = 0; i < 4; i++)
            out[i] = a[i] + (b[i] - a[i]) * frac / GHOST_SAMPLE_PERIOD;
        pos[0] = out[0]; pos[1] = out[1]; pos[2] = out[2]; *yaw = out[3];
    }
    return 0;
}


/* ---- Ghost no Memory Card (format pure) ---- */
int ghost_mc_filename(int track_id, char *buf, int cap)
{
    if (!buf || cap < 20 || track_id < 0 || track_id >= MODE_TRACKS)
        return -1;
    return snprintf(buf, (size_t)cap, "%s/GHOST%02d.GHO",
                    GHOST_MC_DIR, track_id);
}
int ghost_mc_pack(u8 *out, u32 cap, const u8 *blob, u32 blob_len,
                  int character, int kart, u32 best_lap_frames)
{
    GhostReader r;
    u32 o = 0;
    if (!out || !blob || cap < GHOST_MC_HEADER_SIZE + blob_len)
        return -1;
    if (ghost_reader_init(&r, blob, blob_len) != 0) return -1;
    memset(out, 0, GHOST_MC_HEADER_SIZE);
    put32(out, &o, 0x4D474B4Du);        /* 'MKGM' LE */
    put32(out, &o, 1);                  /* version */
    put32(out, &o, (u32)r.track_id);
    put32(out, &o, r.total_frames);
    put32(out, &o, best_lap_frames);
    put32(out, &o, (u32)character);
    put32(out, &o, (u32)kart);
    put32(out, &o, blob_len);
    put32(out, &o, blob_checksum(blob, blob_len));
    memcpy(out + GHOST_MC_HEADER_SIZE, blob, blob_len);
    return (int)(GHOST_MC_HEADER_SIZE + blob_len);
}
int ghost_mc_unpack(const u8 *buf, u32 len, int *track_id,
                    u32 *total_frames, u32 *best_lap_frames,
                    int *character, int *kart,
                    const u8 **blob_out, u32 *blob_len_out)
{
    u32 o = 0, blob_len, csum;
    GhostReader r;
    if (!buf || len < GHOST_MC_HEADER_SIZE) return -1;
    if (get32(buf, &o) != 0x4D474B4Du || get32(buf, &o) != 1) return -1;
    if (track_id) *track_id = (int)get32(buf, &o); else o += 4;
    if (total_frames) *total_frames = get32(buf, &o); else o += 4;
    if (best_lap_frames) *best_lap_frames = get32(buf, &o); else o += 4;
    if (character) *character = (int)get32(buf, &o); else o += 4;
    if (kart) *kart = (int)get32(buf, &o); else o += 4;
    blob_len = get32(buf, &o);
    csum = get32(buf, &o);
    if (blob_len == 0 || GHOST_MC_HEADER_SIZE + blob_len > len) return -1;
    if (blob_checksum(buf + GHOST_MC_HEADER_SIZE, blob_len) != csum)
        return -1;
    if (ghost_reader_init(&r, buf + GHOST_MC_HEADER_SIZE, blob_len) != 0)
        return -1;
    if (track_id && *track_id != r.track_id) return -1;
    if (blob_out) *blob_out = buf + GHOST_MC_HEADER_SIZE;
    if (blob_len_out) *blob_len_out = blob_len;
    return 0;
}
int ghost_mc_should_replace(u32 existing_total, u32 new_total)
{
    if (new_total == 0) return 0;
    return existing_total == 0 || new_total < existing_total;
}

/* ---- VS ---- */
int vs_rules_valid(const VsRules *r)
{
    if (!r) return 0;
    return r->bot_count >= 0 && r->bot_count <= 7 &&
           mode_class_valid(r->cc) &&
           r->track_order >= VS_TRACK_ORDERED &&
           r->track_order <= VS_TRACK_CHOOSE &&
           r->race_count >= 0 && r->race_count <= 32 &&
           r->start_track >= 0 && r->start_track < MODE_TRACKS;
}
static u32 vs_rand(VsState *vs)
{
    vs->rng = vs->rng * 1664525u + 1013904223u;
    return vs->rng >> 16;
}
int vs_init(VsState *vs, const VsRules *rules, u32 rng_seed)
{
    if (!vs || !vs_rules_valid(rules)) return -1;
    memset(vs, 0, sizeof(*vs));
    vs->rules = *rules;
    vs->rng = rng_seed ? rng_seed : 0x1234567u;
    vs->current_track = rules->track_order == VS_TRACK_RANDOM
        ? (int)(vs_rand(vs) % MODE_TRACKS) : rules->start_track;
    return 0;
}
ModeRaceConfig vs_race_config(const VsState *vs)
{
    ModeRaceConfig c;
    ModeClass cls = mode_class_of(vs->rules.cc);
    memset(&c, 0, sizeof(c));
    c.track_id = vs->current_track;
    c.cc = cls.cc; c.mirror = cls.mirror;
    c.bot_count = vs->rules.bot_count;
    c.items_enabled = vs->rules.items_enabled;
    c.laps = 3;
    return c;
}
int vs_choose_track(VsState *vs, int track_id)
{
    if (!vs || track_id < 0 || track_id >= MODE_TRACKS) return -1;
    vs->current_track = track_id;
    return 0;
}
int vs_record_race(VsState *vs, const int finish_order[MODE_KARTS])
{
    int pos, active = vs ? vs->rules.bot_count + 1 : 0;
    if (!vs || vs->done || !valid_finish_order(finish_order)) return -1;
    for (pos = 1; pos <= MODE_KARTS; pos++) {
        int k = finish_order[pos - 1];
        if (k >= active) continue;       /* slot without kart */
        vs->last_position[k] = pos;
        /* Tabela pelo numero de karts ativos (rankpoint.rpt),
         * nao a do GP: 4 karts = 10/7/4/1, 2 = 10/5 etc. */
        vs->last_points[k] = vs->rules.points_enabled
                                 ? rank_points(active, pos) : 0;
        vs->points[k] += vs->last_points[k];
        if (pos == 1) vs->wins[k]++;
    }
    vs->race_index++;
    if (vs->rules.race_count > 0 && vs->race_index >= vs->rules.race_count) {
        vs->done = 1;
        return 0;
    }
    if (vs->rules.track_order == VS_TRACK_ORDERED)
        vs->current_track = (vs->current_track + 1) % MODE_TRACKS;
    else if (vs->rules.track_order == VS_TRACK_RANDOM) {
        int next;
        do { next = (int)(vs_rand(vs) % MODE_TRACKS); }
        while (next == vs->current_track);
        vs->current_track = next;
    }
    return 0;
}
void vs_standings(const VsState *vs, int order[MODE_KARTS])
{
    int key[MODE_KARTS], i;
    for (i = 0; i < MODE_KARTS; i++)
        key[i] = standings_key(vs->rules.points_enabled
                                   ? vs->points[i] : vs->wins[i],
                               i, vs->last_position[i]);
    sort_by_key(key, order);
}

/* ---- Battle ---- */
int battle_init(BattleState *b, BattleKind kind, int kart_count,
                int time_limit_frames)
{
    int i;
    if (!b || kart_count < 2 || kart_count > MODE_KARTS ||
        (kind != BATTLE_BALLOON && kind != BATTLE_SHINE)) return -1;
    memset(b, 0, sizeof(*b));
    b->kind = kind;
    b->kart_count = kart_count;
    b->time_left_frames = time_limit_frames;
    b->winner = -1;
    b->shines_ground = BATTLE_SHINE_TOTAL;
    b->shine_period_left = BATTLE_SHINE_FIRST_PERIOD_FRAMES;
    b->shine_periods_done = 0;
    for (i = 0; i < kart_count; i++) {
        b->alive[i] = 1;
        b->balloons[i] = BATTLE_BALLOONS_START;
        b->reserve[i] = BATTLE_BALLOON_STOCK - BATTLE_BALLOONS_START;
    }
    return 0;
}
ModeRaceConfig battle_race_config(const BattleState *b, int arena_track_id)
{
    ModeRaceConfig c;
    memset(&c, 0, sizeof(c));
    c.track_id = arena_track_id;
    c.cc = 100; c.mirror = 0;
    c.bot_count = b->kart_count - 1;
    c.items_enabled = 1;
    c.laps = 0;                  /* without laps: tempo/eliminacao */
    return c;
}
static int battle_alive_count(const BattleState *b)
{
    int i, n = 0;
    for (i = 0; i < b->kart_count; i++) n += b->alive[i] != 0;
    return n;
}
static int battle_check_over(BattleState *b)
{
    int i;
    if (b->over) return 0;
    if (battle_alive_count(b) <= 1) {
        b->over = 1;
        b->winner = -1;
        for (i = 0; i < b->kart_count; i++)
            if (b->alive[i]) b->winner = i;
        return BATTLE_EV_OVER;
    }
    return 0;
}
int battle_hit(BattleState *b, int victim, int attacker)
{
    int ev = 0;
    if (!b || b->over || victim < 0 || victim >= b->kart_count ||
        !b->alive[victim]) return 0;
    ev |= BATTLE_EV_HIT;
    if (attacker >= 0 && attacker < b->kart_count && attacker != victim &&
        b->alive[attacker] && b->kind == BATTLE_BALLOON)
        b->score[attacker]++;
    if (b->kind == BATTLE_BALLOON) {
        if (b->balloons[victim] > 0) b->balloons[victim]--;
        b->inflate_progress[victim] = 0;
        /* Zerou os inflados = eliminado, mesmo com reserva: encher
         * (Circulo/L2) e preventivo, antes de perder o ultimo. */
        if (b->balloons[victim] == 0) {
            b->alive[victim] = 0;
            ev |= BATTLE_EV_ELIMINATED;
        }
    } else if (b->score[victim] > 0) {
        /* Shine: derruba 1 p/ o chao (o main reativa um ponto
         * OBJI 107 da arena p/ ele ser pego de novo). */
        b->score[victim]--;
        b->shines_ground++;
        ev |= BATTLE_EV_SHINE_DROP;
    }
    ev |= battle_check_over(b);
    return ev;
}
int battle_inflate_hold(BattleState *b, int kart, int holding)
{
    if (!b || b->over || b->kind != BATTLE_BALLOON ||
        kart < 0 || kart >= b->kart_count || !b->alive[kart]) return 0;
    if (!holding) { b->inflate_progress[kart] = 0; return 0; }
    if (b->reserve[kart] <= 0 || b->balloons[kart] >= BATTLE_BALLOONS_MAX)
        return 0;
    if (++b->inflate_progress[kart] >= BATTLE_INFLATE_FRAMES) {
        b->inflate_progress[kart] = 0;
        b->reserve[kart]--;
        b->balloons[kart]++;
        return BATTLE_EV_INFLATED;
    }
    return 0;
}
int battle_shine_pickup(BattleState *b, int kart)
{
    if (!b || b->over || b->kind != BATTLE_SHINE ||
        b->shines_ground <= 0 ||
        kart < 0 || kart >= b->kart_count || !b->alive[kart]) return 0;
    b->shines_ground--;
    b->score[kart]++;
    return BATTLE_EV_SHINE_PICK;
}
int battle_tick(BattleState *b)
{
    int ev = 0, i;
    if (!b || b->over) return 0;
    if (b->kind == BATTLE_SHINE && battle_alive_count(b) > 1 &&
        --b->shine_period_left <= 0) {
        /* Fim do periodo: quem tem menos Shines sai (todos os
         * empatados no minimo); se todos tem o mesmo tanto,
         * ninguem sai. Shines do eliminado voltam p/ o chao. */
        int mn = -1, mx = -1;
        for (i = 0; i < b->kart_count; i++) {
            if (!b->alive[i]) continue;
            if (mn < 0 || b->score[i] < mn) mn = b->score[i];
            if (mx < 0 || b->score[i] > mx) mx = b->score[i];
        }
        if (mn >= 0 && mn < mx) {
            for (i = 0; i < b->kart_count; i++) {
                if (!b->alive[i] || b->score[i] != mn) continue;
                b->alive[i] = 0;
                b->shines_ground += b->score[i];
                b->score[i] = 0;
                ev |= BATTLE_EV_ELIMINATED;
            }
        }
        b->shine_periods_done++;
        b->shine_period_left = BATTLE_SHINE_PERIOD_FRAMES;
        ev |= battle_check_over(b);
        if (b->over) return ev;
    }
    if (b->time_left_frames > 0 && --b->time_left_frames == 0) {
        int best = -1;
        for (i = 0; i < b->kart_count; i++) {
            if (!b->alive[i]) continue;
            if (best < 0) { best = i; continue; }
            if (b->kind == BATTLE_BALLOON) {
                if (b->balloons[i] > b->balloons[best] ||
                    (b->balloons[i] == b->balloons[best] &&
                     b->score[i] > b->score[best])) best = i;
            } else if (b->score[i] > b->score[best]) best = i;
        }
        b->over = 1;
        b->winner = best;
        ev |= BATTLE_EV_OVER;
    }
    return ev;
}


BattleKind battle_kind_from_menu(int menu_index)
{
    return menu_index == 1 ? BATTLE_SHINE : BATTLE_BALLOON;
}
const char *battle_kind_name(BattleKind kind)
{
    return kind == BATTLE_SHINE ? "Shine Runners" : "Balloon Battle";
}
const char *battle_kind_desc(BattleKind kind)
{
    return kind == BATTLE_SHINE
        ? "Collect Shines; lowest is out on the clock"
        : "Pop rivals' balloons (L2 inflates)";
}
void battle_standings(const BattleState *b, int order[MODE_KARTS])
{
    int i, j;
    for (i = 0; i < MODE_KARTS; i++) order[i] = i;
    for (i = 1; i < MODE_KARTS; i++) {
        int k = order[i];
        for (j = i - 1; j >= 0; j--) {
            int o = order[j], before;
            if (b->alive[k] != b->alive[o])
                before = b->alive[k] > b->alive[o];
            else if (b->kind == BATTLE_BALLOON &&
                     b->balloons[k] != b->balloons[o])
                before = b->balloons[k] > b->balloons[o];
            else if (b->score[k] != b->score[o])
                before = b->score[k] > b->score[o];
            else
                before = k < o;
            if (!before) break;
            order[j + 1] = o;
        }
        order[j + 1] = k;
    }
}
int battle_hud_text(const BattleState *b, int kart, char *buf, int cap)
{
    int order[MODE_KARTS];
    if (!b || !buf || cap <= 0 || kart < 0 || kart >= MODE_KARTS)
        return -1;
    battle_standings(b, order);
    if (b->kind == BATTLE_SHINE) {
        return snprintf(buf, (size_t)cap,
                        "SHINES %d  leader kart%d (%d)  elim %d:%02d%s",
                        b->score[kart], order[0] + 1,
                        b->score[order[0]],
                        b->shine_period_left / 3600,
                        (b->shine_period_left / 60) % 60,
                        b->alive[kart] ? "" : "  eliminated");
    }
    if (b->time_left_frames > 0)
        return snprintf(buf, (size_t)cap, "BALLOONS %d+%d  time %d:%02d%s",
                        b->balloons[kart], b->reserve[kart],
                        b->time_left_frames / 3600,
                        (b->time_left_frames / 60) % 60,
                        b->alive[kart] ? "" : "  eliminated");
    return snprintf(buf, (size_t)cap, "BALLOONS %d+%d%s",
                    b->balloons[kart], b->reserve[kart],
                    b->alive[kart] ? "" : "  eliminated");
}

/* ---- Mission ---- */
/* Tabela exata da ROM: {mr_id, kind, course_id, course_kind,
 * course_index, engine, character, kart, count_limit,
 * time_limit, time_score, score_weight, mirror, rival_char,
 * rival_kart} por nivel (7) x missao (9), na ordem do menu.
 * Fonte: missionTable.mtbl (Main2D.carc) + mission.mr
 * (Scene/Menu.carc) da ROM europeia do usuario; campos conforme
 * MissionFileRow/MissionSettings da decompilacao. */
typedef struct {
    s16 mr_id, kind, course_id, course_kind, course_index;
    s16 engine, character, kart, count_limit;
    s32 time_limit, time_score, score_weight;
    s16 mirror, rival_character, rival_kart;
} MissionRow;
static const MissionRow mission_rows[MODES_MISSION_LEVELS *
                                     MODES_MISSIONS_PER_LEVEL] = {
    {54,0,20,0,0,1,0,0,5,2100,2020,100,0,-1,-1}, /* L1-1 mr54 cross_course */
    {55,1,13,0,18,0,4,12,15,1800,1680,100,0,-1,-1}, /* L1-2 mr55 old_peach_agb */
    {12,3,22,0,1,0,6,18,10,2700,2700,100,0,-1,-1}, /* L1-3 mr12 bank_course */
    {82,3,31,0,2,0,5,15,5,2400,2300,100,0,-1,-1}, /* L1-4 mr82 beach_course */
    {81,0,44,1,0,1,2,6,6,1800,1700,100,0,-1,-1}, /* L1-5 mr81 mini_stage1 */
    {14,0,18,0,3,0,7,21,0,2700,2550,100,0,-1,-1}, /* L1-6 mr14 mansion_course */
    {6,1,11,0,17,0,1,3,20,2100,2050,100,0,-1,-1}, /* L1-7 mr06 old_momo_64 */
    {29,4,10,0,16,0,0,0,4,2700,2560,100,0,-1,-1}, /* L1-8 mr29 old_mario_sfc */
    {9,7,48,3,0,0,6,18,0,10800,4200,30,0,-1,-1}, /* L1-9 mr09 mr_stage1 */
    {26,3,28,0,5,0,5,15,10,3300,3620,100,0,-1,-1}, /* L2-1 mr26 town_course */
    {13,1,20,0,0,0,6,18,10,1800,1700,100,0,-1,-1}, /* L2-2 mr13 cross_course */
    {43,0,35,0,20,1,1,3,5,2700,2620,100,0,-1,-1}, /* L2-3 mr43 old_donut_sfc */
    {20,3,18,0,3,0,7,21,5,2100,1950,100,0,-1,-1}, /* L2-4 mr20 mansion_course */
    {11,1,31,0,2,0,4,12,20,1800,1750,100,0,-1,-1}, /* L2-5 mr11 beach_course */
    {41,3,27,0,4,0,5,15,5,3300,3000,100,0,-1,-1}, /* L2-6 mr41 desert_course */
    {34,0,14,0,19,1,2,6,10,3300,3250,100,0,-1,-1}, /* L2-7 mr34 old_luigi_gc */
    {38,4,9,0,23,1,4,12,6,3300,3100,100,0,-1,-1}, /* L2-8 mr38 old_baby_gc */
    {50,7,49,3,1,0,0,0,3,18000,8050,16,0,-1,-1}, /* L2-9 mr50 mr_stage2 */
    {75,3,33,0,6,1,5,15,5,3000,2850,100,0,-1,-1}, /* L3-1 mr75 pinball_course */
    {47,0,28,0,5,0,3,9,5,3000,2950,100,0,-1,-1}, /* L3-2 mr47 town_course */
    {25,1,14,0,19,0,7,21,15,1500,1400,100,0,-1,-1}, /* L3-3 mr25 old_luigi_gc */
    {85,6,22,0,1,0,4,12,0,7200,2800,100,0,6,18}, /* L3-4 mr85 bank_course */
    {76,0,43,1,5,0,6,18,8,2700,2030,100,0,-1,-1}, /* L3-5 mr76 mini_dokan_gc */
    {2,3,11,0,17,0,7,21,5,3900,3300,100,0,-1,-1}, /* L3-6 mr02 old_momo_64 */
    {62,4,24,0,7,1,1,3,10,4200,4100,100,0,-1,-1}, /* L3-7 mr62 ridge_course */
    {80,1,45,1,1,0,0,0,20,3900,4640,50,0,-1,-1}, /* L3-8 mr80 mini_stage2 */
    {21,6,9,0,23,0,2,6,0,18000,3800,100,0,-1,-1}, /* L3-9 mr21 old_baby_gc */
    {88,6,30,0,8,1,5,15,0,7200,4350,100,0,1,3}, /* L4-1 mr88 snow_course */
    {39,3,46,1,2,0,6,18,20,7200,7200,50,0,-1,-1}, /* L4-2 mr39 mini_stage3 */
    {3,6,24,0,7,2,0,0,0,7200,3550,100,0,-1,-1}, /* L4-3 mr03 ridge_course */
    {61,0,27,0,4,2,5,15,7,2700,2500,100,0,-1,-1}, /* L4-4 mr61 desert_course */
    {27,1,12,0,22,1,3,9,15,1800,1600,100,0,-1,-1}, /* L4-5 mr27 old_koopa_agb */
    {83,3,36,0,26,0,1,3,10,4200,3240,100,0,-1,-1}, /* L4-6 mr83 old_choco_64 */
    {70,0,33,0,6,1,2,6,10,2700,2500,100,0,-1,-1}, /* L4-7 mr70 pinball_course */
    {66,4,37,0,27,1,7,21,9,3600,3580,100,0,-1,-1}, /* L4-8 mr66 old_luigi_agb */
    {51,1,50,3,2,0,4,12,50,18000,11650,16,0,-1,-1}, /* L4-9 mr51 mr_stage3 */
    {4,6,26,0,13,1,4,12,0,7200,3600,100,0,-1,-1}, /* L5-1 mr04 garden_course */
    {28,1,16,0,21,0,1,3,15,1800,1700,100,0,-1,-1}, /* L5-2 mr28 old_frappe_64 */
    {48,3,15,0,28,1,2,6,5,2100,1850,100,0,-1,-1}, /* L5-3 mr48 old_noko_sfc */
    {37,0,12,0,22,1,3,9,10,3900,3700,100,0,-1,-1}, /* L5-4 mr37 old_koopa_agb */
    {53,2,38,0,24,1,0,0,0,3300,3180,100,0,-1,-1}, /* L5-5 mr53 old_kinoko_gc */
    {78,1,47,1,3,1,6,18,18,2700,2350,100,0,-1,-1}, /* L5-6 mr78 mini_stage4 */
    {35,0,30,0,8,1,2,6,8,2700,2600,100,0,-1,-1}, /* L5-7 mr35 snow_course */
    {91,6,25,0,10,1,7,21,0,7200,3640,100,0,0,0}, /* L5-8 mr91 mario_course */
    {17,7,49,3,1,0,5,15,3,18000,10750,12,0,-1,-1}, /* L5-9 mr17 mr_stage2 */
    {64,0,32,0,14,0,3,9,0,1800,1160,500,0,-1,-1}, /* L6-1 mr64 koopa_course */
    {8,3,19,0,11,0,5,15,15,3300,3200,100,0,-1,-1}, /* L6-2 mr08 airship_course */
    {15,1,39,0,29,1,6,18,30,2700,2500,100,0,-1,-1}, /* L6-3 mr15 old_choco_sfc */
    {79,3,42,1,4,1,0,0,10,7200,6400,50,0,-1,-1}, /* L6-4 mr79 mini_block_64 */
    {44,0,40,2,0,2,4,12,8,3000,2860,100,0,-1,-1}, /* L6-5 mr44 old_sky_agb */
    {40,4,1,0,30,1,6,18,14,3600,3830,100,0,-1,-1}, /* L6-6 mr40 old_yoshi_gc */
    {33,1,17,0,9,1,2,6,40,5400,5600,50,0,-1,-1}, /* L6-7 mr33 clock_course */
    {90,6,26,0,13,1,3,9,0,7200,3700,100,0,4,12}, /* L6-8 mr90 garden_course */
    {10,7,48,3,0,0,7,21,3,18000,8050,16,0,-1,-1}, /* L6-9 mr10 mr_stage1 */
    {60,4,29,0,15,2,4,12,6,3600,3850,100,0,-1,-1}, /* L7-1 mr60 rainbow_course */
    {89,6,32,0,14,2,0,0,0,7200,3750,100,0,3,9}, /* L7-2 mr89 koopa_course */
    {7,2,17,0,9,2,1,3,0,5400,5500,90,0,-1,-1}, /* L7-3 mr07 clock_course */
    {72,3,25,0,10,1,2,6,30,7200,7400,50,0,-1,-1}, /* L7-4 mr72 mario_course */
    {84,1,34,0,12,2,5,15,20,3300,3100,100,0,-1,-1}, /* L7-5 mr84 stadium_course */
    {77,0,44,1,0,0,0,0,8,660,777,500,0,-1,-1}, /* L7-6 mr77 mini_stage1 */
    {69,1,19,0,11,0,3,9,12,3000,3860,50,0,-1,-1}, /* L7-7 mr69 airship_course */
    {86,3,23,0,31,1,7,21,10,3900,3870,100,0,-1,-1}, /* L7-8 mr86 old_hyudoro_64 */
    {49,6,38,0,24,2,0,0,0,18000,7100,50,0,-1,-1}, /* L7-9 mr49 old_kinoko_gc */
};

static MissionObjective mission_objective_of(int kind, int index)
{
    if (index == MODES_MISSIONS_PER_LEVEL - 1 &&
        (kind == 6 || kind == 7))
        return MISSION_BOSS_RACE;
    switch (kind) {
    case 0:  return MISSION_PASS_GATES;
    case 1:  return MISSION_COLLECT_COINS;
    case 5:  return MISSION_COLLECT_COINS;
    case 3:  return MISSION_HIT_ENEMIES;
    case 7:  return MISSION_HIT_ENEMIES;
    case 4:  return MISSION_DRIFT_COUNT;
    case 6:  return MISSION_FINISH_POSITION;
    default: return MISSION_LAP_RACE;   /* 2 e 10 */
    }
}

int mission_def(int level, int index, MissionDef *out)
{
    const MissionRow *r;
    if (!out || level < 1 || level > MODES_MISSION_LEVELS ||
        index < 0 || index >= MODES_MISSIONS_PER_LEVEL) return -1;
    r = &mission_rows[(level - 1) * MODES_MISSIONS_PER_LEVEL + index];
    memset(out, 0, sizeof(*out));
    out->level = level;
    out->index = index;
    out->objective = mission_objective_of(r->kind, index);
    /* Fase 8 (correcao): o alvo e o count_limit da ROM tambem
     * no chefe kind 7 (acertar chefe): L2/L5/L6 = 3 hits, nao 1.
     * So kind 6 (vencer rival/chefe de corrida) forca posicao 1.
     * count_limit 0 vira 1 (GetMissionRunCountLimit). */
    out->count_limit_raw = r->count_limit;
    out->target = r->count_limit;
    if (r->kind == 6) out->target = 1;  /* chegar in 1o */
    if (out->target <= 0) out->target = 1;
    out->is_boss = index == MODES_MISSIONS_PER_LEVEL - 1;
    {
        static const int boss_kind_of_level[MODES_MISSION_LEVELS] =
            {501, 507, 503, 509, 504, 502, 508};
        out->boss_kind = out->is_boss ? boss_kind_of_level[level - 1] : 0;
    }
    out->time_limit_frames = (int)r->time_limit;
    out->track_id = r->course_kind == 0 ? r->course_index : 0;
    out->mr_id = r->mr_id;
    out->kind_orig = r->kind;
    out->course_kind = r->course_kind;
    out->course_index = r->course_index;
    out->course_id_orig = r->course_id;
    out->engine = r->engine;
    out->character = r->character;
    out->kart = r->kart;
    out->mirror = r->mirror;
    out->rival_character = r->rival_character;
    out->rival_kart = r->rival_kart;
    out->time_score_frames = (int)r->time_score;
    out->score_weight = (int)r->score_weight;
    return 0;
}
const char *mission_objective_name(MissionObjective o)
{
    switch (o) {
    case MISSION_COLLECT_COINS:   return "Collect coins";
    case MISSION_PASS_GATES:      return "Pass through gates";
    case MISSION_FINISH_POSITION: return "Finish in target position";
    case MISSION_HIT_ENEMIES:     return "Hit enemies";
    case MISSION_DRIFT_COUNT:     return "Drifts/mini-turbos";
    case MISSION_COLLECT_ITEMS:   return "Get item boxes";
    case MISSION_BOSS_RACE:       return "Boss: win the race";
    case MISSION_LAP_RACE:        return "Complete laps in time";
    default:                      return "?";
    }
}
int mission_init(MissionState *m, int level, int index)
{
    if (!m || mission_def(level, index, &m->def) != 0) return -1;
    m->count = 0;
    m->elapsed_frames = 0;
    m->status = MISSION_RUNNING;
    m->stars = 0; m->grade = 0; m->score = 0;
    m->item_hits_received = m->course_contacts = 0;
    m->mapobj_hits = m->respawns = 0;
    m->pending_count_up = m->pending_drop = 0;
    m->pending_boss_transfer = m->boss_count = 0;
    m->timer = m->timer_start = m->timer_max = 0;
    m->timer_count_up_add = m->timer_boss_transfer_add = 0;
    if (m->def.boss_kind == 509) {
        /* king_teresa.prm 0x1b8..0x1c4 (ROM europeia) */
        m->timer_start = 400; m->timer_max = 900;
        m->timer_count_up_add = 10;
        m->timer_boss_transfer_add = 270;
    }
    return 0;
}
static void mission_succeed(MissionState *m)
{
    F6MissionScoreInput in;
    m->status = MISSION_SUCCESS;
    /* Score/grade exatos (race_score.c + cup_records.c):
     * score >=70/90/100 = grade 5/6/7 = 1/2/3 estrelas;
     * 50..69 = A, 0..49 = B, <0 = C (piso, nunca D/E). */
    in.time_score_frames = m->def.time_score_frames;
    in.score_weight = m->def.score_weight;
    in.elapsed_frames = (int)m->elapsed_frames;
    in.item_hits_received = m->item_hits_received;
    in.course_contacts = m->course_contacts;
    in.mapobj_hits = m->mapobj_hits;
    in.respawns = m->respawns;
    m->score = f6_mission_score(&in);
    m->grade = f6_mission_grade(m->score);
    m->stars = f6_mission_grade_stars(m->grade);
}
MissionStatus mission_event(MissionState *m, int amount)
{
    if (!m || m->status != MISSION_RUNNING) return m ? m->status : MISSION_FAILED;
    if (m->def.objective == MISSION_FINISH_POSITION ||
        m->def.objective == MISSION_LAP_RACE ||
        (m->def.objective == MISSION_BOSS_RACE && m->def.kind_orig == 6))
        return m->status;               /* only closes no end of the race */
    if (amount < 0) amount = 0;
    m->count += amount;
    if (m->count > m->def.target) m->count = m->def.target;
    /* Kind 4 conta mas nao fecha: mini-turbos so valem se as
     * voltas tambem terminarem (mission_finish_race). */
    if (m->def.kind_orig != 4 && m->count >= m->def.target)
        mission_succeed(m);
    return m->status;
}

/* ---- countdown pending (mission_run_state.c, kinds 1/5) ---- */
static void mission_count_up_one(MissionState *m)
{
    /* AddMissionRunCount: cap = count limit; closes in the kinds
     * 0/1/3/5/7 to the atingir. */
    if (m->count >= m->def.target) return;
    m->count++;
    if (m->count >= m->def.target) mission_succeed(m);
}
static void mission_timer_bump(MissionState *m, int add)
{
    if (m->timer == 0) m->timer = m->timer_start;
    else {
        m->timer += add;
        if (m->timer > m->timer_max) m->timer = m->timer_max;
    }
}
void mission_pending_count_up(MissionState *m, int steps)
{
    int i;
    if (!m || m->status != MISSION_RUNNING) return;
    for (i = 0; i < steps; i++) {
        if (++m->pending_count_up > m->def.target) {
            m->pending_count_up = m->def.target;
            return;
        }
        mission_timer_bump(m, m->timer_count_up_add);
    }
}
void mission_pending_count_up_from_boss(MissionState *m, int steps)
{
    int i;
    if (!m || m->status != MISSION_RUNNING) return;
    if (steps > m->boss_count) steps = m->boss_count;
    for (i = 0; i < steps; i++) {
        m->boss_count--;
        if (++m->pending_count_up > m->def.target) {
            m->pending_count_up = m->def.target;
            return;
        }
        mission_timer_bump(m, m->timer_boss_transfer_add);
    }
}
void mission_pending_drop(MissionState *m, int amount)
{
    if (!m || m->status != MISSION_RUNNING) return;
    if (amount > m->count) amount = m->count;
    if (amount > 0) m->pending_drop += amount;
}
void mission_pending_boss_transfer(MissionState *m, int amount)
{
    if (!m || m->status != MISSION_RUNNING) return;
    if (amount > m->count) amount = m->count;
    if (amount > 0) m->pending_boss_transfer += amount;
}
void mission_pending_drop_on_kart_hit(MissionState *m)
{
    mission_pending_drop(m, 5);   /* AddMissionRunPendingDropOnKartHit */
}
MissionStatus mission_tick(MissionState *m)
{
    if (!m || m->status != MISSION_RUNNING) return m ? m->status : MISSION_FAILED;
    m->elapsed_frames++;
    /* UpdateMissionRunData: kinds 1/5, 1 passo quando
     * GetRaceUpdateFramesMod8() == 0 (aqui: elapsed % 8 == 0),
     * prioridade transfer > drop > count-up; timer zera ao
     * transferir/dropar e conta p/ baixo nos outros frames. */
    if ((m->def.kind_orig == 1 || m->def.kind_orig == 5) &&
        (m->elapsed_frames % 8) == 0) {
        if (m->pending_boss_transfer != 0) {
            m->pending_boss_transfer--;
            if (m->count != 0) { m->count--; m->boss_count++; }
            m->timer = 0;
        } else if (m->pending_drop != 0) {
            m->pending_drop--;
            if (m->count != 0) m->count--;
            m->timer = 0;
        } else if (m->pending_count_up != 0) {
            m->pending_count_up--;
            mission_count_up_one(m);
        }
    }
    if ((m->def.kind_orig == 1 || m->def.kind_orig == 5) &&
        m->timer != 0 && m->status == MISSION_RUNNING)
        m->timer--;
    /* Kinds de contagem que fecham ao atingir o alvo
     * (AddMissionRunCount: 0/1/3/5/7). O main atribui count
     * direto (portoes/caixas do mundo), sem mission_event:
     * sem esta checagem a missao so terminava no timeout como
     * FAILED mesmo com o objetivo cumprido. Kind 4 fica de
     * fora de proposito: mini-turbos so contam no fim das
     * voltas (mission_finish_race). */
    if (m->status == MISSION_RUNNING &&
        (m->def.kind_orig == 0 || m->def.kind_orig == 3 ||
         m->def.kind_orig == 7) &&
        m->count >= m->def.target)
        mission_succeed(m);
    /* Kind 6 (chegar em 1o) nao tem countdown no original
     * (race_score.c: mTimeCountsDown=FALSE): o limite da tabela
     * e referencia de score, nao falha por tempo. */
    if (m->status == MISSION_RUNNING &&
        m->def.kind_orig != 6 &&
        m->def.time_limit_frames > 0 &&
        m->elapsed_frames > (u32)m->def.time_limit_frames)
        m->status = MISSION_FAILED;
    return m->status;
}
MissionStatus mission_finish_race(MissionState *m, int position)
{
    if (!m || m->status != MISSION_RUNNING) return m ? m->status : MISSION_FAILED;
    if (m->def.objective == MISSION_FINISH_POSITION ||
        m->def.objective == MISSION_BOSS_RACE) {
        if (position >= 1 && position <= m->def.target) {
            m->count = m->def.target;
            mission_succeed(m);
        } else {
            m->status = MISSION_FAILED;
        }
    } else if (m->def.objective == MISSION_LAP_RACE) {
        m->count = m->def.target;       /* completou as laps no time */
        mission_succeed(m);
    } else if (m->count >= m->def.target) {
        /* Kind 4 (mini-turbos nas voltas) e contagem ja cumprida
         * quando a corrida acaba: antes ficava RUNNING p/ sempre
         * e o resultado saia com grade 0. */
        mission_succeed(m);
    } else {
        m->status = MISSION_FAILED;     /* race acabou without o target */
    }
    return m->status;
}
int mission_unlocked(const ModesProgress *p, int level, int index)
{
    /* Frente 25 (original): dentro da fase aberta as 8 missoes
     * sao livres em qualquer ordem; chefe apos as 8; fase
     * seguinte apos as 9; fase 7 so com >=1 estrela (slot>=4)
     * nas 54 missoes das fases 1-6. Antes era sequencial
     * missao-a-missao, que nao e' o original. Mesma regra em
     * menu_mission_unlocked (menu.c, sobre o MkdsSave). */
    int reached = 0;
    if (!p || level < 1 || level > MODES_MISSION_LEVELS ||
        index < 0 || index >= MODES_MISSIONS_PER_LEVEL) return 0;
    for (int lvl = 0; lvl < MODES_MISSION_LEVELS; lvl++) {
        int filled = 1, all_star = 1;
        for (int l = 0; l <= lvl && l < 6; l++)
            for (int m = 0; m < MODES_MISSIONS_PER_LEVEL; m++)
                if (p->mission_stars[l][m] < 4) all_star = 0;
        for (int m = 0; m < MODES_MISSIONS_PER_LEVEL; m++)
            if (!p->mission_stars[lvl][m]) filled = 0;
        if (!filled) continue;
        if (lvl == 5) {
            if (all_star) reached = 6;
        } else if (lvl < 6) {
            reached = lvl + 1;
        }
    }
    if (level - 1 > reached) return 0;
    if (index < 8) return 1;
    if (p->mission_stars[level-1][8]) return 1;
    for (int m = 0; m < 8; m++)
        if (!p->mission_stars[level-1][m]) return 0;
    return 1;
}
int modes_progress_apply_mission(ModesProgress *p, const MissionState *m)
{
    u8 *slot;
    if (!p || !m || m->status != MISSION_SUCCESS) return 0;
    slot = &p->mission_stars[m->def.level-1][m->def.index];
    /* slot guarda grade-1 (1..6 = C,B,A,1*,2*,3*): >0 =
     * completada (desbloqueio). Formato inalterado (fase 6). */
    if (f6_mission_save_slot(m->grade) > *slot) {
        *slot = (u8)f6_mission_save_slot(m->grade);
        return 1;
    }
    return 0;
}
