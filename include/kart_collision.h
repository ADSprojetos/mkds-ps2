/* kart_collision.h - colisao kart-kart (frente 2, 2026-12-22).
 *
 * Nucleo puro (sem Race/RaceKart) p/ teste host deterministico;
 * src/race.c monta os corpos a partir dos RaceKart, chama 1x/frame
 * apos a fisica de todos e aplica shift/hit de volta (pos, pos_x e
 * hit_vel). Unidades: modelo (mundo DS/16), velocidade por frame.
 *
 * Base: decompilacao mkds-main CollideKartWithKarts +
 * ApplyKartPush (src/Main/Kart/kart_drift.c:406-589, 721-848):
 *  - esferas de raio mRadius (KartPhysicalParam) sobrepostas:
 *    separacao posicional da sobreposicao projetada no plano do
 *    chao (aqui XZ, com raio efetivo sqrt(rr^2-dy^2) p/ kart no ar
 *    passar por cima) e shift projetado fora da normal de contato
 *    com a parede (mCourseContactNormal) p/ nao empurrar p/ dentro
 *    da parede e prender o bot;
 *  - push lateral (so componente perpendicular a frente do
 *    empurrado) em mHitVelocity: magnitude =
 *    peso_empurra * clamp(peso_empurra/peso_empurrado, .., 5)
 *    * escala_velocidade, peso = kart + personagem, cogumelo
 *    dobra o peso de quem empurra (e divide por 4 se quem e'
 *    empurrado esta de cogumelo), raio (shrink) divide por 8;
 *    escala = ratio vel/limite: >0,5 -> 1, senao max(2*ratio,
 *    0x333/4096 = 0,2). Magnitude DS e' em mundo/frame; aqui
 *    divide por 16 p/ modelo/frame.
 * Desvios deliberados (anti-travar/lancar/jitter, anotados no
 * relatorio da frente): separacao dividida por peso inverso com
 * clamp 20/80 (original: metade p/ cada um) e teto de shift por
 * frame; impulso com teto por frame e so com quem empurra em
 * movimento (original tem piso 0,2 mesmo parado: na largada
 * aglomerada isso shovava kart parado); estrela/bullet separam
 * mas nao recebem/dão impulso lateral (flip e' do items.c, como
 * no original pushHandled).
 */
#ifndef MKDS_KART_COLLISION_H
#define MKDS_KART_COLLISION_H

#include <math.h>

#define KC_MAX_BODIES 8
#define KC_F_ACTIVE  0x01 /* participa (respawn/canhao/ghost/boo outside) */
#define KC_F_STAR    0x02
#define KC_F_BULLET  0x04
#define KC_F_SHRINK  0x08 /* radius: weight /8 */
#define KC_F_KINOKO  0x10 /* boost of mushroom active */
#define KC_F_WALL    0x20 /* in contact with wall (wall_n valid) */

typedef struct {
    float x, y, z;        /* center (model) */
    float prev_x, prev_z; /* center no start do frame (anti-tunel) */
    float vx, vz;         /* speed modelo/frame */
    float fwd_x, fwd_z;   /* front unitaria XZ (sinal of the re incluso) */
    float radius;         /* mRadius in model (0,41..0,69 no asset) */
    float weight;         /* (weight kart + weight character) fx12/4096 */
    float speed_ratio;    /* |vel|/limite, 0..1 (mVelocityLengthRatio) */
    float wall_nx, wall_nz; /* normal of the wall (unitaria, p/ outside) */
    int flags;            /* KC_F_* */
    /* outputs (zeradas by kart_collision_step): */
    float shift_x, shift_z; /* fix posicional a aplicar */
    float hit_vx, hit_vz;   /* impulso lateral p/ hit_vel */
} KartCollBody;

/* Teto de correcao posicional por kart/frame (modelo): sobreposicao
 * profunda (spawn aglomerado) resolve em poucos frames sem pop. */
#define KC_MAX_SHIFT 0.65f
/* Teto de impulso lateral somado por kart/frame (modelo/frame):
 * ~64% da velocidade base (0,47); sem lancar nem shrunken. */
#define KC_MAX_HIT 0.30f
#define KC_PASSES 3 /* relaxamento p/ aglomerado of 3+ karts */

