/* mesh.c - ver mesh.h. Transform/clip no EE, lista STQ p/ o GS.
 *
 * Orcamento (conta em ANALISE.md): por vertice ~30 flops + 1 divisao;
 * por triangulo ~144 B de DMA (3 quadwords/vertice em modo A+D do
 * gsKit). Fila oneshot padrao do gsKit = 1 MB -> teto pratico de
 * ~7.000 triangulos/frame sem aumentar gs->Os_AllocSize.
 */
#include <string.h>
#include <math.h>
#include "mesh.h"

#define MESH_Z_MAX     65000   /* reserva 65001..65535 p/ HUD           */
#define OUT_VERTS      4096    /* buffer of output: 4096*48 B = 192 KB   */
#define CACHE_VERTS    8192    /* cache of vertices transformados       */
#define CLIP_MARGIN_PX 32.0f   /* margem outside of the screen before of clipar   */

/* bits of plane (1 = inside) */
#define PL_NEAR  0x01
#define PL_RIGHT 0x02
#define PL_LEFT  0x04
#define PL_TOP   0x08
#define PL_BOT   0x10
#define PL_FAR   0x20
#define PL_ALL_CLIP (PL_NEAR|PL_RIGHT|PL_LEFT|PL_TOP|PL_BOT)

typedef struct {
    float x, y, z;      /* view space, z > 0 in the front */
    float u, v;         /* texels */
    float fog_d;        /* densidade GX 0..127 (phase 8; fog_on=0: 0) */
    u8 r, g, b, a;      /* a = alpha pre-fog (mistura no emit) */
    u8 planes;
    u8 fog_on;
    u8 pad[2];
} TVert; /* 36 bytes */

static TVert s_cache[CACHE_VERTS];
static u32 s_cache_stamp[CACHE_VERTS]; /* geracao do mesh_draw current */
static u32 s_cache_gen = 0;
static GSPRIMSTQPOINT s_out[OUT_VERTS] __attribute__((aligned(64)));

/* ---------------- load ---------------- */
static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static u16 rd16(const u8 *p) { u16 v; memcpy(&v, p, 2); return v; }
static float rdf32(const u8 *p) { float v; memcpy(&v, p, 4); return v; }

int mesh_load(Mesh *out, const void *buf, u32 size)
{
    const u8 *p = (const u8 *)buf;
    if (!out || !p || size < 64) return -1;
    if (rd32(p + 0) != MESH_MAGIC) return -2;
    if (rd16(p + 4) != MESH_VERSION) return -3;
    u32 hdr = rd16(p + 6);
    if (hdr < 64 || hdr > size) return -4;
    memset(out, 0, sizeof(*out));
    out->vertex_count  = rd32(p + 8);
    out->index_count   = rd32(p + 12);
    out->range_count   = rd32(p + 16);
    out->texture_count = rd32(p + 20);
    for (int i = 0; i < 3; i++) out->origin[i] = rdf32(p + 24 + 4 * i);
    out->scale = rdf32(p + 36);
    for (int i = 0; i < 3; i++) out->bbox_min[i] = rdf32(p + 40 + 4 * i);
    for (int i = 0; i < 3; i++) out->bbox_max[i] = rdf32(p + 52 + 4 * i);
    if (out->vertex_count > 65535 || (out->index_count % 3) != 0) return -5;
    if (out->scale <= 0.0f) return -6;
    u32 need = hdr + out->vertex_count * 16 + out->index_count * 2
             + out->range_count * 16;
    if (need > size) return -7;
    out->vertices = (const MeshVertex *)(p + hdr);
    out->indices  = (const u16 *)(p + hdr + out->vertex_count * 16);
    out->ranges   = (const MeshRange *)(p + hdr + out->vertex_count * 16
                                        + out->index_count * 2);
    for (u32 i = 0; i < out->range_count; i++) {
        const MeshRange *r = &out->ranges[i];
        if (r->index_start + r->index_count > out->index_count) return -8;
        if ((r->index_count % 3) != 0) return -9;
    }
    return 0;
}

/* ---------------- camera / matrizes ---------------- */
static float dot3(const float *a, const float *b)
{ return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; }

static void cross3(float *o, const float *a, const float *b)
{
    o[0] = a[1]*b[2] - a[2]*b[1];
    o[1] = a[2]*b[0] - a[0]*b[2];
    o[2] = a[0]*b[1] - a[1]*b[0];
}

static void norm3(float *v)
{
    float l = sqrtf(dot3(v, v));
    if (l > 1e-6f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}

void mesh_camera_look_at(MeshCamera *cam, const float eye[3],
                         const float target[3], const float world_up[3])
{
    for (int i = 0; i < 3; i++) {
        cam->pos[i] = eye[i];
        cam->fwd[i] = target[i] - eye[i];
    }
    norm3(cam->fwd);
    /* right = fwd x up? Com fwd=-Z, up=+Y queremos right=+X:
     * (-Z) x (+Y) = -(Z x Y) = -(-X) = +X. Correto. */
    cross3(cam->right, cam->fwd, world_up);
    norm3(cam->right);
    cross3(cam->up, cam->right, cam->fwd); /* right x fwd: X x -Z = +Y */
    norm3(cam->up);
}

void mesh_camera_behind(MeshCamera *cam, const float kart_pos[3],
                        float kart_yaw, float dist, float height,
                        float look_ahead, float look_height)
{
    /* yaw=0: kart look p/ -Z. Direction do kart: (-sin yaw, 0, -cos yaw). */
    float s = sinf(kart_yaw), c = cosf(kart_yaw);
    float eye[3] = { kart_pos[0] + s * dist,
                     kart_pos[1] + height,
                     kart_pos[2] + c * dist };
    float tgt[3] = { kart_pos[0] - s * look_ahead,
                     kart_pos[1] + look_height,
                     kart_pos[2] - c * look_ahead };
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    mesh_camera_look_at(cam, eye, tgt, up);
}

void mesh_camera_behind_eye(MeshCamera *cam, const float kart_pos[3],
                            float kart_yaw, const float eye[3],
                            float look_ahead, float look_height)
{
    float s = sinf(kart_yaw), c = cosf(kart_yaw);
    float tgt[3] = { kart_pos[0] - s * look_ahead,
                     kart_pos[1] + look_height,
                     kart_pos[2] - c * look_ahead };
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    mesh_camera_look_at(cam, eye, tgt, up);
}

void mesh_mat_identity(MeshMat34 *out)
{
    memset(out, 0, sizeof(*out));
    out->m[0][0] = out->m[1][1] = out->m[2][2] = 1.0f;
}

void mesh_mat_yaw_pos(MeshMat34 *out, float yaw, const float pos[3])
{
    float s = sinf(yaw), c = cosf(yaw);
    mesh_mat_identity(out);
    /* rotacao in torno of Y (CCW visto of up): -Z -> (-sin,0,-cos) */
    out->m[0][0] = c;  out->m[0][2] = -s;
    out->m[2][0] = s;  out->m[2][2] = c;
    out->m[0][3] = pos[0]; out->m[1][3] = pos[1]; out->m[2][3] = pos[2];
}

void mesh_mat_rows_pos(MeshMat34 *out, const float row[3][3],
                       const float pos[3])
{
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) out->m[r][c] = row[c][r];
        out->m[r][3] = pos[r];
    }
}

/* ---------------- texture ---------------- */
/* Swizzle CSM1 da CLUT 256: dentro de cada bloco de 32 entradas,
 * troca os sub-blocos de 8 das posicoes 8-15 e 16-23. */
static void clut_swizzle_csm1(u32 *dst, const u32 *src)
{
    for (int i = 0; i < 256; i++) {
        int j = i;
        int sub = (i >> 3) & 3;
        if (sub == 1) j = i + 8;
        else if (sub == 2) j = i - 8;
        dst[j] = src[i];
    }
}

int mesh_texture_upload(GSGLOBAL *gs, GSTEXTURE *tex, int width, int height,
                        int psm, const void *data, const void *clut,
                        int filter_linear)
{
    if (!gs || !tex || !data || width <= 0 || height <= 0) return -1;
    if ((width & (width - 1)) || (height & (height - 1))) return -2;
    memset(tex, 0, sizeof(*tex));
    tex->Width = width;
    tex->Height = height;
    tex->PSM = psm;
    tex->Filter = filter_linear ? GS_FILTER_LINEAR : GS_FILTER_NEAREST;
    tex->Mem = (u32 *)data;
    /* Fase 15D: VRAM cheia devolve 0 no gsKit (= framebuffer);
     * erro nomeado em vez de textura bugada silenciosa. */
    tex->Vram = gsKit_vram_alloc(gs, gsKit_texture_size(width, height, psm),
                                 GSKIT_ALLOC_USERBUFFER);
    if (!tex->Vram) return -4;
    if (psm == GS_PSM_T8) {
        if (!clut) return -3;
        /* copy swizzlada in buffer static alinhado (upload imediato) */
        static u32 clut_swiz[256] __attribute__((aligned(64)));
        clut_swizzle_csm1(clut_swiz, (const u32 *)clut);
        tex->Clut = clut_swiz;
        tex->ClutPSM = GS_PSM_CT32;
        tex->ClutStorageMode = 0; /* CSM1 */
        tex->VramClut = gsKit_vram_alloc(gs,
                            gsKit_texture_size(16, 16, GS_PSM_CT32),
                            GSKIT_ALLOC_USERBUFFER);
        if (!tex->VramClut) return -4;
        gsKit_texture_upload(gs, tex); /* sends dados + CLUT 16x16 */
        tex->Clut = (u32 *)clut;      /* lap p/ o pointer do chamador */
    } else {
        gsKit_texture_upload(gs, tex);
    }
    return 0;
}

/* ---------------- drawing ---------------- */
typedef struct {
    GSGLOBAL *gs;
    GSTEXTURE *tex;
    float cx, cy, focal_x, focal_y; /* projecao (PAR 4:3) */
    float near_z;
    float inv_tex_w, inv_tex_h;
    int out_count;
    int fog_gs;               /* range corrente with fog nativo do GS */
    int fogcol_sent;          /* FOGCOL already emitido in this mesh_draw */
    int subdiv_budget;        /* tris extras of subdivisao remaining */
    int fog_mono;             /* table of fog monotona (atalho spread) */
    float clip_cx0, clip_cx1, clip_cy0, clip_cy1; /* clip centrado (px) */
    MeshStats *stats;
} DrawCtx;

