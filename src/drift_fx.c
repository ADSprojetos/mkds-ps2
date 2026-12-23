/* drift_fx.c - see include/drift_fx.h. Without malloc, without GS. */
#include <string.h>
#include <math.h>
#include "drift_fx.h"

/* Rodas traseiras no footprint visual do kart (sombra blob usa
 * rad_x 1,55 / rad_z 2,35): atras 1,35, lateral +-0,95, altura
 * 0,22 acima do chao. Frente fisica = (-sin yaw, -cos yaw) e
 * direita = (cos yaw, -sin yaw), mesma convencao de
 * draw_blob_shadow no main.c. */
#define WHEEL_BACK 1.35f
#define WHEEL_SIDE 0.95f
#define WHEEL_UP   0.22f

void drift_fx_reset(DriftFx *fx)
{
    memset(fx, 0, sizeof *fx);
    fx->rng = 0x2545F491u;
}

int drift_fx_stage(int drifting, int charge, int boosting)
{
    if (boosting) return DRIFT_FX_BOOST;
    if (!drifting) return DRIFT_FX_NONE;
    if (charge >= 4) return DRIFT_FX_ORANGE;
    if (charge >= 2) return DRIFT_FX_BLUE;
    return DRIFT_FX_SMOKE;
}

static unsigned rng_next(DriftFx *fx)
{
    unsigned x = fx->rng ? fx->rng : 0x2545F491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    fx->rng = x;
    return x;
}

/* 0..1 with 8 bits (sufficient p/ jitter visual). */
static float rng_f(DriftFx *fx)
{
    return (float)(rng_next(fx) >> 24) * (1.0f / 255.0f);
}