static float kc_clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* Weight efetivo of quem empurra / of quem e' empurrado (ApplyKartPush). */
static float kc_push_weight(const KartCollBody *pushing,
                            const KartCollBody *pushed)
{
    float w = pushing->weight > 0.01f ? pushing->weight : 1.0f;
    if (pushing->flags & KC_F_SHRINK) w *= 0.125f;
    if (pushing->flags & KC_F_KINOKO) w *= 2.0f;
    if (pushed->flags & KC_F_KINOKO) w *= 0.25f;
    return w;
}
static float kc_pushed_weight(const KartCollBody *pushed)
{
    float w = pushed->weight > 0.01f ? pushed->weight : 1.0f;
    if (pushed->flags & KC_F_SHRINK) w *= 0.125f;
    return w;
}

/* Impulso lateral de `pushing` sobre `pushed` ao longo da normal
 * (nx,nz) apontando de pushing p/ pushed. So a componente
 * perpendicular a frente do empurrado (original: batida traseira
 * pura nao empurra de lado; quem resolve e' a separacao). */
static void kc_apply_push(KartCollBody *pushing, KartCollBody *pushed,
                          float nx, float nz)
{
    if ((pushing->flags | pushed->flags) & (KC_F_STAR | KC_F_BULLET))
        return;
    float vel2 = pushing->vx * pushing->vx + pushing->vz * pushing->vz;
    if (vel2 < 0.0004f) return; /* stopped not shova (start) */
    float ratio = kc_clampf(pushing->speed_ratio, 0.0f, 1.0f);
    float scale = ratio > 0.5f ? 1.0f
                               : kc_clampf(2.0f * ratio, 0.2f, 1.0f);
    float wp = kc_push_weight(pushing, pushed);
    float wd = kc_pushed_weight(pushed);
    float mag = wp * kc_clampf(wp / wd, 0.0f, 5.0f) * scale / 16.0f;
    float fx = pushed->fwd_x, fz = pushed->fwd_z;
    float fl = sqrtf(fx * fx + fz * fz);
    if (fl < 0.001f) { fx = 0.0f; fz = -1.0f; fl = 1.0f; }
    fx /= fl; fz /= fl;
    float dot = nx * fx + nz * fz;
    float sx = nx - fx * dot, sz = nz - fz * dot;
    float sl = sqrtf(sx * sx + sz * sz);
    if (sl < 0.05f) return; /* almost alinhado a front: without lateral */
    pushed->hit_vx += sx / sl * mag;
    pushed->hit_vz += sz / sl * mag;
}

/* Um frame de colisao entre todos os pares ativos (n <= 8, O(n^2)
 * trivial). Posicoes de trabalho incluem o shift acumulado, entao
 * passes seguintes veem a separacao ja aplicada. */