/* Environment DS corrente (definido adiante, junto do mesh_set_env). */
static MeshEnv s_env;
static int s_env_on;
static int s_fog_mono = 1; /* table monotona, calculado no set_env */

int mesh_fog_gs_f(float density127)
{
    float f = 255.0f * (1.0f - density127 / 127.0f);
    int i = (int)(f + 0.5f);
    return i < 0 ? 0 : i > 255 ? 255 : i;
}

u32 mesh_fogcol_value(const MeshEnv *env)
{
    u32 v = 0;
    for (int c = 0; c < 3; c++) {
        int ch = (env->fog_color[c] * 255 + 64) / 128;
        if (ch > 255) ch = 255;
        v |= (u32)ch << (8 * c);
    }
    return v;
}

static void flush_out(DrawCtx *d)
{
    if (d->out_count == 0) return;
#ifndef SHIM_GSKIT_H
    /* Fog nativo do GS (fase 8): FOGCOL 1x por mesh_draw + PRIM.FGE
     * via PrimFogEnable (o gsKit poe o campo no PRIM da lista). O
     * pacote A+D segue o padrao do gsKit_set_test. Restaurar OFF no
     * fim do mesh_draw: sprite de HUD/menu usa o mesmo campo e o F
     * retido fogaria a interface. */
    if (d->fog_gs && !d->fogcol_sent) {
        u64 *p_data = gsKit_heap_alloc(d->gs, 1, 16, GIF_AD);
        *p_data++ = GIF_TAG_AD(1);
        *p_data++ = GIF_AD;
        *p_data++ = mesh_fogcol_value(&s_env);
        *p_data++ = GS_FOGCOL;
        d->fogcol_sent = 1;
        if (d->stats) d->stats->dma_bytes += 32;
    }
    d->gs->PrimFogEnable = d->fog_gs ? GS_SETTING_ON : GS_SETTING_OFF;
#endif
    gsKit_prim_list_triangle_goraud_texture_stq_3d(d->gs, d->tex,
                                                   d->out_count, s_out);
    if (d->stats) {
        d->stats->verts_out += d->out_count;
        d->stats->tris_out += d->out_count / 3;
        d->stats->dma_bytes += d->out_count * 48 + 32;
    }
    d->out_count = 0;
}

static void emit_vertex(DrawCtx *d, const TVert *v, float fog_bias)
{
#ifdef SHIM_GSKIT_H
    (void)fog_bias; /* host: F not emitido, residuo goes in the stats */
#endif
    if (d->out_count >= OUT_VERTS) flush_out(d);
    float inv_z = 1.0f / v->z;
    float sx = d->cx + d->focal_x * v->x * inv_z;
    float sy = d->cy - d->focal_y * v->y * inv_z;
    int iz = (int)(MESH_Z_MAX * d->near_z * inv_z);
    if (iz < 1) iz = 1;
    if (iz > MESH_Z_MAX) iz = MESH_Z_MAX;
    /* Alpha do fog GX (o fog do GS nao toca alpha): mistura p/
     * fog_alpha com a mesma densidade/127, como no DS. */
    u8 a = v->a;
    if (s_env.alpha_scale > 0.0f && s_env.alpha_scale < 1.0f)
        a = (u8)(a * s_env.alpha_scale);
    if (v->fog_on && v->fog_d + fog_bias > 0.0f && a < 128) {
        /* Fase 18: mesmo vies minimax do F tambem no alpha.
         * So material translucido (a<128): vertice opaco mantem
         * alpha cheio como no passe opaco do DS -- misturar o
         * opaco p/ o alpha do fog (0 no fade do raio) deixava
         * ceu/pista translucidos sobre o clear azul. */
        float f = (v->fog_d + fog_bias) / 127.0f;
        if (f > 1.0f) f = 1.0f;
        float fa = s_env.fog_alpha * (128.0f / 31.0f);
        a = (u8)(a + (fa - a) * f + 0.5f);
    }
    GSPRIMSTQPOINT *o = &s_out[d->out_count++];
    /* STQ: s = u_norm * q, q = 1/z -> GS interpola e divide por pixel
     * (perspectiva correta). UV do gsKit seria afim: nao usar p/ 3D. */
    /* Frente 17: tinte de modulacao (estrela arco-iris). Cor do
     * vertice no GS modula a textura com 128 = 1,0: canal fora
     * do tinte apaga (24/128) e o dominante dobra (255/128),
     * pintando kart+piloto inteiros sem textura/VRAM nova.
     * 0/0/0 = neutro (env zerado de quem nao usa). */
    u8 vr = v->r, vg = v->g, vb = v->b;
    if (s_env.tint[0] || s_env.tint[1] || s_env.tint[2]) {
        int r = vr * s_env.tint[0] / 128;
        int g = vg * s_env.tint[1] / 128;
        int b = vb * s_env.tint[2] / 128;
        vr = (u8)(r > 255 ? 255 : r);
        vg = (u8)(g > 255 ? 255 : g);
        vb = (u8)(b > 255 ? 255 : b);
    }
    o->rgbaq = color_to_RGBAQ(vr, vg, vb, a, inv_z);
    o->stq = vertex_to_STQ(v->u * d->inv_tex_w * inv_z,
                           v->v * d->inv_tex_h * inv_z);
    o->xyz2 = vertex_to_XYZ2(d->gs, sx, sy, iz);
#ifndef SHIM_GSKIT_H
    if (d->fog_gs) {
        /* XYZF2 no lugar do XYZ2: mesmo pacote A+D, F no byte alto
         * do campo Z (Z vira 24 bits; iz <= 65000 cabe). O gsKit nao
         * tem lista STQ com fog, mas o PRIM dele ja leva o FGE.
         * Vertice sem fog num range com fog (cache entre ranges)
         * leva F=255 em vez de herdar o F do vertice anterior. */
        /* Vies minimax by triangle (f17) no F e no alpha (f18). */
        int f = v->fog_on ? mesh_fog_gs_f(v->fog_d + fog_bias) : 255;
        o->xyz2.xyz.z = (u32)iz | ((u32)f << 24);
        o->xyz2.tag = GS_XYZF2;
    }
#endif
}

/* Distancias assinadas to the 5 planos of clip (>= 0 = inside). */
typedef struct { float rx, lx, ty, by, near_z, far_z; } Planes;

static float plane_dist(const Planes *pl, int bit, const TVert *v)
{
    switch (bit) {
    case PL_NEAR:  return v->z - pl->near_z;
    case PL_RIGHT: return pl->rx * v->z - v->x;
    case PL_LEFT:  return pl->lx * v->z + v->x;
    case PL_TOP:   return pl->ty * v->z - v->y;
    default:       return pl->by * v->z + v->y; /* PL_BOT */
    }
}

static u8 plane_mask(const Planes *pl, const TVert *v)
{
    u8 m = 0;
    if (v->z >= pl->near_z) m |= PL_NEAR;
    if (v->z <= pl->far_z) m |= PL_FAR;
    if (pl->rx * v->z >= v->x) m |= PL_RIGHT;
    if (pl->lx * v->z >= -v->x) m |= PL_LEFT;
    if (pl->ty * v->z >= v->y) m |= PL_TOP;
    if (pl->by * v->z >= -v->y) m |= PL_BOT;
    return m;
}

static void lerp_vert(TVert *o, const TVert *a, const TVert *b, float t)
{
    o->x = a->x + (b->x - a->x) * t;
    o->y = a->y + (b->y - a->y) * t;
    o->z = a->z + (b->z - a->z) * t;
    o->u = a->u + (b->u - a->u) * t;
    o->v = a->v + (b->v - a->v) * t;
    o->r = (u8)(a->r + (b->r - a->r) * t);
    o->g = (u8)(a->g + (b->g - a->g) * t);
    o->b = (u8)(a->b + (b->b - a->b) * t);
    o->a = (u8)(a->a + (b->a - a->a) * t);
    /* Densidade recalculada da profundidade do ponto novo (a tabela
     * GX nao e linear em z; interpolar a densidade erraria no clip e
     * nos pontos medios da subdivisao). */
    o->fog_on = a->fog_on && b->fog_on;
    o->fog_d = o->fog_on ? mesh_fog_density(&s_env, o->z) : 0.0f;
    o->planes = PL_ALL_CLIP | PL_FAR;
}

/* Sutherland-Hodgman contra os 5 planos, em view space (atributos
 * interpolados linearmente na aresta 3D = correto). */
static int clip_polygon(const Planes *pl, TVert *poly, int n)
{
    static const int bits[5] = { PL_NEAR, PL_RIGHT, PL_LEFT, PL_TOP, PL_BOT };
    TVert tmp[10];
    for (int p = 0; p < 5 && n > 0; p++) {
        int m = 0;
        for (int i = 0; i < n; i++) {
            const TVert *cur = &poly[i];
            const TVert *prv = &poly[(i + n - 1) % n];
            float dc = plane_dist(pl, bits[p], cur);
            float dp = plane_dist(pl, bits[p], prv);
            if (dc >= 0.0f) {
                if (dp < 0.0f) lerp_vert(&tmp[m++], prv, cur, dp / (dp - dc));
                tmp[m++] = *cur;
            } else if (dp >= 0.0f) {
                lerp_vert(&tmp[m++], prv, cur, dp / (dp - dc));
            }
        }
        n = m;
        memcpy(poly, tmp, n * sizeof(TVert));
    }
    return n;
}