static void emit_one(DriftFx *fx, const DriftFxEmitter *e, int stage,
                     int wheel)
{
    DriftFxParticle *p = &fx->pool[fx->head];
    fx->head = (fx->head + 1) % DRIFT_FX_POOL;
    fx->emitted++;

    float sy = sinf(e->yaw), cy = cosf(e->yaw);
    float fxv = -sy, fzv = -cy;       /* front */
    float rxv = cy, rzv = -sy;        /* right */
    float side = wheel ? WHEEL_SIDE : -WHEEL_SIDE;
    float j1 = rng_f(fx) - 0.5f;
    float j2 = rng_f(fx) - 0.5f;

    p->pos[0] = e->pos[0] - fxv * WHEEL_BACK + rxv * side
              + rxv * j1 * 0.3f;
    p->pos[1] = e->ground_y + WHEEL_UP + rng_f(fx) * 0.15f;
    p->pos[2] = e->pos[2] - fzv * WHEEL_BACK + rzv * side
              + rzv * j1 * 0.3f;

    /* Velocidade: herda 1/4 da do kart (trilha fica p/ tras sem
     * descolar), empurra p/ tras + p/ fora da roda + sobe. A
     * fumaca sobe mais e dura mais; a faisca e' mais rapida e
     * curta; a chama do mini-turbo sai p/ tras como jato. */
    /* Front 7: positions outside of the wheels traseiras. */
    if (stage == DRIFT_FX_STAR || stage == DRIFT_FX_SPIN) {
        float ang = rng_f(fx) * 6.2831853f;
        float rad = stage == DRIFT_FX_STAR ? 1.15f : 0.9f;
        p->pos[0] = e->pos[0] + cosf(ang) * rad;
        p->pos[1] = e->pos[1] + 0.9f + rng_f(fx) * 0.7f;
        p->pos[2] = e->pos[2] + sinf(ang) * rad;
        p->vel[0] = e->vel[0] * 0.85f - sinf(ang) * 0.05f;
        p->vel[1] = 0.02f + rng_f(fx) * 0.03f;
        p->vel[2] = e->vel[2] * 0.85f + cosf(ang) * 0.05f;
        p->size = (stage == DRIFT_FX_STAR ? 0.20f : 0.16f) *
                  (0.8f + rng_f(fx) * 0.5f);
        p->max_life = (unsigned char)(14.0f *
                                      (0.75f + rng_f(fx) * 0.5f));
        p->life = p->max_life;
        p->stage = (unsigned char)stage;
        p->variant = (unsigned char)(rng_next(fx) >> 24);
        return;
    }
    if (stage == DRIFT_FX_WIND) {
        float side = (wheel ? 1.7f : -1.7f) +
                     (rng_f(fx) - 0.5f) * 0.7f;
        p->pos[0] = e->pos[0] + fxv * 1.2f + rxv * side;
        p->pos[1] = e->pos[1] + 0.4f + rng_f(fx) * 0.9f;
        p->pos[2] = e->pos[2] + fzv * 1.2f + rzv * side;
        /* risca p/ back in relacao to the kart (wind passando) */
        p->vel[0] = e->vel[0] - fxv * 0.55f;
        p->vel[1] = 0.0f;
        p->vel[2] = e->vel[2] - fzv * 0.55f;
        p->size = 0.34f * (0.8f + rng_f(fx) * 0.6f);
        p->max_life = (unsigned char)(8.0f *
                                      (0.75f + rng_f(fx) * 0.5f));
        if (p->max_life < 4) p->max_life = 4;
        p->life = p->max_life;
        p->stage = (unsigned char)stage;
        p->variant = (unsigned char)(rng_next(fx) >> 24);
        return;
    }
    if (stage == DRIFT_FX_SPARK) {
        float side = wheel ? WHEEL_SIDE : -WHEEL_SIDE;
        p->pos[0] = e->pos[0] + fxv * 1.1f + rxv * side;
        p->pos[1] = e->ground_y + 0.35f + rng_f(fx) * 0.3f;
        p->pos[2] = e->pos[2] + fzv * 1.1f + rzv * side;
        float sgn2 = wheel ? 1.0f : -1.0f;
        p->vel[0] = e->vel[0] * 0.3f - fxv * 0.10f +
                    rxv * 0.14f * sgn2 + rxv * j2 * 0.10f;
        p->vel[1] = 0.10f + rng_f(fx) * 0.10f;
        p->vel[2] = e->vel[2] * 0.3f - fzv * 0.10f +
                    rzv * 0.14f * sgn2 + rzv * j2 * 0.10f;
        p->size = 0.13f * (0.8f + rng_f(fx) * 0.5f);
        p->max_life = (unsigned char)(9.0f *
                                      (0.75f + rng_f(fx) * 0.5f));
        if (p->max_life < 4) p->max_life = 4;
        p->life = p->max_life;
        p->stage = (unsigned char)stage;
        p->variant = (unsigned char)(rng_next(fx) >> 24);
        return;
    }

    float back, out, up, life, size;
    switch (stage) {
    case DRIFT_FX_SMOKE:
        back = 0.03f; out = 0.02f; up = 0.045f;
        life = 22.0f; size = 0.30f; break;
    case DRIFT_FX_BLUE:
        back = 0.09f; out = 0.05f; up = 0.06f;
        life = 16.0f; size = 0.17f; break;
    case DRIFT_FX_ORANGE:
        back = 0.11f; out = 0.06f; up = 0.07f;
        life = 18.0f; size = 0.21f; break;
    case DRIFT_FX_DUST:
        back = 0.05f; out = 0.04f; up = 0.05f;
        life = 20.0f; size = 0.34f; break;
    case DRIFT_FX_SPLASH:
        back = 0.04f; out = 0.06f; up = 0.11f;
        life = 13.0f; size = 0.16f; break;
    case DRIFT_FX_EXHAUST:
        back = 0.07f; out = 0.01f; up = 0.035f;
        life = 16.0f; size = 0.16f; break;
    default: /* DRIFT_FX_BOOST */
        back = 0.16f; out = 0.02f; up = 0.03f;
        life = 12.0f; size = 0.25f; break;
    }
    float sgn = wheel ? 1.0f : -1.0f;
    p->vel[0] = e->vel[0] * 0.25f - fxv * back + rxv * out * sgn
              + rxv * j2 * 0.04f;
    p->vel[1] = up * (0.7f + rng_f(fx) * 0.6f);
    p->vel[2] = e->vel[2] * 0.25f - fzv * back + rzv * out * sgn
              + rzv * j2 * 0.04f;
    p->size = size * (0.8f + rng_f(fx) * 0.5f);
    p->max_life = (unsigned char)(life * (0.75f + rng_f(fx) * 0.5f));
    if (p->max_life < 4) p->max_life = 4;
    p->life = p->max_life;
    p->stage = (unsigned char)stage;
    p->variant = (unsigned char)(rng_next(fx) >> 24);
    if (stage == DRIFT_FX_DUST) {
        /* familia de cor pelo kind (variant>>6): terra/areia/
         * lama-cinza/neve; tons sao aproximacao visual (as
         * texturas SPL do original nao foram extraidas). */
        int fam = e->dust_kind == 3 ? 1 :
                  e->dust_kind == 6 || e->dust_kind == 17 ? 3 :
                  e->dust_kind == 2 ? 0 : 2;
        p->variant = (unsigned char)((fam << 6) |
                                     (p->variant & 0x3f));
    }
}

