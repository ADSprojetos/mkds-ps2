/* fase6.c - ver include/fase6.h. Fontes: decompilacao mkds-main
 * (kart_ai.c, kart_ai_gap_limits.c, kart_ai_item_throw.c,
 * character_animation.c, item_star/thunder/kinoko_p_boost,
 * race_score.c, cup_records.c, select_race_rule_state.c,
 * key_recording.c) + ROM europeia do Rhuan (kartAIparam.bin,
 * ranktimeGP.rtt, rankpoint.rpt, data/Ghost/, mrNN_tool.nkm),
 * lidos em 2026-12-20. */
#include <string.h>
#include "fase6.h"

static s32 fx_mul(s32 a, s32 b) { return (s32)(((s64)a * b) >> 12); }
static u32 rng_next(u32 *rng)
{
    *rng = *rng * 1664525u + 1013904223u;
    return *rng >> 16;
}
static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* ---- duracoes ---- */
int f6_thunder_shrink_frames(int rank)
{
    static const int t[8] = {510, 450, 390, 330, 270, 210, 150, 90};
    if (rank < 1 || rank > 8) return 0;
    return t[rank - 1];
}

/* ---- IA: parameters ---- */
int f6_ai_param_index(int course_id, int engine, int is_gp, int difficulty)
{
    if (course_id < 1 || course_id > 40) return -1;
    if (engine < 0 || engine > 2) return -1;
    if (is_gp) return (course_id - 1) * 12 + engine;
    if (difficulty < 0 || difficulty > 2) return -1;
    return (course_id - 1) * 12 + (engine + 1) * 3 + difficulty;
}

s32 f6_ai_gap_limit(int kart_count, int table_index)
{
    static const s32 t1[1] = {0};
    static const s32 t2[2] = {0, 0x333};
    static const s32 t3[3] = {0, 0x1ec, 0x400};
    static const s32 t4[4] = {0, 0x19a, 0x385, 0x59a};
    static const s32 t5[5] = {0, 0x19a, 0x333, 0x4cd, 0x733};
    static const s32 t6[6] = {0, 0x19a, 0x333, 0x4cd, 0x733, 0x99a};
    static const s32 t7[7] = {0, 0x19a, 0x2b8, 0x400, 0x666, 0x8cd, 0xb33};
    static const s32 t8[8] = {0, 0x19a, 0x2b8, 0x400, 0x59a, 0x800,
                              0xa66, 0xccd};
    static const s32 *tabs[9] = {0, t1, t2, t3, t4, t5, t6, t7, t8};
    if (kart_count < 1 || kart_count > 8) return 0;
    if (table_index < 1 || table_index > kart_count) return 0;
    return tabs[kart_count][table_index - 1];
}

s32 f6_ai_speed_limit(const F6AiParam *par, s32 base_limit, s32 current,
                      int rank, int table_index, int kart_count,
                      s32 gap_progress, int single_cpu, int inked)
{
    s32 add, ceiling, limit, allowed;
    int reduced = 0;
    if (!par) return base_limit;
    add = par->speed_limit_addition;
    if (single_cpu) add /= 2;
    ceiling = base_limit + add;
    if (ceiling > 0xa000) ceiling = 0xa000;
    /* frente 24: original comeca em mBaseSpeedLimit e sobe
     * x0x10cd a cada 8f ate o teto, nao ja no teto. */
    limit = current > 0 ? current : base_limit;
    /* gap permitido escalado pela linha da pista (mGapTableScale
     * ja vem dividido por 0x3000 no carregamento original; o
     * conversor grava o valor efetivo, ver converter.py). */
    /* mTableIndexOrRank: nao-listed (indice>2) em rank>2 usa o
     * proprio rank como esperado - so listed/ponteiros freiam
     * por posicao (point_link_cursor.c). Gap indexado por rank. */
    {
        int expected = (table_index > 2 && rank > 2) ? rank
                                                     : table_index;
        allowed = fx_mul(f6_ai_gap_limit(kart_count, rank),
                         par->gap_table_scale);
        if (rank < expected) {
        /* best that o esperado p/ o index: freia x0,90 */
        limit = fx_mul(limit, 0xe66);
        reduced = 1;
    } else if (gap_progress > allowed) {
        /* adiantado other in progress: x0,97 */
        limit = fx_mul(limit, 0xf85);
        reduced = 1;
    } else if (gap_progress < -allowed) {
        /* atrasado: catch-up sum gap*0x3000 before do cap */
        s32 behind = -gap_progress - allowed;
        limit = ceiling + fx_mul(behind, 0x3000);
        if (limit > 0xa000) limit = 0xa000;
    } else if (gap_progress > 0 && rank > 1) {
        /* near other do of the front: x0,98 */
        limit = fx_mul(limit, 0xfae);
        reduced = 1;
    }
    }
    if (!reduced && limit < ceiling) {
        limit = fx_mul(limit, 0x10cd);      /* recuperacao x1,05 */
        if (limit > ceiling) limit = ceiling;
    }
    if (reduced && limit < par->speed_limit_floor)
        limit = par->speed_limit_floor;
    if (limit > 0xa000) limit = 0xa000;
    if (inked) limit = fx_mul(limit, 0xb33); /* blooper x0,70 */
    return limit;
}

/* AdvanceRaceKartAiSpeedLimit (point_link_cursor.c:1043-1059):
 * turnExcess = (deg - 0x5000) * 0x5b, teto 0x1000 (50 graus);
 * limite = (0x1000 - turnExcess * 0x668) * 0xa000. */
s32 f6_ai_turn_speed_limit(s32 turn_angle_deg_fx12)
{
    s32 excess, ratio;
    if (turn_angle_deg_fx12 <= 0x5000) return 0xa000;
    excess = fx_mul(turn_angle_deg_fx12 - 0x5000, 0x5b);
    if (excess > 0x1000) excess = 0x1000;
    ratio = 0x1000 - fx_mul(excess, 0x668);
    return fx_mul(ratio, 0xa000);
}

void f6_ai_assign_table_indices(const int is_cpu[8], const int is_listed[8],
                                const int *gp_points, int human,
                                int difficulty, u32 *rng, int out[8])
{
    int i, n = 0, listed[2] = {-1, -1}, nlisted = 0;
    int used[9];
    memset(used, 0, sizeof(used));
    for (i = 0; i < 8; i++) { out[i] = 0; if (is_cpu[i] || i == human) n++; }
    if (n < 1) n = 1;
    for (i = 0; i < 8 && nlisted < 2; i++)
        if (is_cpu[i] && is_listed[i]) listed[nlisted++] = i;
    if (nlisted > 0) { out[listed[0]] = 1; used[1] = 1; }
    if (nlisted > 1) { out[listed[1]] = 2; used[2] = 1; }
    if (gp_points && nlisted == 2 && human >= 0) {
        int best_cpu = -1;
        for (i = 0; i < 8; i++)
            if (is_cpu[i] && (best_cpu < 0 ||
                              gp_points[i] > gp_points[best_cpu]))
                best_cpu = i;
        if (best_cpu >= 0 && difficulty != F6_AI_EASY &&
            gp_points[human] - gp_points[best_cpu] >= 4) {
            out[listed[1]] = 1;             /* 2o listed also 1 */
            used[2] = 0;
        } else if (best_cpu >= 0 &&
                   gp_points[best_cpu] - gp_points[human] >= 5) {
            int lo = gp_points[listed[0]] <= gp_points[listed[1]]
                     ? listed[0] : listed[1];
            int hi = lo == listed[0] ? listed[1] : listed[0];
            out[lo] = 1; out[hi] = 2;
        }
    }
    /* humano/ghost: indices altos in order reversa */
    if (human >= 0 && human < 8 && !is_cpu[human]) {
        int idx = n;
        while (idx > 1 && used[idx]) idx--;
        out[human] = idx; used[idx] = 1;
    }
    /* other CPUs: remaining embaralhados */
    for (i = 0; i < 8; i++) {
        int free_idx[8], nf = 0, j;
        if (!is_cpu[i] || out[i]) continue;
        for (j = 1; j <= n; j++) if (!used[j]) free_idx[nf++] = j;
        if (!nf) { out[i] = n; continue; }
        j = free_idx[rng ? (int)(rng_next(rng) % (u32)nf) : 0];
        out[i] = j; used[j] = 1;
    }
}

int f6_ai_maybe_swap_table_index(int table_index[8], const int is_listed[8],
                                 const int rank[8], s32 scaled_progress)
{
    int i, one = -1, two = -1;
    if (scaled_progress < 0x28f) return 0;
    for (i = 0; i < 8; i++) {
        if (!is_listed[i]) continue;
        if (table_index[i] == 1) one = i;
        if (table_index[i] == 2) two = i;
    }
    if (one < 0 || two < 0) return 0;
    if (rank[one] >= 4 && rank[two] <= 3) {
        table_index[one] = 2; table_index[two] = 1;
        return 1;
    }
    return 0;
}

int f6_ai_drift_from_epoi(int epoi_value, int *dir_out, int *charge_roll)
{
    if (dir_out) *dir_out = 0;
    if (charge_roll) *charge_roll = 0;
    switch (epoi_value) {
    case 1: if (dir_out) *dir_out = 1;  if (charge_roll) *charge_roll = 1; return 1;
    case 2: if (dir_out) *dir_out = 1;  return 1;
    case 3: if (dir_out) *dir_out = -1; if (charge_roll) *charge_roll = 1; return 1;
    case 4: if (dir_out) *dir_out = -1; return 1;
    case 5: return -1;                      /* free */
    default: return 0;
    }
}
s32 f6_ai_drift_start_limit(int difficulty, int table_index)
{
    static const s32 t[3][9] = {
        {0xb33, 0x800, 0x59a, 0x333, 0x19a, 0, 0, 0, 0},
        {0x1000, 0xe66, 0xccd, 0xa66, 0x800, 0x4cd, 0x19a, 0, 0},
        {0x1000, 0x1000, 0xe66, 0xccd, 0xa66, 0x800, 0x666, 0x4cd, 0x333}
    };
    if (difficulty < 0 || difficulty > 2) return 0;
    return t[difficulty][clampi(table_index, 0, 8)];
}
s32 f6_ai_drift_charge_limit(int difficulty, int table_index)
{
    static const s32 t[3][9] = {
        {0, 0, 0, 0, 0, 0, 0, 0, 0},
        {0xb33, 0x666, 0x666, 0x666, 0x666, 0x666, 0x666, 0x666, 0x666},
        {0x1000, 0xccd, 0xccd, 0xccd, 0xccd, 0xccd, 0xccd, 0xccd, 0xccd}
    };
    if (difficulty < 0 || difficulty > 2) return 0;
    return t[difficulty][clampi(table_index, 0, 8)];
}
int f6_ai_drift_can_start(s32 speed, s32 base_limit, s32 lateral_dist,
                          s32 link_radius)
{
    if (base_limit <= 0) return 0;
    if (speed < fx_mul(base_limit, 0x99a)) return 0;   /* 0,60 */
    if (lateral_dist < 0) lateral_dist = -lateral_dist;
    return lateral_dist < link_radius;
}
int f6_ai_drift_should_abandon(s32 speed, s32 base_limit, int contact)
{
    if (contact) return 1;
    if (base_limit <= 0) return 1;
    return speed <= fx_mul(base_limit, 0x8cd);         /* 0,55 */
}
s32 f6_ai_side_offset_step(s32 ratio, s32 rand_fx,
                           int drifting, u32 race_frame)
{
    if (drifting) return 0;
    if (race_frame < F6_AI_SIDE_OFFSET_START_FRAME) return ratio;
    ratio += fx_mul(rand_fx, 0x267);                   /* step 0,15 */
    if (ratio > 0xb36) ratio = 0xb36;                  /* clamp 0,70 */
    if (ratio < -0xb36) ratio = -0xb36;
    return ratio;
}
s32 f6_ai_start_boost_limit(int difficulty, int table_index)
{
    static const s32 t[3][9] = {
        {0xb33, 0, 0, 0, 0, 0, 0, 0, 0},
        {0x1000, 0x1000, 0xe66, 0x800, 0x333, 0, 0, 0, 0},
        {0x1000, 0x1000, 0x1000, 0x1000, 0xccd, 0x99a, 0x4cd, 0, 0}
    };
    if (difficulty < 0 || difficulty > 2) return 0;
    return t[difficulty][clampi(table_index, 0, 8)];
}
int f6_ai_start_boost_level(int difficulty, int is_listed, u32 *rng)
{
    static const int lo[3] = {1, 2, 3};
    if (difficulty < 0 || difficulty > 2) return 0;
    if (is_listed) return lo[difficulty] + 2;
    return lo[difficulty] + (rng ? (int)(rng_next(rng) % 3) : 0);
}
s32 f6_ai_start_swing_limit(int difficulty, int table_index)
{
    static const s32 t[3][9] = {
        {0, 0, 0, 0, 0, 0x19a, 0x4cd, 0x99a, 0xb33},
        {0, 0, 0, 0, 0, 0, 0, 0x333, 0x4cd},
        {0, 0, 0, 0, 0, 0, 0, 0, 0}
    };
    if (difficulty < 0 || difficulty > 2) return 0;
    return t[difficulty][clampi(table_index, 0, 8)];
}