/* Erro Gouraud EXATO numa aresta (fase 11 frente B).
 * Numa aresta a->b, com s = parametro de TELA (baricentrico, 0 em a,
 * 1 em b): 1/z e linear em s (perspectiva), a densidade Gouraud
 * interpola d linear em s, e a verdadeira e D(z(s)). O maximo do
 * erro no TRIANGULO inteiro esta sempre numa aresta: fixado
 * w=1/z (linear no baricentrico), o erro D(1/w) - (linear) so varia
 * pelo termo linear, cujo extremo no segmento w=const do triangulo
 * esta nas pontas do segmento = arestas. Logo amostrar centroide/
 * interior (fases 9/10) nunca acha o maximo e subestimava: medido
 * 120 mil tris sinteticos nas zonas de fog reais, subestimava ate
 * 26,8/127 (razao 1,74x).
 * Na aresta, D(z(s)) e linear em z entre nos da tabela GX
 * (x=(8z-offset)/2^(10-slope) inteiro) e constante fora de [0,31].
 * Entre dois nos, E(s)=alfa+beta*z(s)-(d_a+s*dd) tem derivada
 * -beta*dw/w^2-dd (w=1/z, dw=w_b-w_a): no maximo 1 raiz, em
 * w*^2=-beta*dw/dd. Avaliar |E| nos nos, nas pontas e na raiz de
 * cada segmento da o maximo exato (sem amostragem). Devolve o erro
 * e, se s_out, o s de tela onde ele ocorre (ponto de split ideal).
 * Custo: ~1 iteracao por no da tabela cruzado pela aresta (tipico
 * 0-4; teto 32), sem nenhuma divisao de densidade por amostra. */
static float fog_edge_error(const MeshEnv *env, float za, float da,
                            float zb, float db, float *s_out,
                            float *emin_out, float *emax_out)
{
    float wa = 1.0f / za, wb = 1.0f / zb;
    float dw = wb - wa, dd = db - da;
    int slope = env->fog_slope;
    if (slope < 0) slope = 0;
    if (slope > 10) slope = 10;
    float kdiv = (float)(1 << (10 - slope)); /* x=(8z-offset)/kdiv */
    /* candidatos: pontas + in the of the table between x(za) e x(zb) */
    float cand[34];
    int nc = 0;
    cand[nc++] = 0.0f;
    cand[nc++] = 1.0f;
    if (dw != 0.0f) {
        float xa = (8.0f * za - (float)env->fog_offset) / kdiv;
        float xb = (8.0f * zb - (float)env->fog_offset) / kdiv;
        float xlo = xa < xb ? xa : xb, xhi = xa < xb ? xb : xa;
        int k0 = (int)ceilf(xlo), k1 = (int)floorf(xhi);
        if (k0 < 0) k0 = 0;
        if (k1 > 31) k1 = 31;
        for (int k = k0; k <= k1 && nc < 34; k++) {
            float zk = ((float)env->fog_offset + k * kdiv) / 8.0f;
            if (zk <= 0.0f) continue;
            float sk = (1.0f / zk - wa) / dw;
            if (sk > 0.0f && sk < 1.0f) cand[nc++] = sk;
        }
    }
    /* ordena (insertion, nc<=34) p/ varrer segments in order */
    for (int i = 1; i < nc; i++) {
        float v = cand[i]; int j = i - 1;
        while (j >= 0 && cand[j] > v) { cand[j + 1] = cand[j]; j--; }
        cand[j + 1] = v;
    }
    float best = 0.0f, best_s = 0.5f;
    float emin = 0.0f, emax = 0.0f; /* extremos with sinal (phase 17) */
    for (int i = 0; i < nc; i++) {
        float s = cand[i];
        float real = mesh_fog_density(env, 1.0f / (wa + s * dw));
        float es = real - (da + s * dd);
        if (es < emin) emin = es;
        if (es > emax) emax = es;
        float e = es < 0.0f ? -es : es;
        if (e > best) { best = e; best_s = s; }
        if (i + 1 >= nc || dw == 0.0f || dd == 0.0f) continue;
        /* root of E' inside do segment (s, cand[i+1]) */
        float sm = (s + cand[i + 1]) * 0.5f;
        float zm = 1.0f / (wa + sm * dw);
        float xm = (8.0f * zm - (float)env->fog_offset) / kdiv;
        if (xm <= 0.0f || xm >= 31.0f) continue; /* D constant */
        int ki = (int)xm;
        float beta = (env->fog_table[ki + 1] - env->fog_table[ki]) *
                     8.0f / kdiv; /* dD/dz no segment */
        float w2 = -beta * dw / dd;
        if (w2 <= 0.0f) continue;
        float wstar = sqrtf(w2);
        float sstar = (wstar - wa) / dw;
        if (sstar <= s || sstar >= cand[i + 1]) continue;
        float real2 = mesh_fog_density(env, 1.0f / wstar);
        float es2 = real2 - (da + sstar * dd);
        if (es2 < emin) emin = es2;
        if (es2 > emax) emax = es2;
        float e2 = es2 < 0.0f ? -es2 : es2;
        if (e2 > best) { best = e2; best_s = sstar; }
    }
    if (s_out) *s_out = best_s;
    if (emin_out) *emin_out = emin;
    if (emax_out) *emax_out = emax;
    return best;
}

float mesh_fog_tri_error(const MeshEnv *env, const float z[3],
                         const float d[3])
{
    float err = 0.0f;
    for (int k = 0; k < 3; k++) {
        int j = (k + 1) % 3;
        float e = fog_edge_error(env, z[k], d[k], z[j], d[j], NULL,
                                 NULL, NULL);
        if (e > err) err = e;
    }
    return err;
}

/* Fase 17 frente fog: vies minimax por triangulo. O erro Gouraud
 * E(p)=D(z(p))-L(p) tem extremos (com sinal) nas arestas; somar
 * delta=(emax+emin)/2 a densidade dos 3 vertices (vertices nao sao
 * compartilhados na lista emitida, entao o vies e' por triangulo e
 * nao custa tri/DMA) centra o erro: residuo=(emax-emin)/2, metade
 * do erro quando E e' uni-sinal (o caso tipico da tabela curva).
 * delta e' limitado p/ nenhuma densidade sair de [0,127] (saturar
 * um vertice quebraria a conta); com o limite ativo o residuo e'
 * max(|emax-delta|,|emin-delta|), ainda exato. Devolve delta e,
 * se residual_out, o residuo pos-vies (pre-quantizacao do F u8,
 * que soma <=0,25/127 como antes). */
float mesh_fog_tri_bias(const MeshEnv *env, const float z[3],
                        const float d[3], float *residual_out)
{
    float emin = 0.0f, emax = 0.0f, dmin = d[0], dmax = d[0];
    for (int k = 1; k < 3; k++) {
        if (d[k] < dmin) dmin = d[k];
        if (d[k] > dmax) dmax = d[k];
    }
    for (int k = 0; k < 3; k++) {
        int j = (k + 1) % 3;
        float lo, hi;
        fog_edge_error(env, z[k], d[k], z[j], d[j], NULL, &lo, &hi);
        if (lo < emin) emin = lo;
        if (hi > emax) emax = hi;
    }
    float delta = (emax + emin) * 0.5f;
    if (delta < -dmin) delta = -dmin;
    if (delta > 127.0f - dmax) delta = 127.0f - dmax;
    if (residual_out) {
        float r1 = emax - delta, r2 = emin - delta;
        if (r1 < 0.0f) r1 = -r1;
        if (r2 < 0.0f) r2 = -r2;
        *residual_out = r1 > r2 ? r1 : r2;
    }
    return delta;
}