int drift_fx_surface_row(int kind, int variant)
{
    /* gKartSurfaceKind*Effects[8] da decompilacao (variant 0..7);
     * valor = linha 1..8 de gKartSurfaceEffectFunctions. */
    static const signed char rows[22][8] = {
        {0,0,0,0,0,0,0,0}, /* 0 track */
        {0,0,0,4,0,0,0,0}, /* 1 */
        {2,4,7,1,0,0,0,0}, /* 2 offroad */
        {1,5,3,2,6,7,0,0}, /* 3 offroad */
        {0,0,0,0,0,0,0,0}, /* 4 */
        {1,5,3,2,8,0,0,0}, /* 5 offroad */
        {0,5,0,0,0,0,0,0}, /* 6 */
        {0,0,0,0,0,0,0,0}, /* 7 panel */
        {0,0,0,0,0,0,0,0}, {0,0,0,0,0,0,0,0},
        {1,2,0,7,0,0,0,0}, /* 10 agua/queda */
        {0,0,0,0,0,0,0,0}, {0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0}, {0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0}, {0,0,0,0,0,0,0,0},
        {4,4,4,0,0,0,0,0}, /* 17 attractor */
        {0,0,0,0,0,0,0,0}, {0,0,0,0,0,0,0,0},
        {0,0,0,0,0,0,0,0}, {0,0,0,0,0,0,0,0}  /* 20/21 */
    };
    if (kind < 0 || kind >= 22 || variant < 0 || variant > 7)
        return 0;
    return rows[kind][variant];
}

void drift_fx_burst(DriftFx *fx, int stage, const float pos[3],
                    int count, float spread)
{
    if (count > 12) count = 12;
    for (int i = 0; i < count; i++) {
        DriftFxParticle *p = &fx->pool[fx->head];
        fx->head = (fx->head + 1) % DRIFT_FX_POOL;
        fx->emitted++;
        float ang = rng_f(fx) * 6.2831853f;
        float r = spread * (0.35f + rng_f(fx) * 0.85f);
        p->pos[0] = pos[0] + (rng_f(fx) - 0.5f) * 0.8f;
        p->pos[1] = pos[1] + (rng_f(fx) - 0.5f) * 0.8f;
        p->pos[2] = pos[2] + (rng_f(fx) - 0.5f) * 0.8f;
        p->vel[0] = cosf(ang) * r;
        p->vel[1] = spread * (0.5f + rng_f(fx) * 0.9f);
        p->vel[2] = sinf(ang) * r;
        p->size = (stage == DRIFT_FX_SHARD ? 0.20f : 0.30f) *
                  (0.8f + rng_f(fx) * 0.6f);
        p->max_life = (unsigned char)((stage == DRIFT_FX_SHARD
                                       ? 22.0f : 16.0f) *
                                      (0.75f + rng_f(fx) * 0.5f));
        if (p->max_life < 4) p->max_life = 4;
        p->life = p->max_life;
        p->stage = (unsigned char)stage;
        p->variant = (unsigned char)(rng_next(fx) >> 24);
    }
}