void f6_ai_recovery_init(F6Recovery *r)
{
    r->stage = F6_REC_NONE; r->stage_frames = 0; r->contact_timer = 0;
}
int f6_ai_recovery_step(F6Recovery *r, int contact, int moving, int is_battle)
{
    static const int limit[5] = {20, 120, 180, 180, 0};
    (void)moving; /* front 24: original not zera by andar */
    if (contact) r->contact_timer = 10;
    else if (r->contact_timer > 0) r->contact_timer--;
    /* AdvanceKartAiContactStages: sem contato por 10f o estagio
     * volta a NONE (antes so o reset por "moving" do race.c
     * mascarava o estagio avancando sozinho apos o contato). */
    if (r->contact_timer <= 0) {
        r->stage = F6_REC_NONE;
        r->stage_frames = 0;
        return r->stage;
    }
    r->stage_frames++;
    if (r->stage < F6_REC_RESPAWN &&
        r->stage_frames >= limit[r->stage]) {
        r->stage++;
        if (is_battle && r->stage == F6_REC_SLOW) r->stage++;
        r->stage_frames = 0;
    }
    return r->stage;
}

/* ---- IA: item ---- */
int f6_ai_item_class(int item_id)
{
    switch (item_id) {
    case 0: case 1: case 2: case 3: case 6: case 7:
        return F6_ITEM_THROWABLE;
    case 9: case 10: case 11: return F6_ITEM_TRIPLE;
    case 4: case 5: case 13: return F6_ITEM_MUSHROOM;
    case 8: case 12: case 14: case 15: case 16:
        return F6_ITEM_EFFECT;
    default: return F6_ITEM_OTHER;
    }
}
int f6_ai_item_hold_frames(int item_id, int difficulty, u32 *rng)
{
    int base = 0, span;
    /* Tabelas gRace{Easy,Normal,Hard}HeldItemEntries
     * (character_animation.c:53-106), base/span exatos por item:
     * arremessavel 0/0x34; cogumelo 0/0xa, x3 5/0xa, dourado
     * 0/0xa, estrela 0/0xa (sem +0xf no Easy); demais +0xf no
     * Easy. O timer original so decrementa no turno do kart
     * (AdvanceItemBitRequests: kartIndex == frame % 8), ou
     * seja 1 tick = 8 frames: retorna frames de corrida. */
    switch (item_id) {
    case 0: case 1: case 2: case 3: case 6:   /* casco/banana/fake/bomba */
        span = 52;
        if (difficulty == F6_AI_EASY) base = 15;
        break;
    case 4: case 12: case 13:                 /* cogumelo/estrela/dourado */
        span = 10;
        break;
    case 5:                                   /* mushroom x3 */
        base = 5; span = 10;
        break;
    default:                                  /* triplos/efeitos */
        span = 10;
        if (difficulty == F6_AI_EASY) base = 15;
        break;
    }
    return (base + (rng ? (int)(rng_next(rng) % (u32)span) : 0)) * 8;
}
int f6_ai_item_direction(int item_id, int rank, int kart_count,
                         int difficulty, int target_dir)
{
    if (difficulty == F6_AI_HARD && target_dir != 0)
        return target_dir > 0 ? 1 : -1;
    if (rank <= 1) return -1;
    if (rank >= kart_count) return 1;
    /* middle: cascos p/ front; banana/fake/bob-omb p/ back */
    if (item_id == 2 || item_id == 3 || item_id == 6 ||
        item_id == 10) return -1;
    return 1;
}
int f6_ai_hard_target(int self, const int rank[8], const s32 dist2[8],
                      const s32 dot_front[8], int kart_count)
{
    int i, ahead = -1, behind = -1;
    for (i = 0; i < kart_count && i < 8; i++) {
        if (i == self) continue;
        if (rank[i] == rank[self] - 1) ahead = i;
        if (rank[i] == rank[self] + 1) behind = i;
    }
    if (ahead >= 0 && dist2[ahead] < 0x15f90 &&
        dot_front[ahead] > 0xb33)
        return ahead;
    if (behind >= 0 && dist2[behind] < 0x15f90)
        return behind;
    return -1;
}

/* ---- note GP ---- */
int f6_gp_race_score(const F6GpRaceScoreInput *in)
{
    s64 score;
    if (!in || in->rank_time_frames <= 0) return 0;
    /* time remaining: round(1000*(rank-elapsed)/rank) */
    score = (s64)1000 * (in->rank_time_frames - in->elapsed_frames);
    score = (score + (score >= 0 ? in->rank_time_frames / 2
                                 : -in->rank_time_frames / 2)) /
            in->rank_time_frames;
    score += (s64)150 * in->first_place_frames / in->rank_time_frames;
    if (in->start_boost) score += 25;
    score += 2 * in->mini_turbos;
    score += 5 * in->item_hits_dealt;
    score -= in->surface_count / 3;
    score -= 20 * in->course_contacts;
    score -= 30 * in->mapobj_hits;
    score -= 70 * in->respawns;
    if (score > 9999) score = 9999;
    if (score < -9999) score = -9999;
    return (int)score;
}
int f6_gp_grade(int total_score, int total_points)
{
    int sb, pb, sum;
    sb = total_score >= 1000 ? 0 : total_score >= 700 ? 1 :
         total_score >= 400 ? 2 : total_score >= 200 ? 3 :
         total_score >= 0 ? 4 : 5;
    pb = total_points >= 40 ? 0 : total_points >= 36 ? 1 :
         total_points >= 30 ? 2 : total_points >= 20 ? 3 : 4;
    sum = sb + pb;
    if (sum > 7) sum = 7;
    return 7 - sum;
}
int f6_grade_stars(int grade)
{
    return grade >= 5 && grade <= 7 ? grade - 4 : 0;
}
const char *f6_grade_name(int grade)
{
    static const char *n[8] = {"E", "D", "C", "B", "A", "1*", "2*", "3*"};
    return grade >= 0 && grade <= 7 ? n[grade] : "?";
}

/* ---- desbloqueios ---- */
u32 f6_unlocked_cups(const u8 gold[4][8], int class_index)
{
    u32 mask = (1u << 0) | (1u << 1) | (1u << 4) | (1u << 5);
    const u8 *g;
    if (class_index < 0 || class_index > 3) return mask;
    g = gold[class_index];
    if (g[0] && g[1]) mask |= 1u << 2;             /* Star */
    if (g[2]) mask |= 1u << 3;                     /* Special */
    if (g[4] && g[5]) mask |= 1u << 6;             /* Leaf */
    if (g[6]) mask |= 1u << 7;                     /* Lightning */
    return mask;
}
int f6_mirror_unlocked(const u8 gold[4][8])
{
    return gold[2][3] && gold[2][7];               /* 150cc Spec+Light */
}
u32 f6_unlocked_secret_chars(const u8 gold[4][8])
{
    u32 m = 0;
    if (gold[0][7]) m |= 1u << 9;                  /* Daisy */
    if (gold[0][3]) m |= 1u << 8;                  /* Dry Bones */
    if (gold[1][7]) m |= 1u << 10;                 /* Waluigi */
    if (gold[3][3] || gold[3][7]) m |= 1u << 11;   /* R.O.B. */
    return m;
}
int f6_kart_appear_level(const u8 gold[4][8])
{
    int lvl = 1;
    if (gold[1][3]) lvl = 2;
    if (gold[2][3] || gold[2][7]) lvl = 3;
    if (gold[3][3] && gold[3][7]) lvl = 4;
    return lvl;
}
int f6_staff_roll_kind(const u8 gold[4][8], const u8 trophy[4][8],
                       int class_index, int finished_cup, int finished_rank)
{
    int other, c, k, all_gold = 1;
    if (finished_cup != 3 && finished_cup != 7) return 0;
    if (class_index < 0 || class_index > 3) return 0;
    other = finished_cup == 3 ? 7 : 3;
    if (!trophy[class_index][finished_cup] ||
        !trophy[class_index][other])
        return 0;
    for (c = 0; c < 4; c++)
        for (k = 0; k < 8; k++)
            if (!gold[c][k]) all_gold = 0;
    if (all_gold && finished_rank == 1) return 2;  /* true */
    return 1;                                      /* normal */
}

/* ---- VS ---- */
/* rankpoint.rpt lido da ROM europeia (MainRace.carc) na frente
 * 12: linhas do arquivo[1..19] = GP, VS 8..2, equipes deseq.
 * 8..2, equipes equil. 8..4. A tabela anterior desta funcao
 * (2 karts 10/6, 5 karts 10/8/5/3/1...) nao era a da ROM nem a
 * da Mario Wiki - corrigida. Mesma tabela em modes.c. */
static const u8 f6_rankpoint_rows[20][8] = {
    {10, 8, 6, 4, 3, 2, 1, 0},   /* GP */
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
    {15, 11, 8, 3, 1, 0, 0, 0},  /* teams equil. 5 */
    {15, 10, 6, 1, 0, 0, 0, 0}   /* teams equil. 4 (2x2) */
};
int f6_rank_points(int kart_count, int position)
{
    if (kart_count < 1 || kart_count > 8) return 0;
    if (position < 1 || position > kart_count) return 0;
    if (kart_count == 1) return 10;
    return f6_rankpoint_rows[1 + (8 - kart_count)][position - 1];
}
int f6_rank_points_teams(int kart_count, int position,
                         int team0_count, int team1_count)
{
    int balanced;
    if (kart_count < 2 || kart_count > 8) return 0;
    if (position < 1 || position > kart_count) return 0;
    balanced = kart_count > 3 && team0_count > 1 && team1_count > 1;
    if (balanced)
        return f6_rankpoint_rows[15 + (8 - kart_count)][position - 1];
    return f6_rankpoint_rows[8 + (8 - kart_count)][position - 1];
}
/* Chave original de classificacao (race_end.c SetKartCupRanks):
 * total*16 + humano*8 + (8 - posicao na ultima corrida). */
static int f6_standings_key(const F6VsState *vs, int kart)
{
    int total = vs->rules.rule == F6_VS_RULE_WIN ? vs->wins[kart]
                                                 : vs->points[kart];
    int pos = vs->last_position[kart];
    if (pos < 1 || pos > 8) pos = 9;
    return total * 16 + (kart == 0 ? 8 : 0) + (8 - pos);
}
int f6_vs_standings(const F6VsState *vs, int order[8])
{
    int active, i, j;
    if (!vs || !order) return 0;
    active = f6_vs_bot_count(vs) + 1;
    for (i = 0; i < 8; i++) order[i] = i;
    for (i = 1; i < 8; i++) {
        int k = order[i];
        for (j = i - 1; j >= 0; j--) {
            int o = order[j], before;
            if ((k < active) != (o < active))
                before = k < active;
            else if (k >= active)
                before = k < o;
            else {
                int kk = f6_standings_key(vs, k);
                int ko = f6_standings_key(vs, o);
                before = kk > ko || (kk == ko && k < o);
            }
            if (!before) break;
            order[j + 1] = o;
        }
        order[j + 1] = k;
    }
    return active;
}
int f6_vs_rules_valid(const F6VsRules *r)
{
    if (!r) return 0;
    if (!(r->cc == 50 || r->cc == 100 || r->cc == 150)) return 0;
    if (r->cpu < 0 || r->cpu > 3) return 0;
    if (r->track_list < 0 || r->track_list > 2) return 0;
    if (r->rule == F6_VS_RULE_WIN)
        { if (r->rule_count < 1 || r->rule_count > 10) return 0; }
    else if (r->rule == F6_VS_RULE_RACE)
        { if (r->rule_count < 1 || r->rule_count > 32) return 0; }
    else if (r->rule == F6_VS_RULE_FREE)
        { if (r->rule_count != 0) return 0; }
    else return 0;
    if (r->teams < 0 || r->teams > 2) return 0;
    if (r->start_track < 0 || r->start_track > 31) return 0;
    if (r->player_team < 0 || r->player_team > 1) return 0;
    return 1;
}
int f6_vs_init(F6VsState *vs, const F6VsRules *rules, u32 rng_seed)
{
    int i;
    if (!vs || !f6_vs_rules_valid(rules)) return -1;
    memset(vs, 0, sizeof(*vs));
    vs->rules = *rules;
    vs->rng = rng_seed ? rng_seed : 0x1234567u;
    vs->winner = -1;
    vs->current_track = rules->start_track;
    /* equipes 4x4: jogador na equipe escolhida (CHOOSE) ou 0,
     * bots em pares alternados (0,0,1,1,0,0,1,1) p/ fechar
     * 4x4 - a alternancia simples anterior dava 5x3, o que
     * tambem distorcia o total de pontos da equipe. */
    vs->team[0] = rules->teams == F6_VS_TEAMS_CHOOSE
                  ? rules->player_team : 0;
    for (i = 1; i < 8; i++)
        vs->team[i] = ((i >> 1) & 1) ? (vs->team[0] ^ 1)
                                     : vs->team[0];
    /* lista embaralhada de 33 posicoes (32 pistas + repeticao da
     * inicial, como o original) com Fisher-Yates do rng proprio;
     * o shuffle exato do DS usa o RNG do jogo (divergencia doc). */
    for (i = 0; i < 32; i++) vs->shuffled[i] = i;
    vs->shuffled[32] = rules->start_track;
    for (i = 32; i > 0; i--) {
        int j = (int)(rng_next(&vs->rng) % (u32)(i + 1));
        int t = vs->shuffled[i];
        vs->shuffled[i] = vs->shuffled[j]; vs->shuffled[j] = t;
    }
    if (rules->track_list == F6_VS_LIST_SHUFFLED)
        vs->current_track = vs->shuffled[0];
    return 0;
}
int f6_vs_bot_count(const F6VsState *vs)
{
    return vs->rules.cpu == F6_VS_CPU_NONE ? 0 : 7;
}
int f6_vs_is_teammate(const F6VsState *vs, int a, int b)
{
    if (!vs || vs->rules.teams == F6_VS_TEAMS_OFF) return 0;
    if (a < 0 || a > 7 || b < 0 || b > 7 || a == b) return 0;
    return vs->team[a] == vs->team[b];
}
int f6_vs_record_race(F6VsState *vs, const int finish_order[8])
{
    int pos, i, active, seen[8] = {0,0,0,0,0,0,0,0};
    if (!vs || vs->done || !finish_order) return -1;
    for (i = 0; i < 8; i++) {
        if (finish_order[i] < 0 || finish_order[i] > 7 ||
            seen[finish_order[i]]) return -1;
        seen[finish_order[i]] = 1;
    }
    active = f6_vs_bot_count(vs) + 1;
    {
        int team_count[2] = {0, 0};
        for (i = 0; i < active; i++) team_count[vs->team[i] & 1]++;
        for (pos = 1; pos <= 8; pos++) {
            int k = finish_order[pos - 1], pts;
            if (k >= active) continue;
            /* Equipes usam as linhas proprias do rankpoint.rpt
             * (equil. 4x4 vale 15/12/9/6/4/2/1/0, nao a do GP). */
            pts = vs->rules.teams != F6_VS_TEAMS_OFF
                      ? f6_rank_points_teams(active, pos,
                                             team_count[0],
                                             team_count[1])
                      : f6_rank_points(active, pos);
            vs->last_position[k] = pos;
            vs->last_points[k] = pts;
            vs->points[k] += pts;
            vs->team_points[vs->team[k]] += pts;
            if (pos == 1) {
                vs->wins[k]++;
                vs->team_wins[vs->team[k]]++;
            }
        }
    }
    vs->race_index++;
    /* end of series */
    if (vs->rules.rule == F6_VS_RULE_WIN) {
        if (vs->rules.teams != F6_VS_TEAMS_OFF) {
            for (i = 0; i < 2; i++)
                if (vs->team_wins[i] >= vs->rules.rule_count) {
                    vs->done = 1; vs->winner = i;
                }
        } else {
            /* Lider pela chave original entre quem atingiu a
             * contagem (jogador antes de CPU no empate). */
            int order[8];
            f6_vs_standings(vs, order);
            if (vs->wins[order[0]] >= vs->rules.rule_count) {
                vs->done = 1; vs->winner = order[0];
            }
        }
    } else if (vs->rules.rule == F6_VS_RULE_RACE &&
               vs->race_index >= vs->rules.rule_count) {
        vs->done = 1;
        if (vs->rules.teams != F6_VS_TEAMS_OFF) {
            if (vs->team_points[0] != vs->team_points[1])
                vs->winner =
                    vs->team_points[1] > vs->team_points[0] ? 1 : 0;
            else
                /* Empate de equipes: vence a equipe do vencedor
                 * da ultima corrida (SetCupWinningTeamFromRecords). */
                vs->winner = vs->team[finish_order[0]];
        } else {
            int order[8];
            f6_vs_standings(vs, order);
            vs->winner = order[0];
        }
    }
    if (vs->done) return 0;
    if (vs->rules.track_list == F6_VS_LIST_ORDERED)
        vs->current_track = (vs->current_track + 1) % 32;
    else if (vs->rules.track_list == F6_VS_LIST_SHUFFLED) {
        vs->shuffled_pos = (vs->shuffled_pos + 1) % 33;
        vs->current_track = vs->shuffled[vs->shuffled_pos];
    }
    /* SINGLE: mantem a track */
    return 0;
}