/* Emite 1 triangulo ja clipado, subdividindo quando o fog Gouraud
 * do GS erraria demais dentro dele (fase 8 + fase 9 frente C):
 * no DS a densidade e por pixel da profundidade; no GS o F
 * interpola entre vertices. Criterio por ERRO, nao por spread de
 * densidade: tri com spread grande mas densidade quase linear em
 * tela nao precisa partir, e tri com spread moderado em zona
 * curva da tabela parte. Bisseccao (+1 tri/split em vez dos +3 do
 * split-em-4 da fase 8), ate profundidade 10 e o orcamento do
 * mesh_draw (1024 tris extras = ~144 KB de DMA no pior caso, so
 * nas pistas com fog/fade). Densidade de cada ponto novo
 * recalculada da profundidade (lerp_vert). Limite honesto: o GS
 * continua Gouraud; subdividir so aproxima o por-pixel do DS.
 * Fase 10: limiar 3 -> 1,5/127 e aresta minima 10 -> 6 px.
 * Fase 11 frente B: erro EXATO por aresta (fog_edge_error; o
 * estimador amostrado subestimava ate 26,8/127) e split na aresta
 * de maior erro, no ponto de TELA de maior desvio -- nao no meio
 * 3D da aresta mais longa. O meio 3D era o gargalo real: numa
 * aresta z=2->100 ele cai a 98% da tela rumo ao vertice longe, um
 * sub-tri continua com quase o mesmo erro e o orcamento de 1024
 * saturava nas pistas de fog de verdade (mansion: media 1024
 * splits/view, residuo exato 65/127; o 1,5/127 da fase 10 era so
 * a view do t00 forcado do host test). Split em s de tela vira
 * t de view por t=s*za/(zb*(1-s)+s*za). Tambem nao subdivide
 * tri fora da tela/sliver de clip (area <=8 px^2: erro so fora da
 * tela) e a profundidade vai a 16 com pilha explicita (tris
 * finos de raspao precisam de >12 niveis; com 12 o residuo da
 * mansion era 49,8, com 16 e 3,3 gastando +6 splits/view).
 * Medido (views nos EPOI, assets fase 10, antes->depois):
 * mansion subdiv media 1021->388 (max 882/1024), residuo exato
 * visivel 65,1->3,3/127, DMA max 303->256 KB; rainbow media
 * 116->33, residuo 19,6->2,6; old_choco 104->39, 8,2->1,5;
 * desert 7,4->4,3, 1,5->1,5; mini_stage2 media 340, residuo 1,5;
 * t00 forcado media 300->174, residuo 50,3->1,5. Limiar menor
 * (1,0) satura o orcamento e PIORA o maximo (mansion 37,4:
 * splits gastos nos primeiros tris famintos dos piores) -- 1,5
 * fica. Residuo restante: tris visiveis de area <=8 px^2 ou
 * aresta <=6 px (2,6 rainbow / 3,3 mansion) + quantizacao do F
 * u8 do GS (~0,25/127) + Gouraud em si: nao e o por-pixel do DS,
 * e o limite provado do GS com orcamento de DMA finito.
 * Fase 12 frente C (medido nas 5 pistas de fog, assets fase 11,
 * views nos EPOI com camera de corrida 11/5/8; mini_stage2 sem
 * EPOI usa grade 8x8 sobre os bounds): o gargalo nao era o
 * limiar, era a aresta minima de 6 px -- tri visivel de area
 * >8 px^2 com aresta maxima de 3-6 px nao partia e segurava o
 * residuo (mansion 6,4, rainbow 2,3, mini_stage2 6,5 nesta
 * camera). Aresta minima 3 px derruba os tres p/ 1,5 com
 * +0,1 subdiv/view de media. Profundidade 16->24 zera os
 * stop_depth (mansion olhando p/ tras/lado nos EPOI: residuo
 * 37,3->1,5, mesmo subdiv; pilha +0,9 KB de BSS). Com os dois,
 * o limiar pode descer p/ 1,1 sem saturar: residuo 1,1/127 nas
 * 5 pistas em corrida/intro/8 yaws por EPOI/fade do trovao
 * (ticks 80 e 85), stop_budget=stop_depth=0, subdiv maximo
 * 942/1024 (mansion yaws), DMA max 291 KB (rainbow yaws; base
 * 287). Custo corrida: mansion subdiv media 363->441, DMA
 * media 114->125 KB; mini_stage2 145->204, 74->82 KB; demais
 * +<=23 subdiv e +<=3 KB de DMA media. Reserva adaptativa
 * (orcamento <64: limiar x3; <32: x8) impede o colapso guloso
 * do limiar 1,0 (yaws mansion 35,7 sem reserva, 5,3 com a
 * reserva antiga <128; 1,1 com esta reserva = 1,1) sem custar
 * nada nas views normais (reserva larga demais, <128/x3,
 * piorava: 1,25 yaws 1,3->3,3). Rejeitados com medicao:
 * limiar 0,75 (satura, mansion corrida 10,1), area minima
 * menor/bypass p/ sliver de area <=8 px^2 (subdiv +38..+186
 * de media, satura em yaws, e o pior speck -- sliver diagonal
 * de 4-8 px^2 com erro ate 47/127 na mansion -- nao fecha:
 * cada split gera diagonal nova com erro parecido e a
 * profundidade acaba; quad-split no meio 3D e pior ainda,
 * subdiv media 791 e residuo 76,6). Residuo restante provado:
 * 1,1/127 em tri visivel de area >8 px^2 + speck de area
 * <=8 px^2 (ate 47/127 em <=8 px) + quantizacao do F u8
 * (~0,25/127). Nao e o por-pixel do DS; e o teto do GS com
 * DMA finito, agora medido no limite do orcamento.
 * Fase 17: vies minimax por triangulo (mesh_fog_tri_bias) --
 * o erro E=D-L e' uni-sinal no caso tipico, entao centrar os
 * extremos com sinal nas densidades emitidas corta o residuo
 * ~pela metade sem tri/DMA extra (vertices nao compartilhados
 * na lista). Limiar 1,1 -> 0,6/127 (residuo pos-vies) com o
 * mesmo custo medido nas 5 pistas (assets fase 16, views
 * EPOI corrida/intro/8 yaws): residuo 1,1 -> 0,6 nas 5;
 * mansion subdiv media 443->434, max 902->877, DMA media
 * 127->126 KB; desert/rainbow/old_choco/mini subdiv media
 * 13/35/61/232 -> 10/39/64/235, DMA media dentro de +-0,5 KB;
 * varreduras de aresta/view ~neutras (mansion 3013->2971;
 * demais +33..123), stop_budget=stop_depth=0 nas 5. O vies
 * tambem vale p/ o speck <=8 px^2 (nao medido: stats excluem)
 * e p/ o fade do trovao (mesma tabela/env). Resta: 0,6/127 +
 * speck + quantizacao do F u8 (~0,25/127). */
#ifndef FOG_SUBDIV_ERR
#define FOG_SUBDIV_ERR 0.6f
#endif
#ifndef FOG_SUBDIV_EDGE_PX
#define FOG_SUBDIV_EDGE_PX 3.0f
#endif
#ifndef FOG_SUBDIV_BUDGET
#define FOG_SUBDIV_BUDGET 1024
#endif
#ifndef FOG_SUBDIV_DEPTH
#define FOG_SUBDIV_DEPTH 24
#endif
#ifndef FOG_SUBDIV_AREA2
#define FOG_SUBDIV_AREA2 16.0f /* area of screen minima x2 (px^2) */
#endif
typedef struct { TVert tri[3]; u8 depth; } FogWork;
static FogWork s_fog_stack[FOG_SUBDIV_DEPTH + 2];
static void emit_tri(DrawCtx *d, const TVert tri0[3], int depth0)
{
    int sp = 0;
    memcpy(s_fog_stack[0].tri, tri0, sizeof(s_fog_stack[0].tri));
    s_fog_stack[0].depth = (u8)depth0;
    sp = 1;
    while (sp > 0) {
    TVert tri[3];
    int depth = s_fog_stack[--sp].depth;
    memcpy(tri, s_fog_stack[sp].tri, sizeof(tri));
    float fog_bias = 0.0f; /* phase 17: vies minimax deste tri */
    if (d->fog_gs && tri[0].fog_on && tri[1].fog_on &&
        tri[2].fog_on) {
        float dens[3] = { tri[0].fog_d, tri[1].fog_d, tri[2].fog_d };
        /* Atalho: tabela monotona (modos GX e fade sao) + densidades
         * exatas nos vertices => erro <= spread. Sem isso, todo tri
         * com fog pagaria a varredura de nos das 3 arestas. */
        float dmax = dens[0];
        float dmin = dens[0];
        for (int k = 1; k < 3; k++) {
            if (dens[k] > dmax) dmax = dens[k];
            if (dens[k] < dmin) dmin = dens[k];
        }
        float spread = dmax - dmin;
        float err = 0.0f, err_s = 0.5f;
        int ea = 0, eb = 1;
        if (!d->fog_mono || spread > FOG_SUBDIV_ERR) {
            /* Fase 17: extremos com sinal -> vies minimax
             * (mesh_fog_tri_bias); err vira o residuo POS-vies,
             * que e' o criterio de split e o residuo das stats.
             * O atalho spread<=limiar segue sem varredura: nele
             * |E|<=spread<=limiar ja sem vies. */
            float emin = 0.0f, emax = 0.0f, eabs = 0.0f;
            for (int k = 0; k < 3; k++) {
                int j = (k + 1) % 3;
                float es, lo, hi;
                float e = fog_edge_error(&s_env, tri[k].z, dens[k],
                                         tri[j].z, dens[j], &es,
                                         &lo, &hi);
                if (lo < emin) emin = lo;
                if (hi > emax) emax = hi;
                if (e > eabs) { eabs = e; err_s = es; ea = k; eb = j; }
            }
            fog_bias = (emax + emin) * 0.5f;
            if (fog_bias < -dmin) fog_bias = -dmin;
            if (fog_bias > 127.0f - dmax) fog_bias = 127.0f - dmax;
            float r1 = emax - fog_bias, r2 = emin - fog_bias;
            if (r1 < 0.0f) r1 = -r1;
            if (r2 < 0.0f) r2 = -r2;
            err = r1 > r2 ? r1 : r2;
        } else {
            err = spread; /* cap do error; residuo real <= this */
        }
        /* Reserva adaptativa (fase 12): com o orcamento quase no
         * fim, so erro grande parte -- sem isso os primeiros tris
         * famintos consomem tudo e um tri tardio de erro 35/127
         * fica inteiro (mansion yaws, limiar 1,0). */
        float thr = FOG_SUBDIV_ERR;
        if (d->subdiv_budget < 32) thr *= 8.0f;
        else if (d->subdiv_budget < 64) thr *= 3.0f;
        if (err > FOG_SUBDIV_ERR && d->stats &&
            (depth >= FOG_SUBDIV_DEPTH || d->subdiv_budget < 1)) {
            if (depth >= FOG_SUBDIV_DEPTH) d->stats->fog_stop_depth++;
            else d->stats->fog_stop_budget++;
        }
        if (depth < FOG_SUBDIV_DEPTH && d->subdiv_budget >= 1 &&
            err > thr) {
            float sx[3], sy[3], edge2 = 0.0f;
            for (int k = 0; k < 3; k++) {
                float iz = 1.0f / tri[k].z;
                sx[k] = d->focal_x * tri[k].x * iz;
                sy[k] = d->focal_y * tri[k].y * iz;
            }
            for (int k = 0; k < 3; k++) {
                int j = (k + 1) % 3;
                float ex = sx[k] - sx[j], ey = sy[k] - sy[j];
                float e2 = ex * ex + ey * ey;
                if (e2 > edge2) edge2 = e2;
            }
            /* Tri fora da tela ou sliver de area ~0 (clipado na
             * margem, ex. x=352 vertical na mansion) tem erro
             * grande so fora da tela: subdividir queimava orcamento
             * e profundidade sem mudar pixel visivel (fase 11). */
            float area2 = (sx[1] - sx[0]) * (sy[2] - sy[0]) -
                          (sx[2] - sx[0]) * (sy[1] - sy[0]);
            if (area2 < 0.0f) area2 = -area2;
            float bx0 = sx[0], bx1 = sx[0], by0 = sy[0], by1 = sy[0];
            for (int k = 1; k < 3; k++) {
                if (sx[k] < bx0) bx0 = sx[k];
                if (sx[k] > bx1) bx1 = sx[k];
                if (sy[k] < by0) by0 = sy[k];
                if (sy[k] > by1) by1 = sy[k];
            }
            int visible = bx1 > d->clip_cx0 - 8.0f &&
                          bx0 < d->clip_cx1 + 8.0f &&
                          by1 > -d->clip_cy1 - 8.0f &&
                          by0 < -d->clip_cy0 + 8.0f;
            if (visible && area2 > FOG_SUBDIV_AREA2 &&
                edge2 > FOG_SUBDIV_EDGE_PX * FOG_SUBDIV_EDGE_PX) {
                int ec = 3 - ea - eb;
                /* s* guloso perto da ponta gera filho 95/5 e a
                 * profundidade acaba sem o erro cair (medido:
                 * residuo 49,8 na mansion com clamp 0,05..0,95).
                 * Clamp 0,25..0,75 mantem o vies p/ o desvio e
                 * garante reducao geometrica por nivel. */
                float s = err_s;
                if (s < 0.25f) s = 0.25f;
                if (s > 0.75f) s = 0.75f;
                float za = tri[ea].z, zb = tri[eb].z;
                float t = s * za / (zb * (1.0f - s) + s * za);
                TVert mid;
                lerp_vert(&mid, &tri[ea], &tri[eb], t);
                d->subdiv_budget -= 1;
                if (d->stats) d->stats->fog_subdiv_tris += 1;
                /* empilha os 2 filhos (DFS; sp <= depth+2) */
                TVert sub[2][3] = {
                    { tri[ea], mid, tri[ec] },
                    { mid, tri[eb], tri[ec] } };
                for (int q = 1; q >= 0; q--) {
                    memcpy(s_fog_stack[sp].tri, sub[q],
                           sizeof(s_fog_stack[sp].tri));
                    s_fog_stack[sp].depth = (u8)(depth + 1);
                    sp++;
                }
                continue;
            }
            if (d->stats) d->stats->fog_stop_edge++;
        }
        if (d->stats) {
            /* Residuo so conta tri visivel com area > 8 px^2: erro
             * fora da tela / em sliver de clip nao e pixel errado
             * (fase 11). So paga as divisoes se for novo maximo. */
            u32 e10 = (u32)(err * 10.0f + 0.5f);
            if (e10 > d->stats->fog_max_err_x10) {
                float sx[3], sy[3];
                for (int k = 0; k < 3; k++) {
                    float iz = 1.0f / tri[k].z;
                    sx[k] = d->focal_x * tri[k].x * iz;
                    sy[k] = d->focal_y * tri[k].y * iz;
                }
                float area2 = (sx[1] - sx[0]) * (sy[2] - sy[0]) -
                              (sx[2] - sx[0]) * (sy[1] - sy[0]);
                if (area2 < 0.0f) area2 = -area2;
                float bx0 = sx[0], bx1 = sx[0], by0 = sy[0], by1 = sy[0];
                for (int k = 1; k < 3; k++) {
                    if (sx[k] < bx0) bx0 = sx[k];
                    if (sx[k] > bx1) bx1 = sx[k];
                    if (sy[k] < by0) by0 = sy[k];
                    if (sy[k] > by1) by1 = sy[k];
                }
                if (area2 > 16.0f && bx1 > d->clip_cx0 &&
                    bx0 < d->clip_cx1 && by1 > -d->clip_cy1 &&
                    by0 < -d->clip_cy0) {
                    d->stats->fog_max_err_x10 = e10;
                }
            }
        }
    }
    if (d->fog_gs && d->stats) d->stats->fog_tris++;
    emit_vertex(d, &tri[0], fog_bias);
    emit_vertex(d, &tri[1], fog_bias);
    emit_vertex(d, &tri[2], fog_bias);
    }
}