void drift_fx_explosion(DriftFx *fx, const float pos[3],
                        float radius, int blue)
{
    /* Camadas (fracao do raio alcancada no fim da vida):
     * nucleo claro 0,25..0,55, fogo laranja 0,70..1,00 (a frente
     * chega no raio real do dano), fumaca 0,50..0,85 nominal --
     * o arrasto do SMOKE no tick (x0,96) encurta o alcance real
     * e ela fica por dentro, subindo e crescendo no desenho.
     * Velocidade horizontal = alcance/vida (sem arrasto p/
     * ORANGE/BOOST/BLUE: so a gravidade leve no vel[1]). */
    int count = blue ? 34 : 30; /* azul: raio maior, mais fogo */
    if (radius < 0.5f) radius = 0.5f;
    for (int i = 0; i < count; i++) {
        DriftFxParticle *p = &fx->pool[fx->head];
        fx->head = (fx->head + 1) % DRIFT_FX_POOL;
        fx->emitted++;
        int layer = i % 10; /* 4 nucleo, 4 fogo, 2 fumaca */
        if (i >= 30) layer = 4; /* azul: extras vao p/ a casca */
        float reach, size, up;
        int life;
        if (layer < 4) {
            p->stage = (unsigned char)(blue ? DRIFT_FX_BLUE
                                            : DRIFT_FX_BOOST);
            reach = radius * (0.25f + rng_f(fx) * 0.30f);
            size = 0.50f;
            up = 0.20f + rng_f(fx) * 0.35f;
            life = 18 + (int)(rng_f(fx) * 5.0f); /* 18..22 */
        } else if (layer < 8) {
            p->stage = DRIFT_FX_ORANGE;
            reach = radius * (0.70f + rng_f(fx) * 0.30f);
            size = 0.75f;
            up = 0.10f + rng_f(fx) * 0.45f;
            life = 18 + (int)(rng_f(fx) * 7.0f); /* 18..24 */
        } else {
            p->stage = DRIFT_FX_SMOKE;
            reach = radius * (0.50f + rng_f(fx) * 0.35f);
            size = 0.95f;
            up = 0.45f + rng_f(fx) * 0.45f;
            life = 20 + (int)(rng_f(fx) * 5.0f); /* 20..24 */
        }
        float ang = rng_f(fx) * 6.2831853f;
        float speed = reach / (float)life;
        p->pos[0] = pos[0] + (rng_f(fx) - 0.5f) * 0.6f;
        p->pos[1] = pos[1] + (rng_f(fx) - 0.5f) * 0.6f;
        p->pos[2] = pos[2] + (rng_f(fx) - 0.5f) * 0.6f;
        p->vel[0] = cosf(ang) * speed;
        p->vel[1] = speed * up;
        p->vel[2] = sinf(ang) * speed;
        p->size = size * (0.8f + rng_f(fx) * 0.5f);
        p->max_life = (unsigned char)life;
        p->life = p->max_life;
        p->variant = (unsigned char)(rng_next(fx) >> 24);
    }
}