/* ---- missions ---- */
int f6_mission_score(const F6MissionScoreInput *in)
{
    s64 score;
    if (!in) return 0;
    score = (s64)in->score_weight *
            (in->time_score_frames - in->elapsed_frames) / 1000;
    score -= 5 * in->item_hits_received;
    score -= 5 * in->course_contacts;
    score -= 10 * in->mapobj_hits;
    score -= 20 * in->respawns;
    if (score > 9999) score = 9999;
    if (score < -9999) score = -9999;
    return (int)score;
}
int f6_mission_grade(int score)
{
    if (score >= 100) return 7;
    if (score >= 90) return 6;
    if (score >= 70) return 5;
    if (score >= 50) return 4;
    if (score >= 0) return 3;
    return 2;
}
const char *f6_mission_grade_label(int grade)
{
    /* GradeStrings[valor] das telas LVsel/MSsel (valor <=4) +
     * estrelas dos sprites (5/6/7). Ver fase6.h. */
    static const char *n[8] = {"E", "D", "C", "B", "A",
                               "1*", "2*", "3*"};
    return grade >= 0 && grade <= 7 ? n[grade] : NULL;
}
int f6_mission_grade_stars(int grade)
{
    return grade >= 5 && grade <= 7 ? grade - 4 : 0;
}
int f6_mission_save_slot(int grade)
{
    return grade >= 2 && grade <= 7 ? grade - 1 : 0;
}
int f6_mission_grade_from_save(int slot)
{
    return slot >= 1 && slot <= 6 ? slot + 1 : 0;
}
int f6_mission_level_grade(const u8 slots[9])
{
    /* GetMissionRunLVselMinRecordValue fiel, inclusive o
     * reset p/ 9 na missao sem nota (ver fase6.h). */
    int result = 8, i;
    if (!slots) return 0;
    for (i = 0; i < 9; i++) {
        int grade = f6_mission_grade_from_save(slots[i]);
        if (grade) {
            if (grade < result) result = grade;
        } else {
            result = 9;
        }
    }
    return result >= 2 && result <= 7 ? result : 0;
}

static u32 rd32(const u8 *b) {
    return (u32)b[0] | ((u32)b[1] << 8) | ((u32)b[2] << 16) |
           ((u32)b[3] << 24);
}
static s32 rds32(const u8 *b) { return (s32)rd32(b); }

int f6_mission_world_load(F6MissionWorld *w, const void *buf, u32 size)
{
    const u8 *b = (const u8 *)buf;
    u32 n, i;
    if (!w || !b || size < 32) return -1;
    if (memcmp(b, "MK2O", 4) != 0) return -1;
    n = rd32(b + 8);
    if (n > F6_MISSION_MAX_OBJECTS) return -1;
    if (32 + n * 48 > size) return -1;
    memset(w, 0, sizeof(*w));
    w->count = (int)n;
    /* Fase 9 MK2O v2: header[12]=n_grupos, header[16]=n_pontos;
     * apos os objetos: grupos 8B (start,count) + pontos 20B
     * (pos[3] fx32, value s32, percent s32). v1 = sem path. */
    if (rd32(b + 4) >= 2) {
        u32 ng = rd32(b + 12), np = rd32(b + 16);
        const u8 *g = b + 32 + n * 48;
        const u8 *pt = g + ng * 8;
        if (ng <= F6_MISSION_MAX_GROUPS &&
            np <= F6_MISSION_MAX_POINTS &&
            (u32)(pt - b) + np * 20 <= size) {
            u32 i2;
            w->groups = (int)ng; w->points_count = (int)np;
            for (i2 = 0; i2 < ng; i2++) {
                w->group_start[i2] = (int)rd32(g + i2 * 8);
                w->group_count[i2] = (int)rd32(g + i2 * 8 + 4);
            }
            for (i2 = 0; i2 < np; i2++) {
                const u8 *r = pt + i2 * 20; int j;
                for (j = 0; j < 3; j++)
                    w->points[i2].pos[j] = rds32(r + 4 * j);
                w->points[i2].value = rds32(r + 12);
                w->points[i2].percent = rds32(r + 16);
            }
            /* Fase 10 MK2O v3: trailer spawn KTPS 16B apos os
             * pontos (pos[3] fx32 modelo + yaw_deg fx32). */
            if (rd32(b + 4) >= 3 &&
                (u32)(pt - b) + np * 20 + 16 <= size) {
                const u8 *r = pt + np * 20; int j;
                for (j = 0; j < 3; j++)
                    w->spawn[j] = rds32(r + 4 * j);
                w->spawn_yaw_deg = rds32(r + 12);
                w->spawn_valid = 1;
            }
        }
    }
    for (i = 0; i < n; i++) {
        const u8 *r = b + 32 + i * 48;
        F6MissionObject *o = &w->objs[i];
        int j;
        for (j = 0; j < 3; j++) o->pos[j] = rds32(r + 4 * j);
        o->scale = rds32(r + 12);
        o->yaw_deg = rds32(r + 16);
        o->kind = (u16)(r[20] | (r[21] << 8));
        o->group = (s16)(r[22] | (r[23] << 8));
        for (j = 0; j < 8; j++)
            o->settings[j] = (s16)(r[24 + 2 * j] | (r[25 + 2 * j] << 8));
        if (o->kind == F6_MOBJ_COIN) w->coins_total++;
        else if (o->kind == F6_MOBJ_GATE) w->gates_total++;
        else if (o->kind == F6_MOBJ_MISSION_BOX) w->boxes_total++;
        else if (o->kind >= 501 && o->kind <= 512) w->bosses_total++;
    }
    return 0;
}
int f6_mission_world_touch(F6MissionWorld *w, const s32 pos[3], s32 radius)
{
    int i, ev = 0, gate_seen = 0;
    s64 r2 = (s64)radius * radius;
    if (!w || !pos) return 0;
    for (i = 0; i < w->count; i++) {
        F6MissionObject *o = &w->objs[i];
        s64 dx, dz;
        int is_gate = o->kind == F6_MOBJ_GATE;
        if (is_gate) gate_seen++;
        if (o->hit_cooldown > 0) o->hit_cooldown--;
        if (o->taken) continue;
        dx = (s64)(pos[0] - o->pos[0]);
        dz = (s64)(pos[2] - o->pos[2]);
        if (dx * dx + dz * dz > r2) continue;
        if (o->kind == F6_MOBJ_COIN) {
            o->taken = 1; w->coins_got++; ev |= F6_MEV_COIN;
        } else if (is_gate) {
            /* portoes numerados: only o next in the order account */
            if (gate_seen - 1 == w->next_gate) {
                o->taken = 1; w->gates_passed++; w->next_gate++;
                ev |= F6_MEV_GATE;
            }
        } else if (o->kind == F6_MOBJ_MISSION_BOX) {
            o->taken = 1; w->boxes_got++; ev |= F6_MEV_BOX;
        } else if (o->kind >= 501 && o->kind <= 509) {
            /* Fase 8: toque conta no maximo 1x/segundo por chefe
             * (antes contava todo frame e fechava a missao na
             * hora); HP/movimento de verdade e f6_boss_update. */
            if (o->hit_cooldown == 0) {
                o->hit_cooldown = 60;
                w->bosses_hit++; ev |= F6_MEV_BOSS;
            }
        } else if (o->kind == F6_MOBJ_STOP_SIGN) {
            ev |= F6_MEV_SIGN;
        }
    }
    return ev;
}

/* ---- chefes de missao (fase 8 + roteiros fase 9) ----
 * Numeros dos .prm da ROM europeia (assets missions/boss_*.prm,
 * campos em mission_run_map_object.h) e estados dos
 * bomb_king/hanachan/kuriking/iwante/king_teresa/donketu.c da
 * decompilacao mkds-main, lidos em 2026-12-20. Conversao:
 * velocidade/velocidade-Y/gravidade fx12 mundo >>4 = fx32
 * modelo/frame; raio em unidades de mundo *256 = fx32 modelo;
 * distancia fx12 mundo >>4 = fx32 modelo. Angulo/frame em
 * unidades de volta/65536: boss_steer gira no maximo
 * anglePerCall/frame (fase 10; a rampa anglePerCallIncrement
 * do original nao e' modelada -- teto aplicado desde o 1o
 * frame, documentado).
 * Fallbacks documentados (sem path/agua nos assets atuais):
 * path ausente -> patrulha home/kart; donketu sem agua ->
 * pousar apos lancamento conta. Com f6_boss_set_path/
 * set_environment os gatilhos sao os originais. */
static const F6BossDef boss_defs[] = {
    {501, 1, 8192, 106496, 4096, 16384, 364, 100, 30, 60,
     "missions/model_boss_donketu.mk2m", "boss_donketu.prm"},
    {502, 3, 8192, 163840, 4096, 22528, 546, 300, 30, 30,
     "missions/model_king_ice_donketu.mk2m", "king_ice_donketu.prm"},
    {503, 3, 4096, 61440, 34816, 34816, 364, 900, 60, 60,
     "missions/model_kuriking.mk2m", "kuriking.prm"},
    {504, 3, 8192, 163840, 4096, 3276, 364, 1500, 240, 120,
     "missions/model_bomb_king.mk2m", "bomb_king.prm"},
    {507, 3, 8192, 81920, 0, 24576, 364, 65, 10, 65,
     "missions/model_iwante_l.mk2m", "iwante_l.prm"},
    {508, 3, 8192, 63897, 20480, 20480, 109, 200, 60, 60,
     "missions/model_hanachan.mk2m", "hanachan.prm"},
    {509, 3, 8192, 163840, 31129, 32768, 1456, 45, 60, 60,
     "missions/model_king_teresa.mk2m", "king_teresa.prm"},
};
const F6BossDef *f6_boss_def(int kind)
{
    unsigned i;
    for (i = 0; i < sizeof(boss_defs) / sizeof(boss_defs[0]); i++)
        if (boss_defs[i].kind == kind) return &boss_defs[i];
    return NULL;
}
int f6_boss_kind_for_level(int level)
{
    static const int t[7] = {501, 507, 503, 509, 504, 502, 508};
    return (level >= 1 && level <= 7) ? t[level - 1] : 0;
}