/* Fade fog (fase 8): espelho de gFadeFog* do race.c original.
 * built_level/full = o que o BuildFadeFog gravou por ultimo (o
 * DrawRace escreve esses registradores enquanto stepping, ou o
 * cheio quando mFadeFog muda p/ 1). */
static int s_fade_active, s_fade_stepping, s_fade_hold;
static int s_fade_remaining, s_fade_built_level, s_fade_full;
static MeshFogForce s_force;
static int s_force_valid;

static int mul_fixed12_rounded(int a, int b)
{ return (a * b + 2048) >> 12; } /* MUL_FIXED12_ROUNDED of the decomp. */

/* Substitui os parametros de fog de eff pelos do fade, a partir do
 * fog da pista em base (fog_on=0: pista sem fog, tabela achatada
 * desce p/ preto). Formulas do BuildFadeFog/StartFadeFog/DrawRace. */
static void fade_apply(MeshEnv *eff, const MeshEnv *base)
{
    eff->fog_on = 1;
    eff->fog_slope = base->fog_on ? base->fog_slope : 5;
    if (s_fade_full) { /* hold: table 72, color full (black), offset 0 */
        for (int i = 0; i < 32; i++) eff->fog_table[i] = 72;
        eff->fog_color[0] = eff->fog_color[1] = eff->fog_color[2] = 0;
        /* Alpha cheio = 31 (opaco), nao o gFadeFogFullAlpha=0 do
         * DS: la o passe opaco ignora o alpha do fog, aqui o GS
         * mistura com o clear e a pista virava translucida. */
        eff->fog_alpha = 31;
        eff->fog_offset = 0;
        return;
    }
    int level = s_fade_built_level;
    if (!base->fog_on) {
        for (int i = 0; i < 32; i++) eff->fog_table[i] = (u8)level;
        eff->fog_color[0] = eff->fog_color[1] = eff->fog_color[2] = 0;
        eff->fog_alpha = 31; /* opaque: see above */
        eff->fog_offset = 0;
        return;
    }
    int fade_w = 57 * level; /* MUL_FIXED12_ROUNDED(57, level<<12) */
    int course_w = 4096 - fade_w;
    int boost = mul_fixed12_rounded(fade_w, 72);
    for (int i = 0; i < 32; i++) {
        int v = mul_fixed12_rounded(base->fog_table[i], course_w) + boost;
        eff->fog_table[i] = (u8)(v < 0 ? 0 : v > 127 ? 127 : v);
    }
    /* Cor: original escala os canais 0..31 por course_w/4096; aqui a
     * mesma escala nos canais 0..128 do env (dif. <= 1 LSB). */
    for (int c = 0; c < 3; c++) {
        int v = mul_fixed12_rounded(base->fog_color[c], course_w);
        eff->fog_color[c] = (u8)(v < 0 ? 0 : v > 128 ? 128 : v);
    }
    /* alpha: interpola p/ 31 (opaque), not p/ o FullAlpha=0 */
    int al = mul_fixed12_rounded(course_w, base->fog_alpha) +
             mul_fixed12_rounded(fade_w, 31);
    eff->fog_alpha = (u8)(al < 0 ? 0 : al > 31 ? 31 : al);
    eff->fog_offset = mul_fixed12_rounded(course_w, base->fog_offset);
}

/* Ambiente DS (fase 6 etapa A): luzes/fog correntes. Com fade fog
 * ativo, os parametros de fog sao os do fade (fase 8). */
void mesh_set_env(const MeshEnv *env)
{
    if (env) {
        s_env = *env;
        s_env_on = 1;
        if (s_fade_active) fade_apply(&s_env, env);
        /* frente6: 1x por troca de env, nao 31 comparacoes por
         * mesh_draw (MapObj chama mesh_draw por instancia). */
        s_fog_mono = 1;
        if (s_env.fog_on)
            for (int i = 1; i < 32; i++)
                if (s_env.fog_table[i] < s_env.fog_table[i - 1])
                    s_fog_mono = 0;
    } else {
        s_env_on = 0;
        /* alpha_scale da corrida (caixa de item/fade) nao pode
         * vazar p/ o preview da selecao: boneco translucido ou
         * invisivel apos correr (revisao 2026-12-22). */
        s_env.alpha_scale = 0.0f;
        /* front 17: tinte also not vaza p/ outside of the race */
        s_env.tint[0] = s_env.tint[1] = s_env.tint[2] = 0;
    }
}
void mesh_env_set_alpha_scale(float scale)
{
    s_env.alpha_scale = scale;
}
void mesh_env_set_tint(int r, int g, int b)
{
    s_env.tint[0] = (u8)(r < 0 ? 0 : r > 255 ? 255 : r);
    s_env.tint[1] = (u8)(g < 0 ? 0 : g > 255 ? 255 : g);
    s_env.tint[2] = (u8)(b < 0 ? 0 : b > 255 ? 255 : b);
}

int mesh_env_fog_force(void)
{ return s_env_on ? s_env.fog_force : MESH_FOG_MATERIAL; }

void mesh_env_set_fog_force(int force)
{ if (s_env_on) s_env.fog_force = force; }

void mesh_fade_fog_start(void)
{
    s_fade_active = 1;
    s_fade_stepping = 0;
    s_fade_hold = 0;
    s_fade_remaining = 72;
    s_fade_built_level = 72;
    s_fade_full = 1; /* BuildFadeFog(72,1) + color full */
    if (s_force_valid) s_force.phase = 1;
}

int mesh_fade_fog_active(void) { return s_fade_active; }

int mesh_fade_fog_level(void)
{
    if (!s_fade_active) return 0;
    return s_fade_full ? 72 : s_fade_built_level;
}

/* UpdateRace: segura 72 updates, depois BuildFadeFog(remaining,0)
 * descendo de 4 em 4; no 0 encerra (kart fog=1, course/V pelo
 * SetCourseModelsFogEnableFlags(0) = fase 2 do forcamento). */
void mesh_fade_fog_tick(void)
{
    if (!s_fade_active) return;
    if (s_fade_stepping) {
        if (s_fade_remaining == 0) {
            s_fade_active = 0;
            s_fade_stepping = 0;
            if (s_force_valid) s_force.phase = 2;
        } else {
            s_fade_built_level = s_fade_remaining;
            s_fade_full = 0;
        }
        s_fade_remaining -= 4;
    } else if (++s_fade_hold >= 72) {
        s_fade_stepping = 1;
    }
}

/* Forcamento de fog (fase 7 frente C): espelho de
 * InitCourseModelsFogEnableFlags/SetCourseModelsFogEnableFlags
 * (course_models.c) + SetKartModelsFogEnable (karts.c) +
 * StartFadeFog/fim do fade (race.c). COURSE_IDs de race_setup_block.h:
 * mansion=18, desert=27, rainbow=29, mini_stage2=45. */