void drift_fx_tick(DriftFx *fx, const DriftFxEmitter *emitters,
                   int count)
{
    /* Envelhece/move. Faisca/chama tem gravidade leve; fumaca
     * sobe e cresce (size cresce no desenho via vida, nao aqui:
     * ver drift_fx_color/main -- aqui so o arrasto). */
    int alive = 0;
    for (int i = 0; i < DRIFT_FX_POOL; i++) {
        DriftFxParticle *p = &fx->pool[i];
        if (!p->life) continue;
        if (--p->life == 0) continue;
        alive++;
        p->pos[0] += p->vel[0];
        p->pos[1] += p->vel[1];
        p->pos[2] += p->vel[2];
        if (p->stage == DRIFT_FX_SMOKE ||
            p->stage == DRIFT_FX_DUST ||
            p->stage == DRIFT_FX_EXHAUST) {
            p->vel[0] *= 0.96f;
            p->vel[2] *= 0.96f;
            if (p->stage == DRIFT_FX_DUST)
                p->vel[1] *= 0.94f; /* dust assenta */
        } else if (p->stage == DRIFT_FX_WIND) {
            /* line, without gravidade (risk of wind) */
        } else {
            p->vel[1] -= 0.006f; /* falls as faisca */
            if (p->vel[1] < -0.08f) p->vel[1] = -0.08f;
        }
    }
    fx->alive = alive;

    /* Emissao a 30 Hz (tick par): o render tambem e' 30 Hz, entao
     * emitir a 60 so dobraria o pool sem mudar a imagem. */
    if ((fx->tick++ & 1u) != 0 || !emitters || count <= 0) return;
    if (count > DRIFT_FX_MAX_EMITTERS) count = DRIFT_FX_MAX_EMITTERS;

    unsigned emitted_before = fx->emitted;
    int bots = 0;
    for (int i = 0; i < count; i++) {
        const DriftFxEmitter *e = &emitters[i];
        int stage = drift_fx_stage(e->drifting, e->charge,
                                   e->boosting);
        if (stage == DRIFT_FX_NONE) continue;
        /* No ar not exits faisca of the wheel (drift nasce no pouso). */
        if (e->pos[1] - e->ground_y > 1.0f) continue;
        if (e->is_player) {
            if (stage == DRIFT_FX_SMOKE) {
                /* 1 by emissao, alternando a roda. */
                emit_one(fx, e, stage, (int)(fx->tick >> 1) & 1);
            } else {
                emit_one(fx, e, stage, 0);
                emit_one(fx, e, stage, 1);
            }
        } else {
            /* Bot: so faisca/chama (fumaca de bot e' ruido),
             * perto do jogador e com teto de emissores. A ordem
             * dos karts e' fixa, nao por distancia: com o teto
             * de 3 e o raio de 55, na pratica sao os vizinhos. */
            if (stage == DRIFT_FX_SMOKE) continue;
            if (e->dist2 > DRIFT_FX_BOT_RANGE * DRIFT_FX_BOT_RANGE)
                continue;
            if (bots >= DRIFT_FX_MAX_BOTS) continue;
            bots++;
            emit_one(fx, e, stage, (int)(fx->tick >> 1) & 1);
        }
    }

    /* Frente 7: emissores continuos novos, com a sobra do
     * orcamento global da emissao (drift ja emitiu acima).
     * Bots: so perto do jogador, teto de 3 emissores extras por
     * emissao (1 particula cada); jogador tem prioridade por
     * vir primeiro na lista. */
    {
        int budget = DRIFT_FX_EMIT_BUDGET -
                     (int)(fx->emitted - emitted_before);
        int bots_extra = 0;
        int alt = (int)(fx->tick >> 1) & 1;
        for (int i = 0; i < count && budget > 0; i++) {
            const DriftFxEmitter *e = &emitters[i];
            int near = e->is_player ||
                e->dist2 <= DRIFT_FX_BOT_RANGE * DRIFT_FX_BOT_RANGE;
            if (!near) continue;
            int grounded = e->pos[1] - e->ground_y <= 1.0f;
            /* poeira/respingo of surface (line do original) */
            if (grounded && e->dust_kind &&
                drift_fx_surface_row(e->dust_kind,
                                     e->dust_variant) > 0 &&
                (e->speed > 0.08f || e->speed < -0.08f) &&
                (e->is_player || bots_extra < 3)) {
                emit_one(fx, e,
                         e->dust_kind == 10 ? DRIFT_FX_SPLASH
                                            : DRIFT_FX_DUST, alt);
                budget--;
                if (!e->is_player) bots_extra++;
                if (budget <= 0) break;
            }
            /* faisca of batida (parede/kart-kart) */
            if (e->contact && (e->speed > 0.10f ||
                               e->speed < -0.10f) &&
                (e->is_player || bots_extra < 3)) {
                emit_one(fx, e, DRIFT_FX_SPARK, alt);
                budget--;
                if (e->is_player && budget > 0) {
                    emit_one(fx, e, DRIFT_FX_SPARK, alt ^ 1);
                    budget--;
                }
                if (!e->is_player) bots_extra++;
                if (budget <= 0) break;
            }
            /* star / spin / rastro of bullet */
            int aura = e->star ? DRIFT_FX_STAR :
                       e->spin ? DRIFT_FX_SPIN :
                       e->bullet ? DRIFT_FX_SMOKE : DRIFT_FX_NONE;
            if (aura != DRIFT_FX_NONE &&
                (e->is_player || bots_extra < 3)) {
                emit_one(fx, e, aura, alt);
                budget--;
                if (!e->is_player) bots_extra++;
                if (budget <= 0) break;
            }
            /* vento (frente 17): nivel 2 = boost/estrela/vacuo
             * (jogador 2 linhas, bot perto 1); nivel 1 = drift
             * rapido/slipstream acumulando (1 linha). Mesmo
             * orcamento global: vento nunca estoura o pool. */
            if (e->wind && (e->is_player || bots_extra < 3)) {
                emit_one(fx, e, DRIFT_FX_WIND, alt);
                budget--;
                if (e->is_player && e->wind >= 2 && budget > 0) {
                    emit_one(fx, e, DRIFT_FX_WIND, alt ^ 1);
                    budget--;
                }
                if (!e->is_player) bots_extra++;
                if (budget <= 0) break;
            }
            /* escape: only player, 1 a each 4 emissoes */
            if (e->is_player && e->exhaust && grounded &&
                ((fx->tick >> 1) & 3u) == 0) {
                emit_one(fx, e, DRIFT_FX_EXHAUST, alt);
                budget--;
            }
            /* frente 18: rev da largada -- fumaca de escape
             * conforme o RPM (rev 0..1), jogador + bots perto
             * (teto bots_extra compartilhado) e orcamento global.
             * rev alto emite toda emissao e nos dois escapes. */
            if (e->rev > 0.15f && grounded &&
                (e->is_player || (bots_extra < 3 &&
                 e->dist2 < DRIFT_FX_BOT_RANGE * DRIFT_FX_BOT_RANGE)) &&
                (e->rev > 0.55f || ((fx->tick >> 1) & 1u) == 0)) {
                emit_one(fx, e, DRIFT_FX_EXHAUST, alt);
                budget--;
                if (!e->is_player) bots_extra++;
                if (budget > 0 && e->rev > 0.8f) {
                    emit_one(fx, e, DRIFT_FX_EXHAUST, alt ^ 1);
                    budget--;
                }
            }
        }
    }
}