static s64 isqrt64(s64 v)
{
    s64 r = 0, bit = (s64)1 << 62;
    if (v <= 0) return 0;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}
static void dir_norm(s32 out[2], s64 dx, s64 dz)
{
    s64 len = isqrt64(dx * dx + dz * dz);
    if (len == 0) { out[0] = 0; out[1] = 4096; return; }
    /* *4096, not <<12: shift of negativo e' UB (UBSan phase 19) */
    out[0] = (s32)((dx * 4096) / len);
    out[1] = (s32)((dz * 4096) / len);
}
static s64 dist2_xz(const s32 a[3], const s32 b[3])
{
    s64 dx = (s64)a[0] - b[0], dz = (s64)a[2] - b[2];
    return dx * dx + dz * dz;
}
/* radius world -> fx32 model */
static int within_world(const s32 a[3], const s32 b[3], int radius_world)
{
    s64 r = (s64)radius_world * 256;
    return dist2_xz(a, b) <= r * r;
}
static u32 boss_rand(F6BossState *b)
{
    b->rng = b->rng * 1664525u + 1013904223u;
    return b->rng >> 16;
}
static void boss_set_script(F6BossState *b, int script, int legacy)
{
    b->script = script;
    b->script_timer = 0;
    b->timer = 0;
    if (legacy >= 0) b->state = legacy;
}
/* sin/cos fx12 de angulo em volta/65536 (convencao DS:
 * dir=(sin,cos) em (x,z), FX_SinIdx/FX_CosIdx). Polinomio
 * fx12 no 1o quadrante; erro < 2/4096. */
static void boss_sincos(int angle, s32 *sn, s32 *cs)
{
    int a = angle & 0xffff, q = a >> 14, r = a & 0x3fff;
    s32 x = (s32)(((s64)r * 25736) >> 16);  /* rad fx12 */
    s32 x2 = fx_mul(x, x), x3 = fx_mul(x2, x);
    s32 x4 = fx_mul(x2, x2), x5 = fx_mul(x4, x);
    s32 x6 = fx_mul(x3, x3), x7 = fx_mul(x6, x);
    s32 x8 = fx_mul(x4, x4);
    s32 s = x - x3 / 6 + x5 / 120 - x7 / 5040;
    s32 c = 4096 - x2 / 2 + x4 / 24 - x6 / 720 + x8 / 40320;
    switch (q) {
    case 0: *sn = s;  *cs = c;  break;
    case 1: *sn = c;  *cs = -s; break;
    case 2: *sn = -s; *cs = -c; break;
    default: *sn = -c; *cs = s; break;
    }
}
/* Rotaciona dir fx12 (x=sin,z=cos) por angle volta/65536:
 * sin(a+d)=sin a cos d+cos a sin d;
 * cos(a+d)=cos a cos d-sin a sin d. */
static void boss_rotate(s32 dir[2], int angle)
{
    s32 sn, cs, x = dir[0], z = dir[1];
    boss_sincos(angle, &sn, &cs);
    dir[0] = fx_mul(x, cs) + fx_mul(z, sn);
    dir[1] = fx_mul(z, cs) - fx_mul(x, sn);
    dir_norm(dir, dir[0], dir[1]);
}
/* Gira dir p/ alvo no maximo angle volta/65536 por frame
 * (teto anglePerCall do .prm; fase 10 -- antes era blend
 * linear, que girava rapido demais perto do alvo e devagar
 * longe). Se o alvo esta dentro do passo, encaixa nele. */
static void boss_steer(F6BossState *b, const s32 target[3], int angle)
{
    s32 want[2], sn, cs, dot, cross;
    if (angle <= 0) return;
    if (angle > 32768) angle = 32768;
    if (target[0] == b->pos[0] && target[2] == b->pos[2]) return;
    dir_norm(want, (s64)target[0] - b->pos[0],
             (s64)target[2] - b->pos[2]);
    dot = fx_mul(b->dir[0], want[0]) + fx_mul(b->dir[1], want[1]);
    boss_sincos(angle, &sn, &cs);
    if (dot >= cs) {          /* difference <= step: encaixa */
        b->dir[0] = want[0];
        b->dir[1] = want[1];
        return;
    }
    /* sin(alvo-dir) = sin target cos dir - cos target sin dir */
    cross = fx_mul(want[0], b->dir[1]) - fx_mul(want[1], b->dir[0]);
    boss_rotate(b->dir, cross >= 0 ? angle : -angle);
}
/* Velocidade -> alvo com passo por frame (prm speedPerCall>>4;
 * passo 0 = instantaneo, como SetSpeedAndClearTarget). */
static void boss_speed_to(F6BossState *b, s32 target_fx32, s32 step)
{
    if (step <= 0) { b->speed = target_fx32; return; }
    if (b->speed < target_fx32) {
        b->speed += step;
        if (b->speed > target_fx32) b->speed = target_fx32;
    } else if (b->speed > target_fx32) {
        b->speed -= step;
        if (b->speed < target_fx32) b->speed = target_fx32;
    }
}
static void boss_move(F6BossState *b)
{
    b->pos[0] += (s32)(((s64)b->dir[0] * b->speed) >> 12) + b->vel[0];
    b->pos[1] += b->vel[1];
    b->pos[2] += (s32)(((s64)b->dir[1] * b->speed) >> 12) + b->vel[2];
}
/* Gravidade do head do .prm (fx12 world) -> fx32 modelo. */
static s32 boss_gravity(int kind)
{
    switch (kind) {
    case 507: return 2048 >> 4;
    case 508: return 4096 >> 4;
    case 509: return 0;
    default: return 1024 >> 4;
    }
}
static F6BossBomb *boss_spawn_bomb(F6BossState *b, const s32 pos[3],
                                   const s32 vel[3], int timer,
                                   int parked, int kind)
{
    int i;
    for (i = 0; i < F6_BOSS_MAX_BOMBS; i++) {
        if (!b->bombs[i].active) {
            F6BossBomb *bm = &b->bombs[i];
            bm->pos[0] = pos[0]; bm->pos[1] = pos[1]; bm->pos[2] = pos[2];
            bm->vel[0] = vel[0]; bm->vel[1] = vel[1]; bm->vel[2] = vel[2];
            bm->timer = timer; bm->parked = parked;
            bm->kind = kind; bm->active = 1;
            return bm;
        }
    }
    return NULL;
}
/* Anel de 3 bombas (ThrowItemBombsInRing): angulo aleatorio +
 * 0x5555 por bomba, raio/offsetY/timers do .prm; a 1a e bomba
 * normal (timer 600), as outras parked item-box (360). Sem
 * sin/cos: direcoes por rotacao de vetor (120 graus exatos via
 * cos=-1/2, sin=+-0xddb fx12). */
static int boss_throw_ring(F6BossState *b, s32 radius_fx12,
                           s32 offset_y_fx12, int timer,
                           int parked_timer, int center_parked_timer)
{
    static const s32 rot[3][2] = {{4096, 0}, {-2048, 3547},
                                  {-2048, -3547}};
    s32 base[2];
    int i, n = 0;
    dir_norm(base, (s32)boss_rand(b) - 32768,
             (s32)boss_rand(b) - 32768);
    for (i = 0; i < 3; i++) {
        s32 d[2], pos[3], vel[3] = {0, 0, 0};
        d[0] = (s32)(((s64)base[0] * rot[i][0] -
                      (s64)base[1] * rot[i][1]) >> 12);
        d[1] = (s32)(((s64)base[0] * rot[i][1] +
                      (s64)base[1] * rot[i][0]) >> 12);
        pos[0] = b->pos[0] + (s32)(((s64)(radius_fx12 >> 4) * d[0]) >> 12);
        pos[1] = b->pos[1] + (offset_y_fx12 >> 4);
        pos[2] = b->pos[2] + (s32)(((s64)(radius_fx12 >> 4) * d[1]) >> 12);
        if (boss_spawn_bomb(b, pos, vel, i == 0 ? timer : parked_timer,
                            i != 0, 0)) n++;
    }
    if (center_parked_timer > 0) {
        s32 vel[3] = {0, 0, 0};
        if (boss_spawn_bomb(b, b->pos, vel, center_parked_timer, 1, 0))
            n++;
    }
    return n;
}
/* Bombas vivas: gravidade de item (0x385 fx12 mundo no
 * AdvanceBouncingItem da decompilacao -> >>4), pouso no chao,
 * timer -> explosao. Explosao perto do kart = HIT_KART. */
static int boss_update_bombs(F6BossState *b, const s32 kart_pos[3])
{
    int i, ev = 0;
    for (i = 0; i < F6_BOSS_MAX_BOMBS; i++) {
        F6BossBomb *bm = &b->bombs[i];
        if (!bm->active) continue;
        bm->vel[1] -= 0x385 >> 4;
        bm->pos[0] += bm->vel[0];
        bm->pos[1] += bm->vel[1];
        bm->pos[2] += bm->vel[2];
        if (bm->pos[1] < b->ground_y) {
            bm->pos[1] = b->ground_y;
            bm->vel[0] = bm->vel[1] = bm->vel[2] = 0;
        }
        if (--bm->timer <= 0) {
            bm->active = 0;
            if (bm->kind == 0) {
                ev |= F6_BEV_BOMB_EXPLODED;
                b->explosion_pos[0] = bm->pos[0];
                b->explosion_pos[1] = bm->pos[1];
                b->explosion_pos[2] = bm->pos[2];
                /* raio de explosao exato da bomba (fase 10):
                 * 69,60 mundo (ver F6_BOMB_EXPLOSION_RADIUS
                 * em fase6.h); mesmo valor no items.c */
                if (dist2_xz(bm->pos, kart_pos) <=
                    (s64)F6_BOMB_EXPLOSION_RADIUS_FX32 *
                    F6_BOMB_EXPLOSION_RADIUS_FX32)
                    ev |= F6_BEV_HIT_KART;
            }
        }
    }
    return ev;
}

void f6_boss_init(F6BossState *b, int kind, const s32 pos[3],
                  s32 yaw_deg_fx32)
{
    int i;
    if (!b) return;
    memset(b, 0, sizeof(*b));
    b->kind = kind;
    for (i = 0; i < 3; i++) b->pos[i] = b->home[i] = pos ? pos[i] : 0;
    {
        s32 deg = (yaw_deg_fx32 >> 12) % 360;
        if (deg < 0) deg += 360;
        b->dir[0] = deg >= 45 && deg < 135 ? 4096 :
                    deg >= 225 && deg < 315 ? -4096 : 0;
        b->dir[1] = deg < 45 || deg >= 315 ? 4096 :
                    deg >= 135 && deg < 225 ? -4096 : 0;
        if (b->dir[0] && b->dir[1]) b->dir[0] = 0;
        if (!b->dir[0] && !b->dir[1]) b->dir[1] = 4096;
    }
    b->state = F6_BOSS_WAIT;
    b->script = F6_BSCRIPT_WAIT;
    b->scale_fx = 4096;
    b->alpha_fx = 31 * 4096;
    b->ground_y = b->home[1];
    b->water_y = b->home[1];
    b->balloons = 3;
    b->mission_timer = 400; /* king_teresa mTimerStart */
    b->rng = 0x2545f491u ^ (u32)kind;
    /* segments of the hanachan behind of the cabeca (distancias .prm) */
    {
        static const s32 seg_dist[4] = {55263, 84156, 77496, 81707};
        s32 prev[3];
        prev[0] = b->pos[0]; prev[1] = b->pos[1]; prev[2] = b->pos[2];
        for (i = 0; i < 4; i++) {
            b->seg_pos[i][0] = prev[0] -
                (s32)(((s64)(seg_dist[i] >> 4) * b->dir[0]) >> 12);
            b->seg_pos[i][1] = prev[1];
            b->seg_pos[i][2] = prev[2] -
                (s32)(((s64)(seg_dist[i] >> 4) * b->dir[1]) >> 12);
            b->seg_dir[i][0] = b->dir[0];
            b->seg_dir[i][1] = b->dir[1];
            prev[0] = b->seg_pos[i][0];
            prev[1] = b->seg_pos[i][1];
            prev[2] = b->seg_pos[i][2];
        }
    }
    /* maos do iwante: espelhadas in x in lap do home
     * (mr50: -15360/+15360 fx32) */
    for (i = 0; i < 2; i++) {
        b->hand_pos[i][0] = b->home[0] + (i ? 15360 : -15360);
        b->hand_pos[i][1] = b->home[1];
        b->hand_pos[i][2] = b->home[2];
        b->hand_dir[i][0] = b->dir[0];
        b->hand_dir[i][1] = b->dir[1];
    }
    if (kind == 509) b->script = F6_BSCRIPT_HIDDEN;
}
void f6_boss_set_path(F6BossState *b, const F6BossPathPoint *pts,
                      int count)
{
    int i;
    if (!b || !pts) return;
    if (count > F6_BOSS_MAX_PATH) count = F6_BOSS_MAX_PATH;
    for (i = 0; i < count; i++) b->path[i] = pts[i];
    b->path_count = count;
    b->path_idx = 0;
}
void f6_boss_set_environment(F6BossState *b, s32 ground_y,
                             s32 water_y, int has_water)
{
    if (!b) return;
    b->ground_y = ground_y;
    b->water_y = water_y;
    b->has_water = has_water;
}
void f6_boss_set_balloons(F6BossState *b, int balloons)
{
    if (b) b->balloons = balloons;
}
void f6_boss_set_mission_timer(F6BossState *b, int timer)
{
    if (b) b->mission_timer = timer;
}
/* Target of path current or NULL; advances when inside do raio. */
static const F6BossPathPoint *boss_path_target(F6BossState *b,
                                               int radius_world,
                                               int *reached_value)
{
    const F6BossPathPoint *p;
    if (reached_value) *reached_value = -1;
    if (b->path_count <= 0) return NULL;
    p = &b->path[b->path_idx % b->path_count];
    if (within_world(b->pos, p->pos, radius_world)) {
        if (reached_value) *reached_value = p->value;
        b->path_idx = (b->path_idx + 1) % b->path_count;
        p = &b->path[b->path_idx];
    }
    return p;
}