void mesh_fog_force_init(MeshFogForce *ff, int course_id)
{
    ff->course_id = course_id;
    ff->phase = 0;
    s_force = *ff; /* espelho p/ scene.c (course_V/kart) */
    s_force_valid = 1;
    /* InitRaceFog: fade zerado a each corrida. */
    s_fade_active = s_fade_stepping = s_fade_hold = 0;
    s_fade_remaining = s_fade_built_level = 72;
    s_fade_full = 1;
}
void mesh_fog_force_set_fade(MeshFogForce *ff, int fade_active)
{
    ff->phase = fade_active ? 1 : 2;
    if (s_force_valid && s_force.course_id == ff->course_id)
        s_force.phase = ff->phase;
}
int mesh_fog_force_course(const MeshFogForce *ff, int is_v)
{
    int restore_course = ff->course_id == 18 || ff->course_id == 27 ||
                         ff->course_id == 45;
    int restore_v = ff->course_id == 29;
    if (ff->phase == 1) return MESH_FOG_FORCE_ON; /* StartFadeFog */
    if (!is_v)
        return restore_course ? MESH_FOG_MATERIAL : MESH_FOG_FORCE_ON;
    if (ff->phase == 2 && !restore_v)
        return MESH_FOG_FORCE_OFF; /* Set...(0): V nao-rainbow apaga */
    return MESH_FOG_MATERIAL;
}
int mesh_fog_force_kart(const MeshFogForce *ff)
{
    if (ff->phase == 1) return MESH_FOG_FORCE_OFF;
    if (ff->phase == 2) return MESH_FOG_FORCE_ON;
    return MESH_FOG_MATERIAL;
}
int mesh_fog_force_current_course(int is_v)
{
    return s_force_valid ? mesh_fog_force_course(&s_force, is_v)
                         : MESH_FOG_MATERIAL;
}
int mesh_fog_force_current_kart(void)
{
    return s_force_valid ? mesh_fog_force_kart(&s_force)
                         : MESH_FOG_MATERIAL;
}

/* Densidade GX: x = (8*z - offset) / 2^(10-slope), interpolada entre
 * entradas da tabela; x<=0 -> tabela[0], x>=31 -> tabela[31]. O 8*z e o
 * depth W de 15 bits em 12.3; o shift invertido (10-slope) e o do
 * registrador DISP3DCNT (fog shift maior = tabela mais densa no espaco).
 * Prova nos valores do STAG: rainbow (offset 800=100 unid., slope 6)
 * comeca em 100 e satura em 164 ~ far 162; mansion (25, slope 5) satura
 * em ~127; desert (0, slope 2) so chega a indice 7 em 224 unid. (haze
 * distante); old_choco_64 (50, slope 5) satura em ~130 < far 150;
 * mini_stage2 (50, slope 6) satura em ~68 (arena de ~124 de largura). */
float mesh_fog_density(const MeshEnv *env, float z)
{
    int slope = env->fog_slope;
    if (slope < 0) slope = 0;
    if (slope > 10) slope = 10;
    float x = (8.0f * z - (float)env->fog_offset) /
              (float)(1 << (10 - slope));
    if (x <= 0.0f) return env->fog_table[0];
    if (x >= 31.0f) return env->fog_table[31];
    int i = (int)x;
    float f = x - (float)i;
    return env->fog_table[i] + (env->fog_table[i + 1] - env->fog_table[i]) * f;
}

/* Contexto de transformacao por range (fase 6): material DS + modelo
 * (p/ normal mundo e delta de no) + direcao p/ a camera em mundo
 * (specular GX: olho na direcao -fwd; fase 7). ex=NULL = fase 5 puro. */
typedef struct {
    const Mesh *mesh;
    const MeshMat34 *model;
    const MeshRangeEx *ex;
    float eye_dir[3];
    int defer_shade; /* soup: shade only after frustum/backface (frente6) */
} XformCtx;

/* Shade de 1 vertice ja posicionado: UV (anim), cor (anim/seed),
 * iluminacao GX por normal e densidade de fog. Separado do
 * transform (frente6): no caminho soup o mesh_draw so chama isto
 * p/ triangulo que passou frustum+backface -- antes todo vertice
 * de chunk visivel pagava sqrt da normal + luzes + fog, inclusive
 * os ~40% de tris de kart descartados por backface e os tris de
 * pista fora do frustum dentro de chunk visivel. Saida identica:
 * shade nao alimenta nenhum teste de culling (so posicao alimenta).
 * No caminho com cache (mesh nao-soup) o transform chama na hora,
 * p/ o vertice cacheado continuar completo. */
static void shade_vert(const MeshVertex *sv, TVert *v,
                       const XformCtx *xc, u32 idx)
{
    const Mesh *mesh = xc ? xc->mesh : NULL;
    v->u = sv->u * (1.0f / 16.0f);
    v->v = sv->v * (1.0f / 16.0f);
    v->r = sv->r; v->g = sv->g; v->b = sv->b; v->a = sv->a;
    v->fog_on = 0; v->fog_d = 0.0f;
    const MeshRangeEx *ex = xc ? xc->ex : NULL;
    if (ex) {
        if (ex->has_uv_anim) {
            float u = ex->uv_mat[0]*v->u + ex->uv_mat[1]*v->v + ex->uv_mat[4];
            float w = ex->uv_mat[2]*v->u + ex->uv_mat[3]*v->v + ex->uv_mat[5];
            v->u = u; v->v = w;
        }
        /* NSBMA (has_col_anim): diffuse/ambient/specular/emission ja
         * vieram animados no ex. O alpha do material e diffuse[3].
         * Sem luz, o diffuse animado e a cor do vertice (seed do
         * DIF_AMB bit15, presente em toda a ROM) -- nao um tinte sobre
         * a cor assada. Com luz, entra na formula GX abaixo. */
        if (ex->has_col_anim) {
            v->a = ex->diffuse[3];
            if (!ex->lights && !ex->dif_amb_no_vtx) {
                v->r = ex->diffuse[0];
                v->g = ex->diffuse[1];
                v->b = ex->diffuse[2];
            }
        } else if (!ex->lights && !ex->dif_amb_no_vtx &&
                   (sv->flags & MESH_VERT_NO_COLOR)) {
            /* Without COLOR in the DL e without light: vale o seed diffuse. */
            v->r = ex->diffuse[0];
            v->g = ex->diffuse[1];
            v->b = ex->diffuse[2];
        }
        /* Iluminacao DS por normais (GX, comando NORMAL): a cor do
         * vertice e SUBSTITUIDA por
         *   emissao + soma_luzes_habilitadas cor_luz *
         *     (ambiente + diffuse*max(0,-dot(n,dir))
         *      + specular*shininess_level)
         * com teto por canal. NAO multiplica a cor do vertice: o bit15
         * do DIF_AMB so semeia a cor antes da DL (default se nao houver
         * NORMAL/COLOR); quem tem COLOR depois do NORMAL mantem a cor
         * (MESH_VERT_COLOR_CMD). Ambiente e POR LUZ (antes somavamos 1x).
         * Nos materiais iluminados da corrida ambient=emission=specular=0
         * e diffuse branco/cinza, entao kart/piloto nao mudam; MapObj
         * com ambient/emission agora bate com o GX. */
        if (s_env_on && s_env.lights_on && ex->lights && mesh->normals &&
            !(sv->flags & MESH_VERT_COLOR_CMD)) {
            const s8 *nq = &mesh->normals[idx * 3];
            float nx = nq[0] * (1.0f / 127.0f);
            float ny = nq[1] * (1.0f / 127.0f);
            float nz = nq[2] * (1.0f / 127.0f);
            if (mesh->vert_nodes && mesh->node_mats) {
                int node = mesh->vert_nodes[idx] - 1;
                if (node >= 0 && node < mesh->node_count) {
                    const MeshMat34 *dm = &mesh->node_mats[node];
                    float tx = dm->m[0][0]*nx + dm->m[0][1]*ny + dm->m[0][2]*nz;
                    float ty = dm->m[1][0]*nx + dm->m[1][1]*ny + dm->m[1][2]*nz;
                    float tz = dm->m[2][0]*nx + dm->m[2][1]*ny + dm->m[2][2]*nz;
                    nx = tx; ny = ty; nz = tz;
                }
            }
            const MeshMat34 *mo = xc->model;
            float wx = mo->m[0][0]*nx + mo->m[0][1]*ny + mo->m[0][2]*nz;
            float wy = mo->m[1][0]*nx + mo->m[1][1]*ny + mo->m[1][2]*nz;
            float wz = mo->m[2][0]*nx + mo->m[2][1]*ny + mo->m[2][2]*nz;
            float il = 1.0f / (sqrtf(wx*wx + wy*wy + wz*wz) + 1e-9f);
            wx *= il; wy *= il; wz *= il;
            float acc[3] = { ex->emission[0], ex->emission[1],
                             ex->emission[2] };
            for (int li = 0; li < 4; li++) {
                if (!(ex->lights & (1 << li))) continue;
                const float *ld = s_env.light_dir[li];
                float dif = -(wx*ld[0] + wy*ld[1] + wz*ld[2]);
                if (dif < 0.0f) dif = 0.0f;
                float sp = 0.0f;
                if (ex->specular[0] || ex->specular[1] || ex->specular[2]) {
                    /* GX: shininess_level =
                     * max(0, -dot(half, n))^2, half = normalize(dir_luz
                     * + dir_olho_view) com olho olhando -Z de view, ou
                     * seja -half = normalize(-dir_luz + p/ camera).
                     * Antes era ^4 com olho fixo (0,0,1) mundo. Com a
                     * tabela de shininess ligada (bit15), o nivel passa
                     * pela tabela do env (zerada no MKDS = sem specular;
                     * na ROM o bit15 e sempre 0 e specular so existe no
                     * boss_donketu). */
                    float hx = -ld[0] + xc->eye_dir[0];
                    float hy = -ld[1] + xc->eye_dir[1];
                    float hz = -ld[2] + xc->eye_dir[2];
                    float hl = 1.0f / (sqrtf(hx*hx + hy*hy + hz*hz) + 1e-9f);
                    sp = (wx*hx + wy*hy + wz*hz) * hl;
                    if (sp < 0.0f) sp = 0.0f;
                    sp *= sp;
                    if (ex->shininess) {
                        int si = (int)(sp * 127.0f);
                        if (si > 127) si = 127;
                        sp = s_env.shininess_table[si] / 255.0f;
                    }
                }
                for (int c = 0; c < 3; c++)
                    acc[c] += (s_env.light_color[li][c] / 128.0f) *
                              (ex->ambient[c] + ex->diffuse[c] * dif +
                               ex->specular[c] * sp);
            }
            u8 *oc[3] = { &v->r, &v->g, &v->b };
            for (int c = 0; c < 3; c++) {
                float val = acc[c];
                if (val > 128.0f) val = 128.0f;
                if (val < 0.0f) val = 0.0f;
                *oc[c] = (u8)val;
            }
        }
        /* Fog DS (fase 8): so a densidade GX por profundidade de
         * view (W) fica no vertice; a mistura de cor e do GS, pos-
         * textura (XYZF2/FOGCOL, ver emit_vertex/flush_out), e a de
         * alpha sai no emit. Flag efetiva: forcamento do env (por
         * modelo, ver MeshFogForce) ou flag do material. */
        v->fog_on = s_env_on && s_env.fog_on &&
            (s_env.fog_force == MESH_FOG_FORCE_ON ||
             (s_env.fog_force == MESH_FOG_MATERIAL && ex->fog));
        v->fog_d = v->fog_on ? mesh_fog_density(&s_env, v->z) : 0.0f;
    }
}