void drift_fx_color(const DriftFxParticle *p, unsigned char rgba[4])
{
    /* variant mistura two colors do estagio (nucleo claro/borda). */
    static const unsigned char base[13][2][3] = {
        { {0, 0, 0},       {0, 0, 0} },       /* NONE (not draws) */
        { {205, 205, 210}, {160, 160, 168} }, /* smoke */
        { {70, 160, 255},  {150, 225, 255} }, /* blue */
        { {255, 110, 15},  {255, 185, 40} },  /* orange */
        { {255, 150, 25},  {255, 220, 110} }, /* calls boost */
        { {150, 115, 80},  {190, 160, 120} }, /* dust (familia) */
        { {90, 170, 255},  {190, 230, 255} }, /* respingo */
        { {255, 90, 90},   {255, 220, 90} },  /* caco (familia) */
        { {255, 200, 70},  {255, 245, 200} }, /* faisca batida */
        { {255, 215, 60},  {255, 250, 180} }, /* star */
        { {255, 240, 150}, {255, 255, 230} }, /* spin */
        { {220, 240, 255}, {255, 255, 255} }, /* wind */
        { {170, 170, 175}, {130, 130, 138} }, /* escape */
    };
    static const unsigned char alpha0[13] = {
        0, 0x34, 0x78, 0x80, 0x80, 0x40, 0x70, 0x80,
        0x80, 0x80, 0x80, 0x50, 0x2c
    };
    /* familias of poeira/caco: variant>>6 escolhe o par of color */
    static const unsigned char dust_fam[4][2][3] = {
        { {140, 105, 70},  {185, 150, 105} }, /* ground */
        { {205, 180, 125}, {235, 215, 170} }, /* sand */
        { {120, 115, 110}, {165, 160, 150} }, /* lama/cinza */
        { {235, 240, 248}, {255, 255, 255} }, /* neve/gelo */
    };
    static const unsigned char shard_fam[4][2][3] = {
        { {255, 80, 80},   {255, 160, 90} },  /* red */
        { {255, 215, 60},  {255, 245, 160} }, /* yellow */
        { {90, 220, 110},  {180, 255, 170} }, /* green */
        { {90, 160, 255},  {190, 220, 255} }, /* blue */
    };
    int st = p->stage <= DRIFT_FX_EXHAUST ? p->stage : DRIFT_FX_NONE;
    if (st == DRIFT_FX_STAR) {
        /* Frente 17: brilho da estrela arco-iris (antes amarelo
         * fixo): variant>>5 escolhe 1 das 8 cores toon do
         * original; cada particula nasce numa cor e morre nela,
         * entao o kart fica cercado de brilho multicolorido
         * enquanto o modelo pisca (drift_fx_star_tint). */
        static const unsigned char star_rgb[8][3] = {
            {255, 107, 107}, {255, 181, 107}, {255, 255, 107},
            {107, 255, 107}, {107, 255, 255}, {107, 181, 255},
            {107, 107, 255}, {255, 107, 255}
        };
        const unsigned char *c = star_rgb[(p->variant >> 5) & 7];
        rgba[0] = c[0]; rgba[1] = c[1]; rgba[2] = c[2];
        int a = p->max_life ? alpha0[st] * p->life / p->max_life : 0;
        rgba[3] = (unsigned char)(a > 128 ? 128 : a);
        return;
    }
    if (st == DRIFT_FX_DUST || st == DRIFT_FX_SHARD) {
        const unsigned char (*fam)[2][3] =
            st == DRIFT_FX_DUST ? dust_fam : shard_fam;
        int f = (p->variant >> 6) & 3;
        int t = (p->variant & 0x3f) * 255 / 63;
        for (int c = 0; c < 3; c++)
            rgba[c] = (unsigned char)(
                fam[f][0][c] + (fam[f][1][c] - fam[f][0][c]) * t / 255);
        int a = p->max_life ? alpha0[st] * p->life / p->max_life : 0;
        rgba[3] = (unsigned char)(a > 128 ? 128 : a);
        return;
    }
    int t = p->variant; /* 0..255 */
    for (int c = 0; c < 3; c++)
        rgba[c] = (unsigned char)(
            base[st][0][c] +
            (base[st][1][c] - base[st][0][c]) * t / 255);
    /* Fade linear until 0 no end of the vida (alpha GS: 128 = opaque). */
    int a = p->max_life ? alpha0[st] * p->life / p->max_life : 0;
    rgba[3] = (unsigned char)(a > 128 ? 128 : a);
}