static void kart_collision_step(KartCollBody *b, int n)
{
    if (!b || n < 2) return;
    if (n > KC_MAX_BODIES) n = KC_MAX_BODIES;
    for (int i = 0; i < n; i++)
        b[i].shift_x = b[i].shift_z = b[i].hit_vx = b[i].hit_vz = 0.0f;

    for (int pass = 0; pass < KC_PASSES; pass++) {
        for (int i = 0; i < n; i++) {
            if (!(b[i].flags & KC_F_ACTIVE)) continue;
            for (int j = i + 1; j < n; j++) {
                if (!(b[j].flags & KC_F_ACTIVE)) continue;
                float rr = b[i].radius + b[j].radius;
                if (rr <= 0.0f) continue;
                float dy = b[j].y - b[i].y;
                if (dy >= rr || dy <= -rr) continue; /* passou by up */
                float rr_xz = sqrtf(rr * rr - dy * dy);
                float dx = (b[j].x + b[j].shift_x) -
                           (b[i].x + b[i].shift_x);
                float dz = (b[j].z + b[j].shift_z) -
                           (b[i].z + b[i].shift_z);
                float d2 = dx * dx + dz * dz;
                if (d2 >= rr_xz * rr_xz) continue;
                float dist = sqrtf(d2);
                float overlap = rr_xz - dist;
                if (overlap < 0.0005f) continue; /* deadband anti-jitter */
                float nx, nz;
                /* Anti-tunel: se cruzaram o centro neste frame (dot
                 * com o delta anterior < 0), separa de volta pelo
                 * lado de onde vieram, nao atraves um do outro. */
                float pdx = b[j].prev_x - b[i].prev_x;
                float pdz = b[j].prev_z - b[i].prev_z;
                float pd2 = pdx * pdx + pdz * pdz;
                if (dist < 0.001f && pd2 > 0.000001f) {
                    float pd = sqrtf(pd2);
                    nx = pdx / pd; nz = pdz / pd;
                    overlap = rr_xz;
                } else if (dist < 0.001f) {
                    /* centros coincidentes sem historico: eixo
                     * deterministico por par (aglomerado nao alinha
                     * todos no mesmo eixo) */
                    float ang = (float)(i * KC_MAX_BODIES + j) * 2.39996f;
                    nx = cosf(ang); nz = sinf(ang);
                } else if (pd2 > 0.000001f && dx * pdx + dz * pdz < 0.0f) {
                    float pd = sqrtf(pd2);
                    nx = pdx / pd; nz = pdz / pd;
                    /* projecao final ao longo de n = rr_xz: recoloca
                     * encostados do lado de onde vieram */
                    overlap = rr_xz - (dx * nx + dz * nz);
                } else {
                    nx = dx / dist; nz = dz / dist;
                }
                if (pass == 0) {
                    kc_apply_push(&b[i], &b[j], nx, nz);
                    kc_apply_push(&b[j], &b[i], -nx, -nz);
                }
                /* Divisao por peso inverso (pesado move menos),
                 * clamp 20/80 p/ ninguem ficar imovel nem ser lancado
                 * so pela correcao posicional. */
                float wi = kc_pushed_weight(&b[i]);
                float wj = kc_pushed_weight(&b[j]);
                float share_i = kc_clampf(wj / (wi + wj), 0.2f, 0.8f);
                float si_x = -nx * overlap * share_i;
                float si_z = -nz * overlap * share_i;
                float sj_x = nx * overlap * (1.0f - share_i);
                float sj_z = nz * overlap * (1.0f - share_i);
                /* Parede: projeta o shift fora da normal de contato
                 * (original projeta mCourseContactNormal); o outro
                 * kart absorve o restante no proximo passe. */
                /* sj - si tem que somar n*overlap: se a projecao da
                 * parede corta um lado, o outro absorve o resto no
                 * mesmo passe (senao sobra sobreposicao residual) */
                if (b[i].flags & KC_F_WALL) {
                    float d = si_x * b[i].wall_nx + si_z * b[i].wall_nz;
                    if (d < 0.0f) {
                        si_x -= b[i].wall_nx * d;
                        si_z -= b[i].wall_nz * d;
                        sj_x = nx * overlap + si_x;
                        sj_z = nz * overlap + si_z;
                    }
                }
                if (b[j].flags & KC_F_WALL) {
                    float d = sj_x * b[j].wall_nx + sj_z * b[j].wall_nz;
                    if (d < 0.0f) {
                        sj_x -= b[j].wall_nx * d;
                        sj_z -= b[j].wall_nz * d;
                        si_x = sj_x - nx * overlap;
                        si_z = sj_z - nz * overlap;
                        if (b[i].flags & KC_F_WALL) {
                            float d2w = si_x * b[i].wall_nx +
                                        si_z * b[i].wall_nz;
                            if (d2w < 0.0f) {
                                si_x -= b[i].wall_nx * d2w;
                                si_z -= b[i].wall_nz * d2w;
                            }
                        }
                    }
                }
                b[i].shift_x += si_x; b[i].shift_z += si_z;
                b[j].shift_x += sj_x; b[j].shift_z += sj_z;
            }
        }
        /* cap by kart/frame (aglomerado resolve in poucos frames) */
        for (int i = 0; i < n; i++) {
            float l2 = b[i].shift_x * b[i].shift_x +
                       b[i].shift_z * b[i].shift_z;
            if (l2 > KC_MAX_SHIFT * KC_MAX_SHIFT) {
                float s = KC_MAX_SHIFT / sqrtf(l2);
                b[i].shift_x *= s; b[i].shift_z *= s;
            }
        }
    }
    for (int i = 0; i < n; i++) {
        float l2 = b[i].hit_vx * b[i].hit_vx + b[i].hit_vz * b[i].hit_vz;
        if (l2 > KC_MAX_HIT * KC_MAX_HIT) {
            float s = KC_MAX_HIT / sqrtf(l2);
            b[i].hit_vx *= s; b[i].hit_vz *= s;
        }
        if (!isfinite(b[i].shift_x) || !isfinite(b[i].shift_z))
            b[i].shift_x = b[i].shift_z = 0.0f;
        if (!isfinite(b[i].hit_vx) || !isfinite(b[i].hit_vz))
            b[i].hit_vx = b[i].hit_vz = 0.0f;
    }
}

#endif