/* Transforma 1 vertice p/ view space (A = VM_rot*scale, t = VM*origin).
 * idx = indice do vertice (normal/no). Com animacao de no, a posicao
 * local (origin + q*scale) passa pela delta do no antes do modelo:
 * p_view = VM * delta * p_local = A' * q + t' montado por vertice. */
static void transform_vert(const float A[3][3], const float t[3],
                           const Planes *pl, const MeshVertex *sv, TVert *v,
                           const XformCtx *xc, u32 idx)
{
    float px = sv->x, py = sv->y, pz = sv->z;
    const Mesh *mesh = xc ? xc->mesh : NULL;
    if (mesh && mesh->vert_nodes && mesh->node_mats) {
        int node = mesh->vert_nodes[idx] - 1;
        if (node >= 0 && node < mesh->node_count) {
            const MeshMat34 *dm = &mesh->node_mats[node];
            float lx = mesh->origin[0] + px * mesh->scale;
            float ly = mesh->origin[1] + py * mesh->scale;
            float lz = mesh->origin[2] + pz * mesh->scale;
            float wx = dm->m[0][0]*lx + dm->m[0][1]*ly + dm->m[0][2]*lz + dm->m[0][3];
            float wy = dm->m[1][0]*lx + dm->m[1][1]*ly + dm->m[1][2]*lz + dm->m[1][3];
            float wz = dm->m[2][0]*lx + dm->m[2][1]*ly + dm->m[2][2]*lz + dm->m[2][3];
            /* lap p/ espaco quantizado: A/t already incluem origin/scale */
            px = (wx - mesh->origin[0]) / mesh->scale;
            py = (wy - mesh->origin[1]) / mesh->scale;
            pz = (wz - mesh->origin[2]) / mesh->scale;
        }
    }
    v->x = A[0][0]*px + A[0][1]*py + A[0][2]*pz + t[0];
    v->y = A[1][0]*px + A[1][1]*py + A[1][2]*pz + t[1];
    v->z = A[2][0]*px + A[2][1]*py + A[2][2]*pz + t[2];
    v->fog_on = 0; v->fog_d = 0.0f;
    if (!xc || !xc->defer_shade)
        shade_vert(sv, v, xc, idx);
    v->planes = plane_mask(pl, v);
}

float mesh_focal_y(const MeshCamera *cam)
{
    /* frente6: cache do ultimo (fov,altura). mesh_draw e o culling
     * de MapObj chamam focal_x/focal_y por instancia -- era 2x tanf
     * por chamada com os mesmos valores a corrida inteira. Mesmo
     * resultado float (tanf deterministico p/ a mesma entrada). */
    static float c_fov, c_val;
    static int c_h;
    if (cam->fov_y_deg == c_fov && cam->height == c_h && c_h > 0)
        return c_val;
    c_fov = cam->fov_y_deg;
    c_h = cam->height;
    c_val = (cam->height * 0.5f) /
            tanf(cam->fov_y_deg * 0.5f * 3.14159265f / 180.0f);
    return c_val;
}
float mesh_focal_x(const MeshCamera *cam)
{
    if (cam->height <= 0) return mesh_focal_y(cam);
    return mesh_focal_y(cam) *
           ((float)cam->width / (float)cam->height) / (4.0f / 3.0f);
}