/* ---- Front 17: wind of speed + arco-iris of the star ---- */

/* Limiar do drift rapido: abaixo disso o drift e' manobra lenta
 * (largada/curva fechada) e nao risca vento; no topo normal
 * (~0,47 modelo/frame a 150cc) risca. */
#define DRIFT_FX_WIND_DRIFT_SPEED 0.36f

int drift_fx_wind_wanted(int boosting, int drifting, float speed,
                         int star, int slip)
{
    if (boosting || star || slip >= 2) return 2;
    if (slip == 1) return 1;
    if (drifting && speed >= DRIFT_FX_WIND_DRIFT_SPEED) return 1;
    return 0;
}

void drift_fx_star_tint(unsigned frame, unsigned char rgb[3])
{
    /* gToonTableFirstColors da decompilacao (BGR555 decodificado:
     * 0x35bf,0x36df,0x37ff,0x37ed,0x7fed,0x7ecd,0x7dad,0x7dbf),
     * reescalado p/ modulacao: 107->24, 181->140, 255->255.
     * Offset avanca a cada 3 frames de logica, como o
     * mToonTableOffset do UpdateRace original. */
    static const unsigned char tint[8][3] = {
        {255, 24, 24},   /* red */
        {255, 140, 24},  /* orange */
        {255, 255, 24},  /* yellow */
        {24, 255, 24},   /* green */
        {24, 255, 255},  /* ciano */
        {24, 140, 255},  /* azul-claro */
        {24, 24, 255},   /* blue */
        {255, 24, 255}   /* magenta */
    };
    const unsigned char *c = tint[(frame / 3u) & 7u];
    rgb[0] = c[0]; rgb[1] = c[1]; rgb[2] = c[2];
}