/* ---------- bomb king (504) ----------
 * Walk 240f p/ path point (speed 4096, angulo 400, raio 50) ->
 * random<3: !=0 anel de bombas (frame 141 da animacao; aqui
 * timer de script 141/4096*60 ~ 2f nao: frameIndex e frame da
 * animacao NSBCA a frameStep 4096 = 1/frame, logo 141 frames)
 * senao chase (3276/364, kartRadius 1500, 120f) -> stored bomb
 * (speed 20480, velY 20480, timer 120) quando kart no
 * kartPointRadius 1500. WalkToBomb preempta: bomba parada em
 * 160 -> busca a 10240/455, pega em 80, guarda e arremessa.
 * Hits>=2: jump cycle p/ path (8192/120f, wait 25, jump velY
 * 61440 30f, toEntry 16384 60f, anel+centro timers 180/300,
 * throw 240f, fall, land). Hit: bounce (push 49152, velY
 * 40960, bounceScale 3276) ate parar -> stopped. */
static int boss_bomb_update(F6BossState *b, const s32 kart_pos[3],
                            int hit_by_item)
{
    int ev = 0, reached;
    const F6BossPathPoint *p;
    if (hit_by_item && b->hit_cooldown == 0 &&
        b->script != F6_BSCRIPT_BOUNCE) {
        b->hits++;
        b->hit_cooldown = 60;
        ev |= F6_BEV_HIT_COUNTED;
        b->vel[0] = (s32)(((s64)(-b->dir[0]) * (49152 >> 4)) >> 12);
        b->vel[2] = (s32)(((s64)(-b->dir[1]) * (49152 >> 4)) >> 12);
        b->vel[1] = 40960 >> 4;
        b->speed = 0;
        if (b->hits >= 3) {
            boss_set_script(b, F6_BSCRIPT_DEFEATED, F6_BOSS_DEFEATED);
            return ev | F6_BEV_DEFEATED;
        }
        boss_set_script(b, F6_BSCRIPT_BOUNCE, F6_BOSS_HIT);
        return ev;
    }
    switch (b->script) {
    case F6_BSCRIPT_WAIT:
        if (b->script_timer >= 60)
            boss_set_script(b, b->hits >= 2 ? F6_BSCRIPT_JUMP :
                            F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_BOUNCE:
        b->vel[1] -= boss_gravity(504);
        boss_move(b);
        if (b->pos[1] <= b->ground_y) {
            b->pos[1] = b->ground_y;
            if (b->vel[1] < -(4096 >> 4)) {
                b->vel[1] = (s32)(((s64)(-b->vel[1]) * 3276) >> 12);
                b->vel[0] = (s32)(((s64)b->vel[0] * 3276) >> 12);
                b->vel[2] = (s32)(((s64)b->vel[2] * 3276) >> 12);
            } else {
                b->vel[0] = b->vel[1] = b->vel[2] = 0;
                boss_set_script(b, F6_BSCRIPT_STOPPED, F6_BOSS_HIT);
            }
        }
        break;
    case F6_BSCRIPT_STOPPED:
        if (b->script_timer >= 60)
            boss_set_script(b, b->hits >= 2 ? F6_BSCRIPT_JUMP :
                            F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_WALK: {
        int i, bomb_near = -1;
        for (i = 0; i < F6_BOSS_MAX_BOMBS; i++)
            if (b->bombs[i].active && b->bombs[i].kind == 0 &&
                b->bombs[i].vel[0] == 0 && b->bombs[i].vel[2] == 0 &&
                within_world(b->pos, b->bombs[i].pos, 160))
                bomb_near = i;
        if (bomb_near >= 0 && b->hits < 2) {
            b->throw_count = bomb_near;
            boss_set_script(b, F6_BSCRIPT_WALK_TO_BOMB, F6_BOSS_CHASE);
            break;
        }
        p = boss_path_target(b, 50, &reached);
        if (p) boss_steer(b, p->pos, 400);
        else if (b->script_timer > 0 && b->script_timer % 240 == 0) {
            b->dir[0] = -b->dir[0]; b->dir[1] = -b->dir[1];
        }
        boss_speed_to(b, 4096 >> 4, 0);
        boss_move(b);
        if (reached >= 0 || b->script_timer >= 240) {
            if ((boss_rand(b) % 3) != 0)
                boss_set_script(b, F6_BSCRIPT_THROW_RING, F6_BOSS_WALK);
            else if (within_world(b->pos, kart_pos, 1500))
                boss_set_script(b, F6_BSCRIPT_CHASE, F6_BOSS_CHASE);
            else
                boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        }
        break;
    }
    case F6_BSCRIPT_WALK_TO_BOMB: {
        F6BossBomb *bm = &b->bombs[b->throw_count % F6_BOSS_MAX_BOMBS];
        if (!bm->active) {
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
            break;
        }
        boss_steer(b, bm->pos, 455);
        boss_speed_to(b, 10240 >> 4, 0);
        boss_move(b);
        if (within_world(b->pos, bm->pos, 80)) {
            bm->active = 0; /* guardou */
            boss_set_script(b, F6_BSCRIPT_THROW_STORED, F6_BOSS_CHASE);
        } else if (b->script_timer >= 120)
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    }
    case F6_BSCRIPT_CHASE:
        boss_steer(b, kart_pos, 364);
        boss_speed_to(b, 3276 >> 4, 0);
        boss_move(b);
        if (within_world(b->pos, kart_pos, 1500))
            boss_set_script(b, F6_BSCRIPT_THROW_STORED, F6_BOSS_CHASE);
        else if (b->script_timer >= 120)
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_THROW_STORED:
        b->speed = 0;
        if (b->script_timer == 40) { /* mStoredBombThrowFrameIndex */
            s32 pos[3], vel[3];
            pos[0] = b->pos[0]; pos[1] = b->pos[1] + (32768 >> 4);
            pos[2] = b->pos[2];
            vel[0] = (s32)(((s64)b->dir[0] * (20480 >> 4)) >> 12);
            vel[1] = 20480 >> 4;
            vel[2] = (s32)(((s64)b->dir[1] * (20480 >> 4)) >> 12);
            if (boss_spawn_bomb(b, pos, vel, 120, 0, 0))
                ev |= F6_BEV_THREW_BOMBS;
        }
        if (b->script_timer >= 60)
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_THROW_RING:
        b->speed = 0;
        if (b->script_timer == 141) { /* mThrowBombsFrameIndex */
            if (boss_throw_ring(b, 614400, 409600, 600, 360, 0))
                ev |= F6_BEV_THREW_BOMBS;
        }
        if (b->script_timer >= 180)
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_JUMP:
        /* cycle: 0-119 corre p/ path, 120-144 wait, 145-174
         * sobe, 175-234 p/ entry, 235 anel+centro, 235-474
         * throw, depois cai e pousa */
        if (b->script_timer < 120) {
            p = boss_path_target(b, 50, &reached);
            if (p) boss_steer(b, p->pos, 364);
            boss_speed_to(b, 8192 >> 4, 8192 >> 4);
            boss_move(b);
        } else if (b->script_timer < 145) {
            b->speed = 0;
        } else if (b->script_timer == 145) {
            b->vel[1] = 61440 >> 4;
            boss_move(b);
        } else if (b->script_timer < 175) {
            boss_move(b);
        } else if (b->script_timer < 235) {
            p = boss_path_target(b, 50, &reached);
            if (p) boss_steer(b, p->pos, 364);
            boss_speed_to(b, 16384 >> 4, 16384 >> 4);
            b->vel[1] = 0;
            boss_move(b);
        } else if (b->script_timer == 235) {
            b->speed = 0;
            if (boss_throw_ring(b, 614400, 0, 180, 180, 300))
                ev |= F6_BEV_THREW_BOMBS;
        } else if (b->script_timer < 475) {
            b->speed = 0;
        } else {
            b->vel[1] -= boss_gravity(504);
            boss_move(b);
            if (b->pos[1] <= b->ground_y) {
                b->pos[1] = b->ground_y;
                b->vel[0] = b->vel[1] = b->vel[2] = 0;
                boss_set_script(b, F6_BSCRIPT_JUMP, F6_BOSS_WALK);
            }
        }
        break;
    default:
        boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    }
    return ev;
}

/* ---------- kuriking (503) ----------
 * Corrida por path: walk por contador (34816/38912/24576,
 * perCall 2048, angulo 364, frameCount 60, raio 100); value
 * >=200 cresce (scale +4096 a 204/frame, 120f, contador++,
 * colisao dobra/triplica), >=100 turnToRow 10f + jump
 * (velY 24576), >=1 faceKart 18f -> throw no frame 15:
 * value bombas em leque (angleStep 6371, raio 286720,
 * offsetY 8192, velY 16384, speed 0, timer 1020; 1/3 de
 * chance de 1 cogumelo timer 1140) -> turnToEntry 18f.
 * Kart em 900: kartInRange 30f a 27443. Sem path: fallback
 * walk60->face18->throw 3->turn18 (documentado). */
static int boss_kuriking_update(F6BossState *b, const s32 kart_pos[3])
{
    int ev = 0, reached;
    const F6BossPathPoint *p;
    static const s32 walk_speed[3] = {34816, 38912, 24576};
    switch (b->script) {
    case F6_BSCRIPT_WAIT:
        if (b->script_timer >= 60)
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_GROW:
        b->speed = 0;
        if (b->scale_fx < 4096 * (b->counter + 2))
            b->scale_fx += 204;
        if (b->script_timer >= 120) {
            b->counter++;
            if (b->counter > 2) b->counter = 2;
            b->scale_fx = 4096 * (b->counter + 1);
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        }
        break;
    case F6_BSCRIPT_FACE_KART:
        boss_steer(b, kart_pos, 1820);
        boss_speed_to(b, 14336 >> 4, 2048 >> 4);
        boss_move(b);
        if (b->script_timer >= 18)
            boss_set_script(b, F6_BSCRIPT_THROW_RING, F6_BOSS_CHASE);
        break;
    case F6_BSCRIPT_THROW_RING:
        boss_speed_to(b, 0, 2048 >> 4);
        boss_move(b);
        if (b->script_timer == 15) {
            int i, kinoko = -1, n = b->throw_count;
            if (n < 1) n = 1;
            if (n > 8) n = 8;
            if ((boss_rand(b) % 3) == 0)
                kinoko = (int)(boss_rand(b) % (u32)n);
            for (i = 0; i < n; i++) {
                /* leque exato (ThrowBombsAndKinoko, fase 10):
                 * angulo_i = mAngle + (i - n/2)*6371, pos =
                 * centro + 286720*(sin,cos)(angulo_i) fx12
                 * mundo; aqui rotaciona dir e usa raio >>4. */
                s32 pos[3], vel[3] = {0, 16384 >> 4, 0};
                s32 d[2] = {b->dir[0], b->dir[1]};
                boss_rotate(d, (i - n / 2) * 6371);
                pos[0] = b->pos[0] +
                    (s32)(((s64)(286720 >> 4) * d[0]) >> 12);
                pos[1] = b->pos[1] + (8192 >> 4);
                pos[2] = b->pos[2] +
                    (s32)(((s64)(286720 >> 4) * d[1]) >> 12);
                if (boss_spawn_bomb(b, pos, vel,
                                    i == kinoko ? 1140 : 1020, 0,
                                    i == kinoko ? 1 : 0))
                    ev |= F6_BEV_THREW_BOMBS;
            }
        }
        if (b->script_timer >= 30)
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_JUMP:
        if (b->script_timer == 10) b->vel[1] = 24576 >> 4;
        if (b->script_timer > 10) {
            b->vel[1] -= boss_gravity(503);
            boss_move(b);
            if (b->pos[1] <= b->ground_y && b->vel[1] < 0) {
                b->pos[1] = b->ground_y;
                b->vel[1] = 0;
                boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
            }
        }
        break;
    default: /* WALK */
        p = boss_path_target(b, 100, &reached);
        if (p) boss_steer(b, p->pos, 364);
        if (within_world(b->pos, kart_pos, 900) &&
            b->script_timer < 30) {
            /* kartInRange: accelerates p/ near do kart */
            boss_speed_to(b, 27443 >> 4, 4096 >> 4);
        } else {
            boss_speed_to(b, walk_speed[b->counter] >> 4, 2048 >> 4);
        }
        boss_move(b);
        if (reached >= 200 && b->counter < 2) {
            ev |= F6_BEV_GREW;
            boss_set_script(b, F6_BSCRIPT_GROW, F6_BOSS_WALK);
        } else if (reached >= 100) {
            boss_set_script(b, F6_BSCRIPT_JUMP, F6_BOSS_WALK);
        } else if (reached >= 1) {
            b->throw_count = reached;
            boss_set_script(b, F6_BSCRIPT_FACE_KART, F6_BOSS_CHASE);
        } else if (b->path_count <= 0 && b->script_timer >= 60) {
            b->throw_count = 3; /* fallback without path */
            boss_set_script(b, F6_BSCRIPT_FACE_KART, F6_BOSS_CHASE);
        }
        break;
    }
    if (within_world(b->pos, kart_pos,
                     (int)((61440 >> 4) * b->scale_fx / 4096 / 256)))
        ev |= F6_BEV_HIT_KART;
    return ev;
}

/* ---------- hanachan (508) ----------
 * Move 20480 perCall 2048 angulo 109 p/ path (raio 200);
 * velocidade * percent do entry e reducao por baloes
 * (<=1: -409, <=2: -163, fx12); kart em 300 (frente/tras)
 * cooldown 180 e -23 de percent. Segmentos atras do anterior
 * nas distancias do .prm, giro limitado 109 com delay
 * 6*indice*100/percent; value>=1 avanca contador (0,1,2,reset)
 * com atraso indice*15 nos segmentos. Sem path: corre reto. */
static int boss_hanachan_update(F6BossState *b, const s32 kart_pos[3],
                                int kart_boosted)
{
    int ev = 0, reached, i;
    const F6BossPathPoint *p;
    s32 percent = 4096;
    static const s32 seg_dist[4] = {55263, 84156, 77496, 81707};
    if (b->script == F6_BSCRIPT_WAIT) {
        if (b->script_timer >= 60)
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        else return 0;
    }
    p = boss_path_target(b, 200, &reached);
    if (p) {
        boss_steer(b, p->pos, 109);
        if (p->percent > 0) percent = p->percent;
    }
    if (b->balloons <= 1) percent = percent * (4096 - 409) / 4096;
    else if (b->balloons <= 2) percent = percent * (4096 - 163) / 4096;
    if (b->hit_cooldown == 0 && within_world(b->pos, kart_pos, 300)) {
        b->hit_cooldown = 180;
        percent -= 23;
    }
    if (reached >= 1) {
        b->counter++;
        if (b->counter >= 3) b->counter = 0;
        for (i = 0; i < 4; i++) b->seg_counter[i] = b->counter;
    }
    boss_speed_to(b, (s32)(((s64)(20480 >> 4) * percent) >> 12),
                  2048 >> 4);
    boss_move(b);
    /* segments */
    {
        s32 prev[3], prev_dir[2];
        prev[0] = b->pos[0]; prev[1] = b->pos[1]; prev[2] = b->pos[2];
        prev_dir[0] = b->dir[0]; prev_dir[1] = b->dir[1];
        for (i = 0; i < 4; i++) {
            s32 want[2];
            int delay = percent > 0 ? 6 * (i + 1) * 100 / (int)percent : 0;
            (void)delay; /* percent fx12 => delay 0 no original */
            dir_norm(want, prev_dir[0], prev_dir[1]);
            b->seg_dir[i][0] += (s32)(((s64)(want[0] - b->seg_dir[i][0]) *
                                       109 * 25736 / 65536) >> 12);
            b->seg_dir[i][1] += (s32)(((s64)(want[1] - b->seg_dir[i][1]) *
                                       109 * 25736 / 65536) >> 12);
            dir_norm(b->seg_dir[i], b->seg_dir[i][0], b->seg_dir[i][1]);
            b->seg_pos[i][0] = prev[0] -
                (s32)(((s64)(seg_dist[i] >> 4) * b->seg_dir[i][0]) >> 12);
            b->seg_pos[i][1] = prev[1];
            b->seg_pos[i][2] = prev[2] -
                (s32)(((s64)(seg_dist[i] >> 4) * b->seg_dir[i][1]) >> 12);
            prev[0] = b->seg_pos[i][0];
            prev[1] = b->seg_pos[i][1];
            prev[2] = b->seg_pos[i][2];
            prev_dir[0] = b->seg_dir[i][0];
            prev_dir[1] = b->seg_dir[i][1];
            if (within_world(b->seg_pos[i], kart_pos, 40))
                ev |= F6_BEV_HIT_KART;
        }
    }
    if (within_world(b->pos, kart_pos, 40)) ev |= F6_BEV_HIT_KART;
    (void)kart_boosted;
    return ev;
}

/* ---------- iwante (507) ----------
 * 2 maos. hits<2: approach (walk 6553, giro 2730) -> turn
 * 10f (velY 26624) -> moveToKart 24576 perCall 409 ate raio
 * 65 ou fallDelay 65 -> fall (gravidade 2048) -> land 120f
 * (slam) -> sideways 15f a 24576 -> stop 90f -> alterna mao.
 * hits==2: repeats=5 slams diretos (directFall velY 24576,
 * landAndStop 15f). Hit de item: knockback 32768/32768,
 * contador++, reacao. Mao ativa = hand_pos[active_hand];
 * pos/dir do chefe espelham a mao ativa p/ desenho legado. */
static int boss_iwante_update(F6BossState *b, const s32 kart_pos[3],
                              int hit_by_item)
{
    int ev = 0, h = b->active_hand;
    s32 *hp = b->hand_pos[h];
    if (hit_by_item && b->hit_cooldown == 0) {
        b->hits++;
        b->hit_cooldown = 60;
        ev |= F6_BEV_HIT_COUNTED;
        b->vel[0] = (s32)(((s64)(-b->dir[0]) * (32768 >> 4)) >> 12);
        b->vel[2] = (s32)(((s64)(-b->dir[1]) * (32768 >> 4)) >> 12);
        b->vel[1] = 32768 >> 4;
        if (b->hits >= 3) {
            boss_set_script(b, F6_BSCRIPT_DEFEATED, F6_BOSS_DEFEATED);
            return ev | F6_BEV_DEFEATED;
        }
        if (b->hits == 2) b->repeats = 5; /* mHandsRepeatCount */
        boss_set_script(b, F6_BSCRIPT_SLAM_MOVE, F6_BOSS_HIT);
        b->hand_phase = 0;
        return ev;
    }
    if (b->script == F6_BSCRIPT_WAIT) {
        if (b->script_timer >= 60) {
            boss_set_script(b, F6_BSCRIPT_SLAM_MOVE, F6_BOSS_CHASE);
            b->hand_phase = 0;
        } else return 0;
    }
    switch (b->hand_phase) {
    case 0: /* approach */
        boss_set_script(b, F6_BSCRIPT_SLAM_MOVE, F6_BOSS_CHASE);
        b->script_timer = 0;
        {
            s32 target[3];
            target[0] = kart_pos[0]; target[1] = hp[1];
            target[2] = kart_pos[2];
            /* hand moves p/ o kart mantendo offset lateral */
            dir_norm(b->hand_dir[h], (s64)target[0] - hp[0],
                     (s64)target[2] - hp[2]);
            hp[0] += (s32)(((s64)b->hand_dir[h][0] * (6553 >> 4)) >> 12);
            hp[2] += (s32)(((s64)b->hand_dir[h][1] * (6553 >> 4)) >> 12);
        }
        if (within_world(hp, kart_pos, 65) || b->timer > 600) {
            b->hand_phase = 1;
            b->timer = 0;
            b->vel[1] = 26624 >> 4;
        }
        break;
    case 1: /* turn/beforeMove 10f uploading */
        hp[1] += b->vel[1];
        if (++b->timer >= 10) { b->hand_phase = 2; b->timer = 0; }
        break;
    case 2: /* moveToKart */
        dir_norm(b->hand_dir[h], (s64)kart_pos[0] - hp[0],
                 (s64)kart_pos[2] - hp[2]);
        hp[0] += (s32)(((s64)b->hand_dir[h][0] * (24576 >> 4)) >> 12);
        hp[2] += (s32)(((s64)b->hand_dir[h][1] * (24576 >> 4)) >> 12);
        if (within_world(hp, kart_pos, 65) || ++b->timer >= 65) {
            b->hand_phase = 3;
            b->timer = 0;
            b->vel[1] = b->hits >= 2 ? -(24576 >> 4) : (4096 >> 4);
            boss_set_script(b, F6_BSCRIPT_SLAM_FALL, F6_BOSS_CHASE);
        }
        break;
    case 3: /* fall */
        b->vel[1] -= boss_gravity(507);
        hp[1] += b->vel[1];
        if (hp[1] <= b->ground_y) {
            hp[1] = b->ground_y;
            b->vel[1] = 0;
            b->hand_phase = 4;
            b->timer = 0;
            boss_set_script(b, F6_BSCRIPT_SLAM_LAND, F6_BOSS_CHASE);
            ev |= F6_BEV_SLAM;
            if (within_world(hp, kart_pos, 40)) ev |= F6_BEV_HIT_KART;
        }
        break;
    case 4: /* land 120f (15 if repeats) */
        if (++b->timer >= (b->hits >= 2 ? 15 : 120)) {
            b->hand_phase = 5;
            b->timer = 0;
        }
        break;
    default: /* sideways 15 + stop 90, alterna */
        hp[0] += (s32)(((s64)b->hand_dir[h][1] * (24576 >> 4)) >> 12);
        hp[2] -= (s32)(((s64)b->hand_dir[h][0] * (24576 >> 4)) >> 12);
        if (++b->timer >= 105) {
            b->timer = 0;
            b->hand_phase = 0;
            b->active_hand ^= 1;
            if (b->hits >= 2 && b->repeats > 0) b->repeats--;
            boss_set_script(b, F6_BSCRIPT_SLAM_MOVE, F6_BOSS_CHASE);
        }
        break;
    }
    b->pos[0] = b->hand_pos[b->active_hand][0];
    b->pos[1] = b->hand_pos[b->active_hand][1];
    b->pos[2] = b->hand_pos[b->active_hand][2];
    b->dir[0] = b->hand_dir[b->active_hand][0];
    b->dir[1] = b->hand_dir[b->active_hand][1];
    return ev;
}

/* ---------- king teresa (509) ----------
 * Alpha fx12 0..31*4096 com target/perCall do .prm por estado.
 * Timer da missao (modes): escondida ate timer<360, wait
 * (alpha target=(500-timer)/12 em fx12, speed 31129) ate
 * timer<=100 e kart perto -> approach (alpha 12, speed 32768
 * perCall 2048, ponto a 573440 atras do kart) -> forward
 * (alpha 31, speed 25395, ponto 1228800 a frente, raio 40)
 * -> turnToward 20f -> turnAway 40f; toque rouba 10.
 * Com moedas: moveToGroupEntry (alpha 31 perCall 819,
 * velocidades 15155/12288/8192 por estagio, raio 160) ->
 * kart perto/encarando (450) -> showCoins 150f (alpha 12,
 * mostradas min(12,moedas)) -> toque devolve 10 (park) ->
 * hide 20f -> show 30f. Hit de item: reacao 60f alpha 31
 * (sem contar HP: missao e de moedas, kind 5). */
static void boss_alpha_to(F6BossState *b, s32 target, s32 per_call)
{
    if (b->alpha_fx < target) {
        b->alpha_fx += per_call;
        if (b->alpha_fx > target) b->alpha_fx = target;
    } else if (b->alpha_fx > target) {
        b->alpha_fx -= per_call;
        if (b->alpha_fx < target) b->alpha_fx = target;
    }
}
static int boss_teresa_update(F6BossState *b, const s32 kart_pos[3],
                              int hit_by_item)
{
    int ev = 0, reached;
    const F6BossPathPoint *p;
    if (hit_by_item && b->hit_cooldown == 0 && b->coins_held > 0) {
        b->coins_held = 0;
        b->hit_cooldown = 60;
        ev |= F6_BEV_RETURNED_COINS;
        boss_set_script(b, F6_BSCRIPT_FACE_KART, F6_BOSS_HIT);
        return ev;
    }
    switch (b->script) {
    case F6_BSCRIPT_HIDDEN:
        boss_alpha_to(b, 0, 4096);
        b->speed = 0;
        if (b->mission_timer < 360 && b->coins_held == 0) {
            /* aparece behind do kart (approachKartDistance) */
            b->pos[0] = kart_pos[0] -
                (s32)(((s64)(573440 >> 4) * b->dir[0]) >> 12);
            b->pos[2] = kart_pos[2] -
                (s32)(((s64)(573440 >> 4) * b->dir[1]) >> 12);
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        } else if (b->script_timer >= 20 && b->coins_held > 0) {
            boss_set_script(b, F6_BSCRIPT_CHASE, F6_BOSS_CHASE);
        }
        break;
    case F6_BSCRIPT_WALK: /* waitToApproach */
        boss_alpha_to(b, (500 - b->mission_timer) * 4096 / 12, 819);
        boss_steer(b, kart_pos, 1456);
        boss_speed_to(b, 31129 >> 4, 0);
        boss_move(b);
        if (b->mission_timer <= 100 &&
            within_world(b->pos, kart_pos, 200))
            boss_set_script(b, F6_BSCRIPT_CHASE, F6_BOSS_CHASE);
        else if (b->mission_timer > 500)
            boss_set_script(b, F6_BSCRIPT_HIDDEN, F6_BOSS_WAIT);
        break;
    case F6_BSCRIPT_CHASE:
        if (b->coins_held > 0) {
            /* moveToGroupEntry by estagio (hits = estagio) */
            static const s32 stage_speed[3] = {15155, 12288, 8192};
            int stage = b->hits < 2 ? b->hits : 2;
            boss_alpha_to(b, 31 * 4096, 819);
            p = boss_path_target(b, 160, &reached);
            if (p) boss_steer(b, p->pos, 400);
            else boss_steer(b, b->home, 400);
            boss_speed_to(b, stage_speed[stage] >> 4, 2048 >> 4);
            boss_move(b);
            if (within_world(b->pos, kart_pos, 450) &&
                b->script_timer > 60)
                boss_set_script(b, F6_BSCRIPT_SHOW_COINS,
                                F6_BOSS_WALK);
        } else {
            boss_alpha_to(b, 12 * 4096, 4096);
            boss_steer(b, kart_pos, 1456);
            boss_speed_to(b, 32768 >> 4, 2048 >> 4);
            boss_move(b);
            if (within_world(b->pos, kart_pos, 50))
                boss_set_script(b, F6_BSCRIPT_FACE_KART, F6_BOSS_CHASE);
        }
        break;
    case F6_BSCRIPT_FACE_KART:
        if (b->coins_held == 0) {
            /* forward point + turn: rouba to the encostar */
            boss_alpha_to(b, 31 * 4096, 126976);
            boss_steer(b, kart_pos, 3640);
            boss_speed_to(b, 25395 >> 4, 2048 >> 4);
            boss_move(b);
            if (within_world(b->pos, kart_pos, 40)) {
                b->coins_held = 10;
                b->hit_cooldown = 60;
                ev |= F6_BEV_STOLE_COINS | F6_BEV_HIT_KART;
                boss_set_script(b, F6_BSCRIPT_CHASE, F6_BOSS_CHASE);
            } else if (b->script_timer >= 60) {
                boss_set_script(b, F6_BSCRIPT_HIDDEN, F6_BOSS_WAIT);
            }
        } else {
            boss_alpha_to(b, 31 * 4096, 819);
            b->speed = 0;
            if (b->script_timer >= 60)
                boss_set_script(b, F6_BSCRIPT_CHASE, F6_BOSS_CHASE);
        }
        break;
    case F6_BSCRIPT_SHOW_COINS:
        boss_alpha_to(b, 12 * 4096, 8192);
        b->speed = 0;
        /* afunda until sinkMinOffsetY (163840) a 409/frame */
        if (b->pos[1] > b->ground_y + (163840 >> 4))
            b->pos[1] -= 409 >> 4;
        if (within_world(b->pos, kart_pos, 40) &&
            b->hit_cooldown == 0) {
            int back = b->coins_held < 10 ? b->coins_held : 10;
            b->coins_held -= back;
            b->hit_cooldown = 60;
            ev |= F6_BEV_RETURNED_COINS;
            boss_set_script(b, F6_BSCRIPT_HIDDEN, F6_BOSS_WAIT);
        } else if (b->script_timer >= 150) {
            if (b->hits < 2) b->hits++; /* estagio following */
            boss_set_script(b, F6_BSCRIPT_HIDDEN, F6_BOSS_WAIT);
        }
        break;
    default:
        boss_set_script(b, F6_BSCRIPT_HIDDEN, F6_BOSS_WAIT);
        break;
    }
    return ev;
}

/* ---------- donketu / king ice (501/502) ----------
 * ChaseRunAtStart (16384/24576, 60f) -> chaseStop (desacelera
 * 24576/409) -> repeatJumps (3x velY 8192; ice 0) -> walk
 * (4096/364, raio 80/200, 30f) -> kart em 100/300: chaseKart
 * (0/8192, 364/546) -> chaseWait 30/45 -> chaseRun
 * (16384/22528, 60/30f) -> stop... Toque com boost lanca
 * (velY 20480/24576, posStep 32768/30720 p/ tras); sem boost
 * empurra p/ tras (horiz 0/8192, velY 0/8192). Contador SO
 * quando cai na agua descendo (below-zero): sink 180f
 * (desce 4096) -> waterWalk -> waterJump (velY 0/49152).
 * Ice com contador>=2 e kart com boost encarando em 180:
 * jumpWait 17f -> jump velY 20480. Sem agua configurada,
 * pousar apos lancamento conta (fallback). */
static int boss_donketu_update(F6BossState *b, const s32 kart_pos[3],
                               int kart_boosted)
{
    int ev = 0, ice = b->kind == 502, reached;
    const F6BossPathPoint *p;
    int touch = within_world(b->pos, kart_pos,
                             ice ? 40 : 26);
    if (touch && b->script != F6_BSCRIPT_LAUNCHED &&
        b->script != F6_BSCRIPT_WATER_SINK &&
        b->hit_cooldown == 0) {
        ev |= F6_BEV_HIT_KART;
        b->hit_cooldown = 60;
        if (kart_boosted) {
            b->vel[0] = (s32)(((s64)(-b->dir[0]) *
                               ((ice ? 30720 : 32768) >> 4)) >> 12);
            b->vel[2] = (s32)(((s64)(-b->dir[1]) *
                               ((ice ? 30720 : 32768) >> 4)) >> 12);
            b->vel[1] = (ice ? 24576 : 20480) >> 4;
            b->speed = 0;
            boss_set_script(b, F6_BSCRIPT_LAUNCHED, F6_BOSS_HIT);
            return ev;
        }
        if (ice) {
            b->vel[0] = (s32)(((s64)(-b->dir[0]) * (8192 >> 4)) >> 12);
            b->vel[2] = (s32)(((s64)(-b->dir[1]) * (8192 >> 4)) >> 12);
            b->vel[1] = 8192 >> 4;
            b->speed = 0;
            boss_set_script(b, F6_BSCRIPT_LAUNCHED, F6_BOSS_HIT);
            return ev;
        }
    }
    switch (b->script) {
    case F6_BSCRIPT_WAIT:
        if (b->script_timer >= 60)
            boss_set_script(b, F6_BSCRIPT_CHASE, F6_BOSS_CHASE);
        break;
    case F6_BSCRIPT_LAUNCHED:
        b->vel[1] -= boss_gravity(b->kind);
        boss_move(b);
        if (b->has_water && b->vel[1] <= 0 &&
            b->pos[1] <= b->water_y) {
            b->hits++;
            ev |= F6_BEV_HIT_COUNTED | F6_BEV_IN_WATER;
            if (b->hits >= (ice ? 3 : 1)) {
                boss_set_script(b, F6_BSCRIPT_DEFEATED,
                                F6_BOSS_DEFEATED);
                return ev | F6_BEV_DEFEATED;
            }
            boss_set_script(b, F6_BSCRIPT_WATER_SINK, F6_BOSS_HIT);
        } else if (b->pos[1] <= b->ground_y && b->vel[1] < 0 &&
                   (!b->has_water ||
                    within_world(b->pos, b->home, 40))) {
            /* com agua: so pousa na plataforma perto do home;
             * fora dela cai ate a agua (sem KCL aqui) */
            b->pos[1] = b->ground_y;
            b->vel[0] = b->vel[1] = b->vel[2] = 0;
            if (!b->has_water && kart_boosted) {
                /* fallback without water: pouso after boost account */
                b->hits++;
                ev |= F6_BEV_HIT_COUNTED | F6_BEV_IN_WATER;
                if (b->hits >= (ice ? 3 : 1)) {
                    boss_set_script(b, F6_BSCRIPT_DEFEATED,
                                    F6_BOSS_DEFEATED);
                    return ev | F6_BEV_DEFEATED;
                }
            }
            b->repeats = ice ? 0 : 3;
            boss_set_script(b, F6_BSCRIPT_REPEAT_JUMP, F6_BOSS_WALK);
        }
        break;
    case F6_BSCRIPT_REPEAT_JUMP:
        if (b->repeats > 0 && b->pos[1] <= b->ground_y &&
            b->vel[1] == 0) {
            b->vel[1] = 8192 >> 4;
            b->repeats--;
        }
        b->vel[1] -= boss_gravity(b->kind);
        boss_move(b);
        if (b->pos[1] <= b->ground_y && b->vel[1] < 0) {
            b->pos[1] = b->ground_y;
            b->vel[1] = 0;
            if (b->repeats <= 0)
                boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        }
        break;
    case F6_BSCRIPT_WATER_SINK:
        b->pos[1] -= 4096 >> 4;
        if (b->script_timer >= 180)
            boss_set_script(b, F6_BSCRIPT_WATER_WALK, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_WATER_WALK:
        boss_steer(b, b->home, 364);
        boss_speed_to(b, ice ? 0 : 0, 0);
        boss_move(b);
        if (b->script_timer >= (ice ? 5 : 30))
            boss_set_script(b, F6_BSCRIPT_WATER_JUMP, F6_BOSS_WALK);
        break;
    case F6_BSCRIPT_WATER_JUMP:
        if (b->script_timer == 0) b->vel[1] = (ice ? 49152 : 0) >> 4;
        b->vel[1] -= boss_gravity(b->kind);
        boss_steer(b, b->home, 364);
        boss_speed_to(b, (ice ? 24576 : 0) >> 4, 0);
        boss_move(b);
        if (b->pos[1] >= b->ground_y && b->vel[1] < 0) {
            b->pos[1] = b->ground_y;
            b->vel[1] = 0;
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        } else if (b->script_timer > 300) {
            b->pos[1] = b->ground_y;
            boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
        }
        break;
    case F6_BSCRIPT_JUMP: /* ice: jumpWait 17 + jump */
        if (b->script_timer == 17) b->vel[1] = 20480 >> 4;
        if (b->script_timer > 17) {
            b->vel[1] -= boss_gravity(b->kind);
            boss_move(b);
            if (b->pos[1] <= b->ground_y && b->vel[1] < 0) {
                b->pos[1] = b->ground_y;
                b->vel[1] = 0;
                boss_set_script(b, F6_BSCRIPT_WALK, F6_BOSS_WALK);
            }
        }
        break;
    case F6_BSCRIPT_CHASE:
        /* chaseRun 60/30f reto, after walk/chaseKart */
        boss_speed_to(b, (ice ? 22528 : 16384) >> 4, 4096 >> 4);
        boss_move(b);
        if (b->script_timer >= (ice ? 30 : 60)) {
            b->repeats = ice ? 0 : 3;
            boss_set_script(b, F6_BSCRIPT_REPEAT_JUMP, F6_BOSS_WALK);
        }
        break;
    default: /* WALK */
        if (ice && b->hits >= 2 && kart_boosted &&
            within_world(b->pos, kart_pos, 180)) {
            boss_set_script(b, F6_BSCRIPT_JUMP, F6_BOSS_WALK);
            break;
        }
        if (within_world(b->pos, kart_pos, ice ? 300 : 100)) {
            boss_steer(b, kart_pos, ice ? 546 : 364);
            boss_speed_to(b, (ice ? 8192 : 4096) >> 4, 0);
            boss_move(b);
            if (b->script_timer >= (ice ? 45 : 30))
                boss_set_script(b, F6_BSCRIPT_CHASE, F6_BOSS_CHASE);
        } else {
            p = boss_path_target(b, ice ? 200 : 80, &reached);
            if (p) boss_steer(b, p->pos, 364);
            else if (b->script_timer > 0 &&
                     b->script_timer % 30 == 0) {
                b->dir[0] = -b->dir[0];
                b->dir[1] = -b->dir[1];
            }
            boss_speed_to(b, 4096 >> 4, 0);
            boss_move(b);
        }
        break;
    }
    return ev;
}

int f6_boss_update(F6BossState *b, const s32 kart_pos[3],
                   int kart_boosted, int hit_by_item)
{
    const F6BossDef *def;
    int ev = 0;
    if (!b || !kart_pos) return 0;
    def = f6_boss_def(b->kind);
    if (!def || b->state == F6_BOSS_DEFEATED) return 0;
    b->frame++;
    b->script_timer++;
    if (b->hit_cooldown > 0) b->hit_cooldown--;
    ev |= boss_update_bombs(b, kart_pos);
    switch (b->kind) {
    case 504: ev |= boss_bomb_update(b, kart_pos, hit_by_item); break;
    case 503: ev |= boss_kuriking_update(b, kart_pos); break;
    case 508: ev |= boss_hanachan_update(b, kart_pos, kart_boosted);
        break;
    case 507: ev |= boss_iwante_update(b, kart_pos, hit_by_item);
        break;
    case 509: ev |= boss_teresa_update(b, kart_pos, hit_by_item);
        break;
    case 501: case 502:
        ev |= boss_donketu_update(b, kart_pos, kart_boosted);
        break;
    default: break;
    }
    /* toque generic (empurra kart) outside of the scripts proprios */
    if (b->kind != 501 && b->kind != 502 && b->kind != 509 &&
        b->kind != 507 && b->hit_cooldown == 0 &&
        within_world(b->pos, kart_pos, 26))
        ev |= F6_BEV_HIT_KART;
    return ev;
}


/* ---- staff ghosts ---- */
int f6_staff_ghost_parse(const void *buf, u32 size, F6StaffGhostInfo *out)
{
    const u8 *b = (const u8 *)buf;
    u32 w1, w2, i;
    if (!b || !out || size < 0x234) return -1;
    if (memcmp(b, "NKDG", 4) != 0) return -1;
    memset(out, 0, sizeof(*out));
    w1 = rd32(b + 4); w2 = rd32(b + 8);
    out->character = w1 & 0xf;
    out->kart = (w1 >> 4) & 0x3f;
    out->course_id = (w1 >> 10) & 0x3f;
    out->year = (w1 >> 16) & 0x7f;
    out->month = (w1 >> 23) & 0xf;
    out->day = (w1 >> 27) & 0x1f;
    out->filled = w2 & 1;
    out->has_emblem = (w2 >> 1) & 1;
    out->region = (w2 >> 2) & 0x3f;
    out->minute = (w2 >> 8) & 0x7f;
    out->second = (w2 >> 15) & 0x7f;
    out->millisecond = (w2 >> 22) & 0x3ff;
    out->total_ms = (out->minute * 60 + out->second) * 1000 +
                    out->millisecond;
    for (i = 0; i < 5; i++) {
        const u8 *p = b + 0x20 + i * 3;
        u32 v = ((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2];
        out->lap_ms[i] = (int)(((v >> 17) & 0x7f) * 60000 +
                               ((v >> 10) & 0x7f) * 1000 + (v & 0x3ff));
    }
    out->pair_bytes = rd32(b + 0x230);
    if (out->pair_bytes > 0xdc8 || 0x234 + out->pair_bytes > size)
        return -1;
    out->total_frames = 0;
    for (i = 0; i + 1 < out->pair_bytes; i += 2)
        out->total_frames += b[0x234 + i + 1];
    return 0;
}
int f6_staff_ghost_keys_at(const void *buf, u32 size, u32 frame)
{
    const u8 *b = (const u8 *)buf;
    u32 pair_bytes, i, acc = 0;
    if (!b || size < 0x234 || memcmp(b, "NKDG", 4) != 0) return -1;
    pair_bytes = rd32(b + 0x230);
    if (pair_bytes > 0xdc8 || 0x234 + pair_bytes > size) return -1;
    for (i = 0; i + 1 < pair_bytes; i += 2) {
        u32 rep = b[0x234 + i + 1];
        if (frame < acc + rep) return b[0x234 + i];
        acc += rep;
    }
    return -1;
}
int f6_staff_ghost_unlocked(int total_ms, int staff_time_ms)
{
    return staff_time_ms > 0 && total_ms > 0 && total_ms < staff_time_ms;
}

/* ---- cerimonia/intro/creditos ---- */
s32 f6_award_char_y_offset(int character, int strip)
{
    static const s32 t[13][2] = {
        {0x7000, 0}, {0xa000, 0x333}, {0x7000, -819}, {0xd000, 0},
        {0x5800, 0x4cd}, {0x8000, 0x333}, {0x7000, -1843},
        {0x6800, -2458}, {0x6800, 0}, {0x5b33, -410}, {0x5ccd, -819},
        {0xa000, 0}, {0x7000, 0}
    };
    if (character < 0 || character > 12) return 0;
    return t[character][strip ? 1 : 0];
}
s32 f6_award_kart_y_offset(int kart_index)
{
    static const s32 t[37] = {
        0x11f, 0x30a, 0x19a, 0x11f, 0x19a, 0x19a, 0x11f, 0x30a,
        0x214, 0x11f, 0x30a, 0x266, 0x11f, 0x2cd, 0x214, 0x11f,
        0x1ec, 0x333, 0x11f, 0x2b8, 0x148, 0x11f, 0x11f, 0x19a,
        0x11f, 0x1ec, 0x51f, 0x11f, 0x214, 0x214, 0x11f, 0x1ec,
        0x2e1, 0x11f, 0x148, 0x7ae, 0x11f
    };
    if (kart_index < 0 || kart_index > 36) return 0;
    return t[kart_index];
}
const char *f6_award_trophy_model(int cup, int trophy)
{
    static const char *base[8] = {"T_kino", "T_flow", "T_star", "T_spec",
                                  "T_kora", "T_bana", "T_kono", "T_thun"};
    static char buf[16];
    const char *suf = trophy == 3 ? "_a" : trophy == 2 ? "_b" : "_c";
    if (cup < 0 || cup > 7) return "";
    strcpy(buf, base[cup]);
    strcat(buf, suf);
    return buf;
}
int f6_award_phase(u32 frame)
{
    if (frame < F6_AWARD_ENTER_FRAMES) return F6_SCENE_AWARD_ENTER;
    if (frame < F6_AWARD_ENTER_FRAMES + F6_AWARD_TROPHY_FRAMES)
        return F6_SCENE_AWARD_TROPHY;
    if (frame < F6_AWARD_TOTAL_FRAMES) return F6_SCENE_AWARD_PHOTO;
    return F6_SCENE_DONE;
}

/* ---- camera Award (fase 8): MK2C do conversor ----
 * Header 32B: magic MK2C, ver, n_entries, n_points, n_groups.
 * Entry 76B = CAME cru convertido: pos/look fx32 modelo,
 * fovs s16, kind/group/curve/blend/frames/next/chain/shake.
 * Grupo 8B: start,count. Ponto 12B: pos fx32 modelo. */
int f6_award_cam_load(F6AwardCam *c, const void *buf, u32 size)
{
    const u8 *b = (const u8 *)buf;
    u32 ne, np, ng, i;
    if (!c || !b || size < 32 || memcmp(b, "MK2C", 4) != 0) return -1;
    ne = rd32(b + 8); np = rd32(b + 12); ng = rd32(b + 16);
    if (ne > F6_AWARD_CAM_MAX_ENTRIES ||
        np > F6_AWARD_CAM_MAX_POINTS || ng > F6_AWARD_CAM_MAX_GROUPS)
        return -1;
    if (32 + ne * 76 + ng * 8 + np * 12 > size) return -1;
    memset(c, 0, sizeof(*c));
    c->entry_count = (int)ne;
    c->point_count = (int)np;
    c->groups = (int)ng;
    for (i = 0; i < ne; i++) {
        const u8 *r = b + 32 + i * 76;
        F6AwardCamEntry *e = &c->entries[i];
        int j;
        for (j = 0; j < 3; j++) {
            e->pos[j] = rds32(r + 4 * j);
            e->look_start[j] = rds32(r + 24 + 4 * j);
            e->look_end[j] = rds32(r + 36 + 4 * j);
        }
        e->fov_first = (s16)(r[50] | (r[51] << 8));
        e->fov_second = (s16)(r[52] | (r[53] << 8));
        e->fov_first_end = (s16)(r[56] | (r[57] << 8));
        e->fov_second_end = (s16)(r[58] | (r[59] << 8));
        e->fov_blend_per_frame = (s16)(r[60] | (r[61] << 8));
        e->kind = (u16)(r[62] | (r[63] << 8));
        e->group = (s16)(r[64] | (r[65] << 8));
        e->curve_per_frame = (s16)(r[66] | (r[67] << 8));
        e->look_blend_per_frame = (u16)(r[68] | (r[69] << 8));
        e->frame_count = (u16)(r[70] | (r[71] << 8));
        e->next = (s16)(r[72] | (r[73] << 8));
        e->chain_start = r[74];
        e->shake = r[75];
    }
    for (i = 0; i < ng; i++) {
        const u8 *r = b + 32 + ne * 76 + i * 8;
        c->group_start[i] = (int)rd32(r);
        c->group_count[i] = (int)rd32(r + 4);
    }
    for (i = 0; i < np; i++) {
        const u8 *r = b + 32 + ne * 76 + ng * 8 + i * 12;
        int j;
        for (j = 0; j < 3; j++) c->points[i][j] = rds32(r + 4 * j);
    }
    return 0;
}
/* B-spline exact of ComputePosCurvePoint (pesos fx12). */
static s32 fx_mul_r(s32 a, s32 b)
{
    return (s32)((((s64)a * b) + 2048) >> 12);
}
static void award_curve_point(const F6AwardCam *c,
                              const F6AwardCamEntry *e,
                              u32 local_frame, s32 out[3])
{
    int start, count, seg, j;
    s32 param, rem, p2, p3, w[4];
    const s32 *pts[4];
    if (e->group < 0 || e->group >= c->groups) {
        for (j = 0; j < 3; j++) out[j] = e->pos[j];
        return;
    }
    start = c->group_start[e->group];
    count = c->group_count[e->group];
    if (count < 2 || start < 0 || start + count > c->point_count) {
        for (j = 0; j < 3; j++) out[j] = e->pos[j];
        return;
    }
    if (count < 4) {           /* line ponto0->ponto1 (original) */
        s32 t = (s32)(local_frame * (u32)e->curve_per_frame);
        if (t > 4096) t = 4096;
        for (j = 0; j < 3; j++)
            out[j] = c->points[start][j] +
                fx_mul(c->points[start + 1][j] -
                       c->points[start][j], t);
        return;
    }
    /* UpdatePosCurve: param += step/frame; ao passar de 1.0
     * avanca o segmento (janela de 4 pontos). */
    param = (s32)((local_frame + 1) * (u32)e->curve_per_frame);
    seg = 3 + param / 4096;    /* entry index after setup (3) */
    param %= 4096;
    if (seg >= count) { seg = count; param = 4096; }
    for (j = 0; j < 4; j++) {
        int idx = seg - 3 + j;
        if (idx < 0) idx = 0;
        if (idx >= count) idx = count - 1;
        pts[j] = c->points[start + idx];
    }
    rem = 4096 - param;
    p2 = fx_mul_r(param, param);
    p3 = fx_mul_r(p2, param);
    w[0] = fx_mul_r(fx_mul_r(rem, 0x2ab), fx_mul_r(rem, rem));
    w[1] = fx_mul_r(fx_mul_r(p3, 0x3000) -
                    fx_mul_r(0x6000, p2) + 0x4000, 0x2ab);
    w[2] = fx_mul_r(fx_mul_r(param + (p2 - p3), 0x3000) + 0x1000,
                    0x2ab);
    w[3] = fx_mul_r(p3, 0x2ab);
    for (j = 0; j < 3; j++)
        out[j] = fx_mul_r(pts[0][j], w[0]) + fx_mul_r(pts[1][j], w[1]) +
                 fx_mul_r(pts[2][j], w[2]) + fx_mul_r(pts[3][j], w[3]);
}
int f6_award_cam_at(const F6AwardCam *c, u32 frame,
                    const s32 kart_pos[3][3], F6AwardCamFrame *out)
{
    int idx = -1, i, j;
    u32 acc = 0, local = 0;
    const F6AwardCamEntry *e;
    if (!c || !out || c->entry_count == 0) return -1;
    memset(out, 0, sizeof(*out));
    out->entry = -1;
    /* cadeia of the screen main: chain_start 1, after next */
    for (i = 0; i < c->entry_count; i++)
        if (c->entries[i].chain_start == 1) { idx = i; break; }
    if (idx < 0) idx = 0;
    while (idx >= 0 && idx < c->entry_count) {
        e = &c->entries[idx];
        if (frame < acc + e->frame_count) { local = frame - acc; break; }
        acc += e->frame_count;
        idx = e->next;
        e = NULL;
    }
    if (idx < 0 || idx >= c->entry_count || !e) return -1;
    e = &c->entries[idx];
    out->entry = idx;
    out->strip_enabled = e->shake != 0;
    /* FOV blend (UpdateCameraByEntryKind) */
    if (e->fov_blend_per_frame != 0) {
        s32 blend = (s32)(local * (u32)e->fov_blend_per_frame);
        if (blend > 4096) blend = 4096;
        out->half_fov = e->fov_first +
            fx_mul(e->fov_first_end - e->fov_first, blend);
    } else out->half_fov = e->fov_first;

    if (e->kind == 1 || e->kind == 3)
        award_curve_point(c, e, local, out->pos);
    else
        for (j = 0; j < 3; j++) out->pos[j] = e->pos[j];

    if (e->kind == 3 || e->kind == 2) {
        /* UpdateCameraLookAtBlend */
        if (e->look_blend_per_frame != 0) {
            s32 blend = (s32)(local * e->look_blend_per_frame);
            if (blend > 4096) blend = 4096;
            for (j = 0; j < 3; j++)
                out->look_at[j] = e->look_start[j] +
                    (s32)(((s64)(e->look_end[j] -
                                 e->look_start[j]) * blend) >> 12);
        } else
            for (j = 0; j < 3; j++) out->look_at[j] = e->look_start[j];
    } else if (kart_pos) {
        /* kinds 0/1/5 no Award: segue kart da posicao
         * FROM_FIXED12(look_end.z)-1; look_at.y += look_start.y
         * (kind 5: aproximacao documentada - posicao fixa do
         * entry olhando o kart, sem a rotacao angulo/pitch). */
        int followed = (e->look_end[2] >> 8) - 1; /* fx32 model: rank*256 */
        if (followed < 0) followed = 0;
        if (followed > 2) followed = 2;
        out->followed = followed + 1;
        for (j = 0; j < 3; j++) out->look_at[j] = kart_pos[followed][j];
        out->look_at[1] += e->look_start[1];
        if (e->kind == 5) {
            /* distancia do entry (look_start.z, mundo->modelo):
             * camera atras do kart na direcao do entry. */
            s32 dist = e->look_start[2]; /* already fx32 model */
            s64 dx = (s64)e->pos[0] - out->look_at[0];
            s64 dz = (s64)e->pos[2] - out->look_at[2];
            s64 len = isqrt64(dx * dx + dz * dz);
            if (len > 0 && dist > 0) {
                out->pos[0] = out->look_at[0] +
                    (s32)(dx * dist / len);
                out->pos[2] = out->look_at[2] +
                    (s32)(dz * dist / len);
                out->pos[1] = out->look_at[1] + (dist >> 1);
            }
        }
    } else
        for (j = 0; j < 3; j++) out->look_at[j] = e->look_start[j];
    return 0;
}
int f6_credits_line(u32 frame, int line_count)
{
    int line = (int)(frame / F6_CREDITS_FRAMES_PER_LINE);
    return line < line_count ? line : -1;
}