void mesh_draw(GSGLOBAL *gs, const Mesh *mesh, const MeshMat34 *model,
               const MeshCamera *cam, GSTEXTURE *textures, MeshStats *stats)
{
    if (!gs || !mesh || !model || !cam || !textures) return;
    MeshStats local;
    if (!stats) { memset(&local, 0, sizeof(local)); stats = &local; }

    /* VM = View * Model (view: lines right/up/fwd, t = -R * cam_pos) */
    float vm[3][4];
    const float *basis[3] = { cam->right, cam->up, cam->fwd };
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++)
            vm[r][c] = basis[r][0] * model->m[0][c]
                     + basis[r][1] * model->m[1][c]
                     + basis[r][2] * model->m[2][c];
        float mc[3] = { model->m[0][3] - cam->pos[0],
                        model->m[1][3] - cam->pos[1],
                        model->m[2][3] - cam->pos[2] };
        vm[r][3] = dot3(basis[r], mc);
    }
    /* A = VM_rot * scale ; t = VM * origin */
    float A[3][3], t[3];
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) A[r][c] = vm[r][c] * mesh->scale;
        t[r] = vm[r][0] * mesh->origin[0] + vm[r][1] * mesh->origin[1]
             + vm[r][2] * mesh->origin[2] + vm[r][3];
    }
    /* Scale do model (p/ radius of the chunks): larger norma of coluna. */
    float model_scale = 0.0f;
    for (int c = 0; c < 3; c++) {
        float l = model->m[0][c]*model->m[0][c]
                + model->m[1][c]*model->m[1][c]
                + model->m[2][c]*model->m[2][c];
        if (l > model_scale) model_scale = l;
    }
    model_scale = sqrtf(model_scale);

    DrawCtx d;
    memset(&d, 0, sizeof(d));
    d.gs = gs;
    d.stats = stats;
    d.subdiv_budget = FOG_SUBDIV_BUDGET;
    d.fog_mono = s_fog_mono; /* calculado no mesh_set_env */
    d.cx = cam->center_x > 0.0f ? cam->center_x : cam->width * 0.5f;
    d.cy = cam->center_y > 0.0f ? cam->center_y : cam->height * 0.5f;
    d.focal_y = mesh_focal_y(cam);
    d.focal_x = mesh_focal_x(cam);
    d.near_z = cam->near_z;

    /* Rectangle of clip (preview) or screen whole c/ margem. */
    int has_clip = cam->clip_x1 > cam->clip_x0 && cam->clip_y1 > cam->clip_y0;
    float clip_x0 = has_clip ? cam->clip_x0 : 0.0f;
    float clip_x1 = has_clip ? cam->clip_x1 : (float)cam->width;
    float clip_y0 = has_clip ? cam->clip_y0 : 0.0f;
    float clip_y1 = has_clip ? cam->clip_y1 : (float)cam->height;
    float margin = has_clip ? 0.0f : CLIP_MARGIN_PX;
    d.clip_cx0 = clip_x0 - d.cx; d.clip_cx1 = clip_x1 - d.cx;
    d.clip_cy0 = clip_y0 - d.cy; d.clip_cy1 = clip_y1 - d.cy;

    Planes pl;
    pl.near_z = cam->near_z;
    pl.far_z = cam->far_z;
    pl.rx = (clip_x1 + margin - d.cx) / d.focal_x;
    pl.lx = (d.cx - clip_x0 + margin) / d.focal_x;
    pl.ty = (d.cy - clip_y0 + margin) / d.focal_y;
    pl.by = (clip_y1 + margin - d.cy) / d.focal_y;
    /* Normalizadores p/ distance esfera-plano. */
    float inv_rx = 1.0f / sqrtf(pl.rx*pl.rx + 1.0f);
    float inv_lx = 1.0f / sqrtf(pl.lx*pl.lx + 1.0f);
    float inv_ty = 1.0f / sqrtf(pl.ty*pl.ty + 1.0f);
    float inv_by = 1.0f / sqrtf(pl.by*pl.by + 1.0f);

    /* Cull do model whole by the bbox (8 cantos, 1 passada). */
    {
        u8 or_mask = 0;
        for (int i = 0; i < 8; i++) {
            float corner[3] = {
                (i & 1) ? mesh->bbox_max[0] : mesh->bbox_min[0],
                (i & 2) ? mesh->bbox_max[1] : mesh->bbox_min[1],
                (i & 4) ? mesh->bbox_max[2] : mesh->bbox_min[2] };
            TVert v;
            v.x = vm[0][0]*corner[0] + vm[0][1]*corner[1] + vm[0][2]*corner[2] + vm[0][3];
            v.y = vm[1][0]*corner[0] + vm[1][1]*corner[1] + vm[1][2]*corner[2] + vm[1][3];
            v.z = vm[2][0]*corner[0] + vm[2][1]*corner[1] + vm[2][2]*corner[2] + vm[2][3];
            or_mask |= plane_mask(&pl, &v);
        }
        if (or_mask != (PL_ALL_CLIP | PL_FAR)) {
            stats->tris_in += mesh->index_count / 3;
            stats->tris_frustum_culled += mesh->index_count / 3;
            return;
        }
    }

    /* Cache sob demanda (mesh nao-soup): so transforma vertice de
     * chunk visivel. Soup (cena): transforma direto no triangulo. */
    int use_cache = !mesh->soup && mesh->vertex_count <= CACHE_VERTS;
    if (use_cache) {
        if (++s_cache_gen == 0) {
            memset(s_cache_stamp, 0, sizeof(s_cache_stamp));
            s_cache_gen = 1;
        }
    }

    u32 item_count = mesh->chunks ? mesh->chunk_count : mesh->range_count;
    int test_on = 0; /* ATE desligado na entrada (gsKit init; e este
                        funcao sempre restaura desligado na saida) */
    int clamp_state = 0; /* 0=repeat/repeat (init do main) */
    (void)clamp_state;   /* host shim not has gs->Clamp */
    u32 cur_range = 0xFFFFFFFFu;
    int cutout = 0, no_cull = 0;
    XformCtx xc;
    xc.mesh = mesh; xc.model = model; xc.ex = NULL;
    xc.defer_shade = !use_cache; /* soup: shade pos-culling */
    xc.eye_dir[0] = -cam->fwd[0];
    xc.eye_dir[1] = -cam->fwd[1];
    xc.eye_dir[2] = -cam->fwd[2];
    /* Determinante negativo (Mirror geometrico: escala -1 em X) inverte
     * o winding aparente: o teste de backface troca de sinal. */
    float det = model->m[0][0] * (model->m[1][1]*model->m[2][2] -
                                  model->m[1][2]*model->m[2][1])
              - model->m[0][1] * (model->m[1][0]*model->m[2][2] -
                                  model->m[1][2]*model->m[2][0])
              + model->m[0][2] * (model->m[1][0]*model->m[2][1] -
                                  model->m[1][1]*model->m[2][0]);
    int flip_cull = det < 0.0f;

    for (u32 item = 0; item < item_count; item++) {
        u32 range_idx, index_start, index_count;
        float center[3], radius;
        if (mesh->chunks) {
            const MeshChunk *ch = &mesh->chunks[item];
            range_idx = ch->range_idx;
            index_start = ch->index_start;
            index_count = ch->index_count;
            center[0] = ch->center[0]; center[1] = ch->center[1];
            center[2] = ch->center[2]; radius = ch->radius * model_scale;
        } else {
            range_idx = item;
            index_start = mesh->ranges[item].index_start;
            index_count = mesh->ranges[item].index_count;
            for (int i = 0; i < 3; i++)
                center[i] = (mesh->bbox_min[i] + mesh->bbox_max[i]) * 0.5f;
            float dx = mesh->bbox_max[0] - mesh->bbox_min[0];
            float dy = mesh->bbox_max[1] - mesh->bbox_min[1];
            float dz = mesh->bbox_max[2] - mesh->bbox_min[2];
            radius = 0.5f * sqrtf(dx*dx + dy*dy + dz*dz) * model_scale;
        }
        if (index_count == 0) continue;
        stats->chunks_in++;

        /* Cull do chunk by the sphere (before of transformar nothing). */
        {
            float vx = vm[0][0]*center[0] + vm[0][1]*center[1]
                     + vm[0][2]*center[2] + vm[0][3];
            float vy = vm[1][0]*center[0] + vm[1][1]*center[1]
                     + vm[1][2]*center[2] + vm[1][3];
            float vz = vm[2][0]*center[0] + vm[2][1]*center[1]
                     + vm[2][2]*center[2] + vm[2][3];
            if (vz + radius < pl.near_z || vz - radius > pl.far_z ||
                (pl.rx * vz - vx) * inv_rx < -radius ||
                (pl.lx * vz + vx) * inv_lx < -radius ||
                (pl.ty * vz - vy) * inv_ty < -radius ||
                (pl.by * vz + vy) * inv_by < -radius) {
                stats->chunks_culled++;
                stats->tris_in += index_count / 3;
                stats->tris_frustum_culled += index_count / 3;
                continue;
            }
        }

        if (range_idx != cur_range) {
            /* Troca de range: flush + textura/estado novos. Ranges
             * vem agrupados opaco->cutout->alpha (scene_load), entao
             * o alpha test liga/desliga poucas vezes por modelo. */
            flush_out(&d);
            cur_range = range_idx;
            const MeshRange *range = &mesh->ranges[range_idx];
            xc.ex = mesh->range_ex ? &mesh->range_ex[range_idx] : NULL;
            /* Fog nativo do GS neste range (mesma condicao do
             * transform_vert; flush_out liga PRIM.FGE/FOGCOL). */
            d.fog_gs = xc.ex && s_env_on && s_env.fog_on &&
                (s_env.fog_force == MESH_FOG_FORCE_ON ||
                 (s_env.fog_force == MESH_FOG_MATERIAL && xc.ex->fog));
            d.tex = &textures[range->texture_id];
            d.inv_tex_w = 1.0f / (float)d.tex->Width;
            d.inv_tex_h = 1.0f / (float)d.tex->Height;
            stats->ranges_drawn++;
            cutout = (range->flags & MESH_RANGE_CUTOUT) != 0;
            no_cull = cutout || (range->flags & MESH_RANGE_NO_CULL) != 0;
            /* CORRECAO fase 5 (placas pretas): o gsKit monta o TEX0
             * com TCC = PrimAlphaEnable (verificado no ELF: campo
             * <<34). Com PrimAlphaEnable=OFF o alpha da textura e'
             * IGNORADO (TCC=0), o alpha test enxerga so o alpha do
             * vertice (128) e o texel transparente (RGB=0) passa
             * como placa preta. Cutout precisa PrimAlphaEnable=ON
             * (TCC=1, ABE=1) + alpha test: texel alpha 0 falha no
             * teste (AFAIL=KEEP), franja bilinear mistura suave. */
            gs->PrimAlphaEnable =
                (range->flags & (MESH_RANGE_ALPHA | MESH_RANGE_CUTOUT))
                ? GS_SETTING_ON : GS_SETTING_OFF;
            if (cutout && !test_on) {
                gs->Test->ATST = 5;   /* GEQUAL */
                gs->Test->AREF = 64;  /* half do alpha opaque (128) */
                gs->Test->AFAIL = 0;  /* KEEP: fail not grava nothing */
                gs->Test->DATE = 0;
                gsKit_set_test(gs, GS_ATEST_ON);
                test_on = 1;
            } else if (!cutout && test_on) {
                gsKit_set_test(gs, GS_ATEST_OFF);
                test_on = 0;
            }
#ifndef SHIM_GSKIT_H
            /* Clamp por eixo (wrap DS): gsKit_set_clamp com preset
             * 0xFF usa gs->Clamp->WMS/WMT como estao. */
            {
                int want = ((range->flags & MESH_RANGE_CLAMP_S) ? 1 : 0) |
                           ((range->flags & MESH_RANGE_CLAMP_T) ? 2 : 0);
                if (want != clamp_state) {
                    gs->Clamp->WMS = (want & 1) ? 1 : 0;
                    gs->Clamp->WMT = (want & 2) ? 1 : 0;
                    gs->Clamp->MINU = gs->Clamp->MAXU = 0;
                    gs->Clamp->MINV = gs->Clamp->MAXV = 0;
                    gsKit_set_clamp(gs, GS_CMODE_RESET);
                    clamp_state = want;
                }
            }
#endif
        }

        for (u32 ii = index_start; ii < index_start + index_count; ii += 3) {
            stats->tris_in++;
            TVert tri[3];
            for (int k = 0; k < 3; k++) {
                u16 idx = mesh->indices[ii + k];
                if (use_cache) {
                    if (s_cache_stamp[idx] != s_cache_gen) {
                        transform_vert(A, t, &pl, &mesh->vertices[idx],
                                       &s_cache[idx], &xc, idx);
                        s_cache_stamp[idx] = s_cache_gen;
                        stats->verts_transformed++;
                    }
                    tri[k] = s_cache[idx];
                } else {
                    transform_vert(A, t, &pl, &mesh->vertices[idx],
                                   &tri[k], &xc, idx);
                    stats->verts_transformed++;
                }
            }
            u8 or_m = tri[0].planes | tri[1].planes | tri[2].planes;
            if ((or_m & PL_ALL_CLIP) != PL_ALL_CLIP || !(or_m & PL_FAR)) {
                stats->tris_frustum_culled++;
                continue;
            }
            if (!no_cull) {
                /* View space e' LH (x dir, y cima, z frente): face
                 * visivel sse dot(cross(b-a, c-a), a) > 0. */
                float e1x = tri[1].x-tri[0].x, e1y = tri[1].y-tri[0].y,
                      e1z = tri[1].z-tri[0].z;
                float e2x = tri[2].x-tri[0].x, e2y = tri[2].y-tri[0].y,
                      e2z = tri[2].z-tri[0].z;
                float nx = e1y*e2z - e1z*e2y;
                float ny = e1z*e2x - e1x*e2z;
                float nz = e1x*e2y - e1y*e2x;
                float facing = nx*tri[0].x + ny*tri[0].y + nz*tri[0].z;
                if (flip_cull ? (facing >= 0.0f) : (facing <= 0.0f)) {
                    stats->tris_backface_culled++;
                    continue;
                }
            }
            if (xc.defer_shade)
                for (int k = 0; k < 3; k++) {
                    u16 idx = mesh->indices[ii + k];
                    shade_vert(&mesh->vertices[idx], &tri[k], &xc, idx);
                }
            u8 and_m = tri[0].planes & tri[1].planes & tri[2].planes;
            if ((and_m & PL_ALL_CLIP) == PL_ALL_CLIP) {
                emit_tri(&d, tri, 0);
            } else {
                stats->tris_clipped++;
                TVert poly[10];
                memcpy(poly, tri, sizeof(tri));
                int n = clip_polygon(&pl, poly, 3);
                for (int k = 1; k + 1 < n; k++) {
                    TVert fan[3] = { poly[0], poly[k], poly[k + 1] };
                    emit_tri(&d, fan, 0);
                }
            }
        }
    }
    flush_out(&d);
    if (test_on) gsKit_set_test(gs, GS_ATEST_OFF);
#ifndef SHIM_GSKIT_H
    if (clamp_state) {
        gs->Clamp->WMS = 0;
        gs->Clamp->WMT = 0;
        gsKit_set_clamp(gs, GS_CMODE_RESET);
    }
#endif
#ifndef SHIM_GSKIT_H
    gs->PrimFogEnable = GS_SETTING_OFF; /* HUD/menu without fog (phase 8) */
#endif
    gs->PrimAlphaEnable = GS_SETTING_ON; /* HUD lap a use alpha */
}
