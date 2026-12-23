/* scene.c - ver scene.h. Formato MK2M v1 documentado no cabecalho de
 * tools/extractor/converter.py (gerador). Leitura por offsets com
 * memcpy (sem depender de packing/alinhamento do EE). */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include "scene.h"

static u16 rd16(const u8 *p) { u16 v; memcpy(&v, p, 2); return v; }
static s16 rds16(const u8 *p) { s16 v; memcpy(&v, p, 2); return v; }
static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static float rdf32(const u8 *p) { float v; memcpy(&v, p, 4); return v; }

/* ---- chunks espaciais (phase 5, see mesh.h) ---- */
#define CHUNK_TRIS 16
static const MeshVertex *s_sort_verts;
static float s_sort_origin[3], s_sort_scale, s_sort_cell;
static float s_sort_minx, s_sort_minz;
static int tri_cell_key(u32 tri_start)
{
    float cx = 0.0f, cz = 0.0f;
    for (int k = 0; k < 3; k++) {
        cx += s_sort_origin[0] + s_sort_verts[tri_start + k].x * s_sort_scale;
        cz += s_sort_origin[2] + s_sort_verts[tri_start + k].z * s_sort_scale;
    }
    int ix = (int)((cx / 3.0f - s_sort_minx) / s_sort_cell);
    int iz = (int)((cz / 3.0f - s_sort_minz) / s_sort_cell);
    if (ix < 0) ix = 0;
    if (ix > 15) ix = 15;
    if (iz < 0) iz = 0;
    if (iz > 15) iz = 15;
    return ix + iz * 16;
}
static const u16 *s_sort_indices;
static int tri_cmp(const void *a, const void *b)
{
    u32 ta = *(const u32 *)a, tb = *(const u32 *)b;
    int ka = tri_cell_key(s_sort_indices[ta]);
    int kb = tri_cell_key(s_sort_indices[tb]);
    return (ka > kb) - (ka < kb);
}

/* Agrupa ranges opaco -> cutout -> alpha (estavel) p/ o alpha test
 * ligar/desligar poucas vezes, ordena os triangulos de cada range
 * por celula espacial e emite os chunks com esfera envolvente. */
static int build_chunks(SceneModel *sm)
{
    Mesh *mesh = &sm->mesh;
    /* particao stable by class */
    MeshRange *sorted = malloc((mesh->range_count ? mesh->range_count : 1) *
                               sizeof(MeshRange));
    if (!sorted) return -1;
    u32 out = 0;
    for (int cls = 0; cls < 3; cls++)
        for (u32 i = 0; i < mesh->range_count; i++) {
            int c = (mesh->ranges[i].flags & MESH_RANGE_ALPHA) ? 2
                  : (mesh->ranges[i].flags & MESH_RANGE_CUTOUT) ? 1 : 0;
            if (c == cls) sorted[out++] = mesh->ranges[i];
        }
    /* arrays paralelos (phase 6) permutam junto */
    {
        u32 *perm = malloc((mesh->range_count ? mesh->range_count : 1) *
                           sizeof(u32));
        if (!perm) { free(sorted); return -1; }
        u32 po = 0;
        for (int cls = 0; cls < 3; cls++)
            for (u32 i = 0; i < mesh->range_count; i++) {
                int c = (mesh->ranges[i].flags & MESH_RANGE_ALPHA) ? 2
                      : (mesh->ranges[i].flags & MESH_RANGE_CUTOUT) ? 1 : 0;
                if (c == cls) perm[po++] = i;
            }
        MeshRangeEx *ex2 = malloc((mesh->range_count ? mesh->range_count : 1) *
                                  sizeof(MeshRangeEx));
        int *mat2 = malloc((mesh->range_count ? mesh->range_count : 1) *
                           sizeof(int) * 3);
        if (!ex2 || !mat2) { free(perm); free(sorted); free(ex2); free(mat2); return -1; }
        for (u32 i = 0; i < mesh->range_count; i++) {
            ex2[i] = sm->range_ex[perm[i]];
            mat2[i] = sm->range_mat[perm[i]];
            mat2[mesh->range_count + i] = sm->range_tex_w[perm[i]];
            mat2[2 * mesh->range_count + i] = sm->range_tex_h[perm[i]];
        }
        memcpy(sm->range_ex, ex2, mesh->range_count * sizeof(MeshRangeEx));
        memcpy(sm->range_mat, mat2, mesh->range_count * sizeof(int));
        memcpy(sm->range_tex_w, mat2 + mesh->range_count,
               mesh->range_count * sizeof(int));
        memcpy(sm->range_tex_h, mat2 + 2 * mesh->range_count,
               mesh->range_count * sizeof(int));
        free(perm); free(ex2); free(mat2);
    }
    memcpy(sm->ranges, sorted, mesh->range_count * sizeof(MeshRange));
    free(sorted);

    u32 chunk_total = 0;
    for (u32 i = 0; i < mesh->range_count; i++) {
        u32 tris = mesh->ranges[i].index_count / 3;
        chunk_total += (tris + CHUNK_TRIS - 1) / CHUNK_TRIS;
    }
    sm->chunks = malloc((chunk_total ? chunk_total : 1) * sizeof(MeshChunk));
    if (!sm->chunks) return -1;

    float extent_x = mesh->bbox_max[0] - mesh->bbox_min[0];
    float extent_z = mesh->bbox_max[2] - mesh->bbox_min[2];
    float extent = extent_x > extent_z ? extent_x : extent_z;
    s_sort_verts = sm->verts;
    s_sort_indices = sm->indices;
    for (int i = 0; i < 3; i++) s_sort_origin[i] = mesh->origin[i];
    s_sort_scale = mesh->scale;
    s_sort_cell = extent > 0.0f ? extent / 20.0f : 1.0f;
    s_sort_minx = mesh->bbox_min[0];
    s_sort_minz = mesh->bbox_min[2];

    u32 ci = 0;
    for (u32 ri = 0; ri < mesh->range_count; ri++) {
        MeshRange *r = &sm->ranges[ri];
        u32 tris = r->index_count / 3;
        /* Ordena triangulos por celula (alpha mantem ordem do
         * arquivo: painter's algorithm do conversor). */
        if (tris >= 24 && !(r->flags & MESH_RANGE_ALPHA)) {
            u32 *order = malloc(tris * sizeof(u32));
            u16 *tmp = malloc(r->index_count * sizeof(u16));
            if (order && tmp) {
                for (u32 i = 0; i < tris; i++)
                    order[i] = r->index_start + i * 3;
                qsort(order, tris, sizeof(u32), tri_cmp);
                for (u32 i = 0; i < tris; i++)
                    memcpy(&tmp[i * 3], &sm->indices[order[i]],
                           3 * sizeof(u16));
                memcpy(&sm->indices[r->index_start], tmp,
                       r->index_count * sizeof(u16));
            }
            free(order);
            free(tmp);
        }
        for (u32 start = 0; start < tris; start += CHUNK_TRIS) {
            u32 n = tris - start;
            if (n > CHUNK_TRIS) n = CHUNK_TRIS;
            MeshChunk *ch = &sm->chunks[ci++];
            ch->range_idx = ri;
            ch->index_start = r->index_start + start * 3;
            ch->index_count = n * 3;
            float mn[3] = { 1e30f, 1e30f, 1e30f };
            float mx[3] = { -1e30f, -1e30f, -1e30f };
            for (u32 vi = 0; vi < n * 3; vi++) {
                const MeshVertex *v =
                    &sm->verts[sm->indices[ch->index_start + vi]];
                float p[3] = {
                    mesh->origin[0] + v->x * mesh->scale,
                    mesh->origin[1] + v->y * mesh->scale,
                    mesh->origin[2] + v->z * mesh->scale };
                for (int a = 0; a < 3; a++) {
                    if (p[a] < mn[a]) mn[a] = p[a];
                    if (p[a] > mx[a]) mx[a] = p[a];
                }
            }
            float dx = mx[0] - mn[0], dy = mx[1] - mn[1],
                  dz = mx[2] - mn[2];
            for (int a = 0; a < 3; a++)
                ch->center[a] = (mn[a] + mx[a]) * 0.5f;
            ch->radius = 0.5f * sqrtf(dx*dx + dy*dy + dz*dz);
            if (ch->radius < 0.01f) ch->radius = 0.01f;
        }
    }
    mesh->chunks = sm->chunks;
    mesh->chunk_count = ci;
    mesh->soup = 1;
    return 0;
}

#define HDR_SIZE 64
#define MODEL_SIZE 80
#define MAT_SIZE 40
#define BATCH_SIZE 16
#define TEX_SIZE 48
#define VERT_SIZE 24

/* ---- DS flip (mirror) UV subdivision ----
 * The GS has no mirror wrap, so scene_load folds flip-axis UVs
 * into [0,1] per vertex (triangular wave). Folding only the
 * endpoints collapses a triangle that crosses an integer UV
 * boundary: the Airship mole (kind 423 cover/poo/hole) quad has
 * u 0..2 / v 0..2, both ends fold to 0, and the whole quad
 * sampled texel (0,0) -- transparent, invisible mole. Fix:
 * clip such triangles against every integer line u=k / v=k in
 * the flip axes (Sutherland-Hodgman, interpolating position,
 * UV, color and normal), then fan-triangulate; the inserted
 * vertex at u=1/v=1 folds to 1 and each piece interpolates
 * inside one mirror period, exactly like DS per-pixel mirror.
 * Scope cap: only when the flip-axis span is <= 2 (one mirror
 * period, the prop/character case). Wider spans are tiling
 * planes (ground repeat 4x-12x); subdividing those measured
 * 5,958 -> 53,016 verts on x03 donkey_course, so they keep the
 * legacy endpoint fold (no worse than before this fix). */
typedef struct {
    float x, y, z, u, w;
    u8 r, g, b, a;
    s8 n[3];
    u8 node;
    u16 flags;
} FlipVert;

static FlipVert flip_lerp(const FlipVert *a, const FlipVert *b, float t)
{
    FlipVert o;
    o.x = a->x + (b->x - a->x) * t;
    o.y = a->y + (b->y - a->y) * t;
    o.z = a->z + (b->z - a->z) * t;
    o.u = a->u + (b->u - a->u) * t;
    o.w = a->w + (b->w - a->w) * t;
    o.r = (u8)(a->r + (b->r - a->r) * t + 0.5f);
    o.g = (u8)(a->g + (b->g - a->g) * t + 0.5f);
    o.b = (u8)(a->b + (b->b - a->b) * t + 0.5f);
    o.a = (u8)(a->a + (b->a - a->a) * t + 0.5f);
    for (int i = 0; i < 3; i++)
        o.n[i] = (s8)(a->n[i] + (b->n[i] - a->n[i]) * t);
    o.node = t < 0.5f ? a->node : b->node;
    o.flags = t < 0.5f ? a->flags : b->flags;
    return o;
}

/* Clip polygon against u<=k (axis 0) / w<=k (axis 1), or the
 * >= side when keep_le is 0. Returns vertex count (0 if empty
 * or degenerate); out must hold 12 verts. */
static int flip_clip(const FlipVert *in, int nin, int axis, float k,
                     int keep_le, FlipVert *out)
{
    int n = 0;
    if (nin < 3) return 0;
    const FlipVert *prev = &in[nin - 1];
    float pv = axis ? prev->w : prev->u;
    int pin = keep_le ? pv <= k : pv >= k;
    for (int i = 0; i < nin; i++) {
        const FlipVert *cur = &in[i];
        float cv = axis ? cur->w : cur->u;
        int cin = keep_le ? cv <= k : cv >= k;
        if (cin != pin) {
            float t = (k - pv) / (cv - pv);
            if (n >= 12) return 0;
            out[n++] = flip_lerp(prev, cur, t);
        }
        if (cin) {
            if (n >= 12) return 0;
            out[n++] = *cur;
        }
        prev = cur; pv = cv; pin = cin;
    }
    return n >= 3 ? n : 0;
}

#define FLIP_MAX_POLYS 16
/* Split tri at integer lines in flip axes. Fills polys/counts,
 * returns polygon count, or 0 to emit the triangle as-is (no
 * crossing, span over the cap, or scratch overflow). */
static int flip_split(const FlipVert tri[3], u8 wrap,
                      FlipVert polys[FLIP_MAX_POLYS][12],
                      int counts[FLIP_MAX_POLYS])
{
    int np = 1;
    memcpy(polys[0], tri, 3 * sizeof(FlipVert));
    counts[0] = 3;
    for (int axis = 0; axis < 2; axis++) {
        if (!(wrap & (axis ? 8 : 4))) continue;
        float lo = 1e30f, hi = -1e30f;
        for (int i = 0; i < 3; i++) {
            float v = axis ? tri[i].w : tri[i].u;
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        if (hi - lo > 2.001f) return 0; /* tiling plane: legacy */
        /* integer lines strictly inside (lo,hi) */
        for (int k = (int)floorf(lo) + 1; (float)k < hi; k++) {
            if ((float)k <= lo) continue;
            /* static: 6 KiB scratch, EE stack is small;
             * scene_load is not reentrant (see s_sort_*) */
            static FlipVert next[FLIP_MAX_POLYS][12];
            int ncounts[FLIP_MAX_POLYS], nnp = 0;
            for (int pi = 0; pi < np; pi++) {
                for (int side = 0; side < 2; side++) {
                    FlipVert out[12];
                    int c = flip_clip(polys[pi], counts[pi], axis,
                                      (float)k, side == 0, out);
                    if (!c) continue;
                    if (nnp >= FLIP_MAX_POLYS) return 0;
                    memcpy(next[nnp], out, c * sizeof(FlipVert));
                    ncounts[nnp++] = c;
                }
            }
            if (!nnp) return 0;
            memcpy(polys, next, sizeof(next));
            memcpy(counts, ncounts, sizeof(ncounts));
            np = nnp;
        }
    }
    return np > 1 ? np : 0;
}

/* Emit one (possibly interpolated) vertex, folding flip UVs.
 * Grows the model arrays (subdivision adds vertices); indices
 * stay sequential as before. Returns -1 on alloc failure or if
 * the u16 index space is exhausted. */
static int flip_emit(SceneModel *sm, u32 *out_v, u32 *cap,
                     const FlipVert *fv, u8 wrap, int tex_w, int tex_h)
{
    if (*out_v >= *cap) {
        u32 ncap = *cap ? *cap * 2 : 16;
        if (ncap > 65535) ncap = 65535;
        if (*out_v >= ncap) return -1;
        MeshVertex *nv = realloc(sm->verts, ncap * sizeof(MeshVertex));
        if (!nv) return -1;
        sm->verts = nv;
        u16 *ni = realloc(sm->indices, ncap * sizeof(u16));
        if (!ni) return -1;
        sm->indices = ni;
        s8 *nn = realloc(sm->normals, ncap * 3);
        if (!nn) return -1;
        sm->normals = nn;
        u8 *nd = realloc(sm->vert_nodes, ncap);
        if (!nd) return -1;
        sm->vert_nodes = nd;
        *cap = ncap;
    }
    u32 o_v = *out_v;
    MeshVertex *o = &sm->verts[o_v];
    float pos[3] = { fv->x, fv->y, fv->z };
    s16 *dst[3] = { &o->x, &o->y, &o->z };
    for (int i = 0; i < 3; i++) {
        int q = (int)(pos[i] + (pos[i] >= 0 ? 0.5f : -0.5f));
        if (q < -32768) q = -32768;
        if (q > 32767) q = 32767;
        *dst[i] = (s16)q;
    }
    /* uv normalized 4.12 -> texels*16 (mesh.c format). Snap
     * interpolated boundary verts to the exact integer so the
     * fold lands on texel edge 1.0, not 1.0-epsilon. */
    float u = fv->u, w = fv->w;
    float ru = floorf(u + 0.5f), rw = floorf(w + 0.5f);
    if (fabsf(u - ru) < 0.0001f) u = ru;
    if (fabsf(w - rw) < 0.0001f) w = rw;
    int iu = (int)(u * tex_w * 16.0f);
    int iw = (int)(w * tex_h * 16.0f);
    /* DS flip = mirror every period; GS only has repeat, so fold
     * (triangular wave). Subdivided pieces never cross an integer
     * line, so folding their endpoints is now exact. */
    if (wrap & 4) {
        int period = tex_w * 32;
        iu %= period; if (iu < 0) iu += period;
        if (iu > tex_w * 16) iu = period - iu;
    }
    if (wrap & 8) {
        int period = tex_h * 32;
        iw %= period; if (iw < 0) iw += period;
        if (iw > tex_h * 16) iw = period - iw;
    }
    if (iu < -32768) iu = -32768;
    if (iu > 32767) iu = 32767;
    if (iw < -32768) iw = -32768;
    if (iw > 32767) iw = 32767;
    o->u = (s16)iu;
    o->v = (s16)iw;
    o->r = fv->r; o->g = fv->g; o->b = fv->b; o->a = fv->a;
    o->flags = fv->flags;
    sm->normals[o_v * 3] = fv->n[0];
    sm->normals[o_v * 3 + 1] = fv->n[1];
    sm->normals[o_v * 3 + 2] = fv->n[2];
    sm->vert_nodes[o_v] = fv->node;
    sm->indices[o_v] = (u16)o_v;
    *out_v = o_v + 1;
    return 0;
}

int scene_load(Scene *sc, const void *bufv, u32 size)
{
    const u8 *buf = (const u8 *)bufv;
    memset(sc, 0, sizeof(*sc));
    if (!buf || size < HDR_SIZE) return -1;
    if (memcmp(buf, "MK2M", 4) != 0) return -2;
    int version = rd16(buf + 4);
    if (version != 1 && version != 2) return -3; /* version */
    u32 num_models = rd32(buf + 12);
    u32 num_materials = rd32(buf + 16);
    u32 num_batches = rd32(buf + 20);
    u32 num_textures = rd32(buf + 24);
    u32 ofs_models = rd32(buf + 36);
    u32 ofs_materials = rd32(buf + 40);
    u32 ofs_batches = rd32(buf + 44);
    u32 ofs_textures = rd32(buf + 48);
    u32 ofs_vertices = rd32(buf + 52);
    if (num_models == 0 || num_models > SCENE_MAX_MODELS) return -4;
    /* Bounds sem overflow de u32 (2026-12-22, trava na selecao):
     * offset+count*tamanho podia dar a volta e passar, e o preview
     * lia fora do buffer. Count tambem tem teto sadio. */
    if (num_materials > 4096 || num_batches > 65535 ||
        num_textures > 1024)
        return -4;
    if (ofs_models > size ||
        num_models * MODEL_SIZE > size - ofs_models) return -5;
    if (ofs_materials > size ||
        num_materials * MAT_SIZE > size - ofs_materials) return -6;
    if (ofs_batches > size ||
        num_batches * BATCH_SIZE > size - ofs_batches) return -7;
    if (ofs_textures > size ||
        num_textures * TEX_SIZE > size - ofs_textures) return -8;
    if (ofs_vertices > size) return -8;

    sc->textures = calloc(num_textures + 1, sizeof(GSTEXTURE));
    if (!sc->textures) return -9;
    sc->texture_count = (int)num_textures;

    /* Classe de alpha da textura (frente 20): 0=opaca, 1=cutout
     * (texel alpha 0, resto opaco: arvores/cercas, alpha test),
     * 2=semi (algum texel 0<alpha<128: A3I5/A5I3 agua/lava/seta --
     * no DS o alpha da textura mistura mesmo com material opaco,
     * entao o range vira ALPHA/blend, nao cutout: com AREF 64 os
     * texels semi sumiam). CLUT RGBA8888, alpha no byte 3. */
    u8 *tex_alpha_kind = calloc(num_textures ? num_textures : 1, 1);
    if (!tex_alpha_kind) return -9;
    for (u32 t = 0; t < num_textures; t++) {
        const u8 *tex = buf + ofs_textures + t * TEX_SIZE;
        u32 clut_off = rd32(tex + 32), clut_size = rd32(tex + 36);
        int tw = rd16(tex + 16), th = rd16(tex + 18);
        if (tw <= 0 || th <= 0 || tw > 1024 || th > 1024 ||
            (tw & (tw - 1)) || (th & (th - 1)) || tex[20] > 3) {
            free(tex_alpha_kind); return -10;
        }
        if (clut_off > size || clut_size > size - clut_off) {
            free(tex_alpha_kind); return -10;
        }
        if (tex[20] == 2 || tex[20] == 3) { /* CT32/CT16: alpha in the dados */
            u32 data_off = rd32(tex + 24), data_size = rd32(tex + 28);
            if (data_off > size || data_size > size - data_off) { free(tex_alpha_kind); return -10; }
            if (tex[20] == 3) { /* front 28: CT16, alpha = bit15 */
                for (u32 i = 1; i < data_size; i += 2)
                    if (!(buf[data_off + i] & 0x80)) {
                        tex_alpha_kind[t] = 1; break;
                    }
            } else for (u32 i = 3; i < data_size; i += 4) {
                u8 a = buf[data_off + i];
                if (a > 0 && a < 128) { tex_alpha_kind[t] = 2; break; }
                if (a == 0) tex_alpha_kind[t] = 1;
            }
        } else {
            /* So entradas de CLUT REALMENTE usadas pelos texels:
             * entradas nao usadas com alpha 0 marcavam textura opaca
             * como cutout (bug da fase 2). PSMT8: a CLUT do arquivo
             * ja vem em ordem CSM1 (conversor), entao o indice de
             * paleta i esta na posicao perm(i) do arquivo -- ler a
             * posicao i direto trocava 8-15<->16-23 e marcava 228
             * texturas opacas como cutout (culling desligado). */
            u32 data_off = rd32(tex + 24), data_size = rd32(tex + 28);
            if (data_off > size || data_size > size - data_off) { free(tex_alpha_kind); return -10; }
            u8 used[256];
            memset(used, 0, sizeof(used));
            if (tex[20] == 1) { /* PSMT4: 2 indices by byte */
                for (u32 i = 0; i < data_size; i++) {
                    used[buf[data_off + i] & 0xF] = 1;
                    used[buf[data_off + i] >> 4] = 1;
                }
            } else {            /* PSMT8 */
                for (u32 i = 0; i < data_size; i++)
                    used[buf[data_off + i]] = 1;
            }
            for (u32 i = 0; i < 256; i++) {
                if (!used[i]) continue;
                u32 j = tex[20] == 0
                    ? ((i & 0xE7u) | ((i & 0x08u) << 1) | ((i & 0x10u) >> 1))
                    : i; /* PSMT4: CLUT linear */
                if ((j + 1) * 4 > clut_size) continue;
                u8 a = buf[clut_off + j * 4 + 3];
                if (a > 0 && a < 128) { tex_alpha_kind[t] = 2; break; }
                if (a == 0) tex_alpha_kind[t] = 1;
            }
        }
    }

    int first_bounds = 1;
    for (u32 mi = 0; mi < num_models; mi++) {
        const u8 *m = buf + ofs_models + mi * MODEL_SIZE;
        SceneModel *sm = &sc->models[mi];
        memcpy(sm->name, m, 16);
        sm->name[16] = 0;
        u32 first_vertex = rd32(m + 16);
        u32 vertex_count = rd32(m + 20);
        sm->flags = rd32(m + 28);
        float origin[3], bmin[3], bmax[3];
        for (int i = 0; i < 3; i++) {
            origin[i] = rdf32(m + 32 + 4 * i);
            bmin[i] = rdf32(m + 48 + 4 * i);
            bmax[i] = rdf32(m + 60 + 4 * i);
        }
        float pos_scale = rdf32(m + 44);
        u32 first_batch = rd32(m + 72);
        u32 batch_count = rd32(m + 76);
        if (vertex_count == 0 || vertex_count > 65535) return -11;
        if (first_batch + batch_count > num_batches) return -12;
        if (first_vertex > 65535 ||
            (u64)ofs_vertices +
                (u64)(first_vertex + vertex_count) * VERT_SIZE > size)
            return -13;

        sm->verts = malloc(vertex_count * sizeof(MeshVertex));
        sm->indices = malloc(vertex_count * sizeof(u16));
        sm->ranges = malloc((batch_count ? batch_count : 1) * sizeof(MeshRange));
        sm->normals = malloc(vertex_count * 3);
        sm->vert_nodes = malloc(vertex_count);
        sm->range_ex = calloc(batch_count ? batch_count : 1, sizeof(MeshRangeEx));
        sm->range_mat = malloc((batch_count ? batch_count : 1) * sizeof(int));
        sm->range_tex_w = malloc((batch_count ? batch_count : 1) * sizeof(int));
        sm->range_tex_h = malloc((batch_count ? batch_count : 1) * sizeof(int));
        if (!sm->verts || !sm->indices || !sm->ranges || !sm->normals ||
            !sm->vert_nodes || !sm->range_ex || !sm->range_mat ||
            !sm->range_tex_w || !sm->range_tex_h) return -14;
        u32 vert_cap = vertex_count; /* grows with flip subdivision */

        /* Batches viram ranges; vertices sao reordenados por batch
         * (o MK2M ja agrupa por material, mas nao garantimos ordem). */
        u32 out_v = 0;
        for (u32 bi = 0; bi < batch_count; bi++) {
            const u8 *b = buf + ofs_batches + (first_batch + bi) * BATCH_SIZE;
            u16 mat_idx = rd16(b + 2);
            u32 b_first = rd32(b + 4);
            u32 b_count = rd32(b + 8);
            u32 b_flags = rd32(b + 12);
            if (mat_idx >= num_materials) return -15;
            /* Batch tem que caber nos vertices do modelo (antes
             * b_first gigante passava e lia fora do buffer). */
            if (b_count > vertex_count ||
                b_first < first_vertex ||
                b_first - first_vertex > vertex_count - b_count)
                return -16;
            const u8 *mat = buf + ofs_materials + mat_idx * MAT_SIZE;
            s16 tex_idx = rds16(mat + 16);
            u8 alpha = mat[18];
            u8 cull = mat[19];
            u8 wrap = mat[21]; /* bit0 repeat_s bit1 repeat_t
                                  bit2 flip_s bit3 flip_t (DS) */
            int tex_w = 1, tex_h = 1;
            if (tex_idx >= 0 && tex_idx < (s16)num_textures) {
                const u8 *tex = buf + ofs_textures + tex_idx * TEX_SIZE;
                tex_w = rd16(tex + 16);
                tex_h = rd16(tex + 18);
            }
            MeshRange *r = &sm->ranges[bi];
            r->index_start = out_v;
            r->index_count = b_count;
            r->texture_id = (tex_idx >= 0 && tex_idx < (s16)num_textures)
                ? (u16)tex_idx : (u16)num_textures; /* white */
            r->flags = 0;
            if (b_flags & 1 || alpha < 128 ||
                (tex_idx >= 0 && tex_idx < (s16)num_textures &&
                 tex_alpha_kind[tex_idx] == 2))
                r->flags |= MESH_RANGE_ALPHA;
            else if (tex_idx >= 0 && tex_idx < (s16)num_textures &&
                     tex_alpha_kind[tex_idx] == 1)
                r->flags |= MESH_RANGE_CUTOUT;
            if (cull == 0 || cull == 3) r->flags |= MESH_RANGE_NO_CULL;
            /* Wrap DS (fase 5): antes tudo era REPEAT no GS.
             * Material sem repeat (kart_body, sky em T) vazava a
             * textura pela borda; flip (mirror) o GS nao tem --
             * dobra o UV no vertice (onda triangular) abaixo. */
            if (!(wrap & 1)) r->flags |= MESH_RANGE_CLAMP_S;
            if (!(wrap & 2)) r->flags |= MESH_RANGE_CLAMP_T;
            r->sort_depth = 0.0f;
            /* material DS (fase 6): luzes/fog/poly_mode + cores.
             * Layout do material MK2M: +20 poly_mode, +22 lights,
             * +23 fog, +24 diffuse RGBA, +28 ambient RGBA, +36
             * specular555|shininess<<15|emission555<<16. */
            {
                MeshRangeEx *ex = &sm->range_ex[bi];
                ex->poly_mode = mat[20];
                ex->lights = mat[22];
                ex->fog = mat[23];
                for (int c = 0; c < 4; c++) {
                    ex->diffuse[c] = (u8)((mat[24 + c] * 128 + 127) / 255);
                    ex->ambient[c] = (u8)((mat[28 + c] * 128 + 127) / 255);
                }
                u32 spec_emi = rd32(mat + 36);
                u32 spec = spec_emi & 0x7fff, emi = (spec_emi >> 16) & 0x7fff;
                ex->specular[0] = (u8)((spec & 31) * 128 / 31);
                ex->specular[1] = (u8)(((spec >> 5) & 31) * 128 / 31);
                ex->specular[2] = (u8)(((spec >> 10) & 31) * 128 / 31);
                ex->specular[3] = 128;
                ex->emission[0] = (u8)((emi & 31) * 128 / 31);
                ex->emission[1] = (u8)(((emi >> 5) & 31) * 128 / 31);
                ex->emission[2] = (u8)(((emi >> 10) & 31) * 128 / 31);
                ex->emission[3] = 128;
                /* fase 7: shininess SPEC_EMI bit15; DIF_AMB bit15
                 * gravado no alpha do diffuse (255 = semeia) */
                ex->shininess = (u8)((spec_emi >> 15) & 1);
                ex->dif_amb_no_vtx = mat[27] == 0 ? 1 : 0;
                sm->range_mat[bi] = (int)mat_idx;
                sm->range_tex_w[bi] = tex_w;
                sm->range_tex_h[bi] = tex_h;
            }

            /* Emit triangles, subdividing flip-UV crossings (see
             * flip_split). Non-crossing triangles emit exactly as
             * before; a trailing partial triangle (b_count % 3,
             * not expected) emits verbatim. */
            for (u32 vi = 0; vi < b_count; ) {
                int nv = (b_count - vi >= 3) ? 3 : (int)(b_count - vi);
                FlipVert tri[3];
                for (int k = 0; k < nv; k++) {
                    const u8 *v = buf + ofs_vertices +
                        (b_first + vi + (u32)k) * VERT_SIZE;
                    FlipVert *fv = &tri[k];
                    /* qpos u16 -> s16 with source deslocada */
                    fv->x = (float)(s16)(rd16(v + 0) - 32768);
                    fv->y = (float)(s16)(rd16(v + 2) - 32768);
                    fv->z = (float)(s16)(rd16(v + 4) - 32768);
                    fv->u = rds16(v + 6) / 4096.0f;
                    fv->w = rds16(v + 8) / 4096.0f;
                    /* vertex color DS 0..255 -> GS 0..128 (128 =
                     * neutral; 255 must become 128, not 127) */
                    fv->r = (u8)((v[18] * 128 + 127) / 255);
                    fv->g = (u8)((v[19] * 128 + 127) / 255);
                    fv->b = (u8)((v[20] * 128 + 127) / 255);
                    fv->a = (u8)((v[21] * alpha + 127) / 255);
                    fv->flags = rd16(v + 22); /* COLOR/NORMAL */
                    fv->n[0] = (s8)v[10];
                    fv->n[1] = (s8)v[11];
                    fv->n[2] = (s8)v[12];
                    fv->node = v[13]; /* node+1 (phase 6) */
                }
                vi += (u32)nv;
                static FlipVert polys[FLIP_MAX_POLYS][12];
                static int counts[FLIP_MAX_POLYS];
                int np = nv == 3 && (wrap & 12)
                    ? flip_split(tri, wrap, polys, counts) : 0;
                if (!np) {
                    for (int k = 0; k < nv; k++)
                        if (flip_emit(sm, &out_v, &vert_cap, &tri[k],
                                      wrap, tex_w, tex_h) != 0)
                            return -14;
                } else {
                    for (int pi = 0; pi < np; pi++)
                        for (int k = 1; k + 1 < counts[pi]; k++) {
                            const FlipVert *fan[3] = {
                                &polys[pi][0], &polys[pi][k],
                                &polys[pi][k + 1] };
                            /* clipping at a vertex on the line
                             * yields degenerate fan tris; drop
                             * any with a repeated corner */
                            int degen = 0;
                            for (int a = 0; a < 3 && !degen; a++)
                                for (int b = a + 1; b < 3; b++)
                                    if (fan[a]->x == fan[b]->x &&
                                        fan[a]->y == fan[b]->y &&
                                        fan[a]->z == fan[b]->z &&
                                        fan[a]->u == fan[b]->u &&
                                        fan[a]->w == fan[b]->w)
                                        degen = 1;
                            if (degen) continue;
                            for (int j = 0; j < 3; j++)
                                if (flip_emit(sm, &out_v, &vert_cap,
                                              fan[j], wrap, tex_w,
                                              tex_h) != 0)
                                    return -14;
                        }
                }
            }
            r->index_count = out_v - r->index_start;
            /* Material "back only" (cull front): inverte o winding p/
             * o backface culling do renderer nao comer a face visivel. */
            if (cull == 2) {
                for (u32 i = r->index_start; i + 2 < r->index_start + r->index_count; i += 3) {
                    u16 tmp = sm->indices[i + 1];
                    sm->indices[i + 1] = sm->indices[i + 2];
                    sm->indices[i + 2] = tmp;
                }
            }
        }
        /* Emitted count: batches may cover only part of the file
         * vertices, and flip subdivision adds vertices. */
        vertex_count = out_v;

        Mesh *mesh = &sm->mesh;
        memset(mesh, 0, sizeof(*mesh));
        mesh->vertices = sm->verts;
        mesh->indices = sm->indices;
        mesh->ranges = sm->ranges;
        mesh->range_ex = sm->range_ex;
        mesh->normals = sm->normals;
        mesh->vert_nodes = sm->vert_nodes;
        mesh->vertex_count = vertex_count;
        mesh->index_count = vertex_count;
        mesh->range_count = batch_count;
        mesh->texture_count = num_textures;
        for (int i = 0; i < 3; i++) {
            mesh->origin[i] = origin[i] + 32768.0f * pos_scale;
            mesh->bbox_min[i] = bmin[i];
            mesh->bbox_max[i] = bmax[i];
        }
        mesh->scale = pos_scale;
        if (build_chunks(sm) != 0) return -17;
        /* Frente 10: centros das rodas do modelo kart_tire_* (no
         * por vertice 1..4) p/ giro/esterco em scene_draw_kart_ex2. */
        sm->tire_wheels = 0;
        if (strncmp(sm->name, "kart_tire_", 10) == 0) {
            float sum[4][3] = {{0}};
            int cnt[4] = {0};
            for (u32 vi = 0; vi < vertex_count; vi++) {
                int node = sm->vert_nodes[vi] - 1;
                if (node < 0 || node > 3) continue;
                sum[node][0] += mesh->origin[0] + sm->verts[vi].x * pos_scale;
                sum[node][1] += mesh->origin[1] + sm->verts[vi].y * pos_scale;
                sum[node][2] += mesh->origin[2] + sm->verts[vi].z * pos_scale;
                cnt[node]++;
            }
            for (int w = 0; w < 4; w++) {
                if (!cnt[w]) continue;
                for (int a = 0; a < 3; a++)
                    sm->tire_center[w][a] = sum[w][a] / cnt[w];
                if (w + 1 > sm->tire_wheels) sm->tire_wheels = w + 1;
            }
        }
        sc->total_tris += vertex_count / 3;

        if (!(sm->flags & 1) && !(sm->flags & 4)) { /* bounds without skybox/MapObj */
            if (first_bounds) {
                for (int i = 0; i < 3; i++) {
                    sc->bounds_min[i] = bmin[i];
                    sc->bounds_max[i] = bmax[i];
                }
                first_bounds = 0;
            } else {
                for (int i = 0; i < 3; i++) {
                    if (bmin[i] < sc->bounds_min[i]) sc->bounds_min[i] = bmin[i];
                    if (bmax[i] > sc->bounds_max[i]) sc->bounds_max[i] = bmax[i];
                }
            }
        }
    }
    free(tex_alpha_kind);
    if (version >= 2 && size >= 96) {
        u32 ofs_anim = rd32(buf + 64);
        u32 n_na = rd32(buf + 68), n_ma = rd32(buf + 72);
        if (n_na > SCENE_MAX_ANIMS) n_na = SCENE_MAX_ANIMS;
        if (n_ma > SCENE_MAX_ANIMS) n_ma = SCENE_MAX_ANIMS;
        for (u32 i = 0; i < n_na + n_ma; i++) {
            const u8 *rec = buf + ofs_anim + 32 * i;
            if (ofs_anim + 32 * (i + 1) > size) break;
            u32 f1 = rd32(rec + 16), f2 = rd32(rec + 20);
            u32 f3 = rd32(rec + 24), f4 = rd32(rec + 28);
            if (i < n_na) {
                SceneNodeAnim *na = &sc->node_anims[sc->node_anim_count];
                memcpy(na->name, rec, 16); na->name[16] = 0;
                na->frames = (int)f1; na->nodes = (int)f2;
                na->format = (int)f4; /* phase 11: 0=f32, 1=s16 */
                na->owned = 0;
                na->scale_rot = na->scale_trans = 1.0f;
                /* cap anti-overflow: larger anim real = 648f x 17 in the */
                if (f1 == 0 || f2 == 0 || f1 > 8192 || f2 > 256 ||
                    na->format > SCENE_ANIM_FMT_S16)
                    continue;
                u32 bytes = na->format == SCENE_ANIM_FMT_S16
                    ? 8 + f1 * f2 * 24 : f1 * f2 * 48;
                if (f3 > size || bytes > size - f3) continue;
                if (na->format == SCENE_ANIM_FMT_S16) {
                    na->scale_rot = rdf32(buf + f3);
                    na->scale_trans = rdf32(buf + f3 + 4);
                    if (!(na->scale_rot > 0.0f) ||
                        !(na->scale_trans > 0.0f))
                        continue;
                }
                /* Zero-copy (fase 11): o buf ja fica vivo p/ as
                 * texturas; duplicar os deltas em malloc custava
                 * ate +391 KB (iwante todas as animacoes). So copia
                 * se desalinhado p/ o acesso float/s16 do EE. */
                const u8 *src = buf + f3;
                u32 align = na->format == SCENE_ANIM_FMT_S16 ? 2 : 4;
                if (((unsigned long)src & (align - 1)) == 0) {
                    na->deltas = (float *)src;
                } else {
                    na->deltas = malloc(bytes);
                    if (!na->deltas) continue;
                    memcpy(na->deltas, src, bytes);
                    na->owned = 1;
                }
                sc->node_anim_count++;
            } else {
                SceneMatAnim *ma = &sc->mat_anims[sc->mat_anim_count];
                memcpy(ma->name, rec, 16); ma->name[16] = 0;
                ma->frames = (int)f1; ma->kind = (int)f2;
                ma->entries = (int)f3;
                u32 per = f2 == 0 ? 2 : f2 == 1 ? 24 : 16;
                u32 bytes = f3 * (4 + f1 * per);
                if (f4 + bytes > size) continue;
                ma->mat_idx = malloc((f3 ? f3 : 1) * sizeof(int));
                ma->data = malloc(bytes ? bytes : 4);
                if (!ma->mat_idx || !ma->data) continue;
                const u8 *cur = buf + f4;
                u8 *dst = ma->data;
                for (u32 e = 0; e < f3; e++) {
                    ma->mat_idx[e] = rd16(cur);
                    memcpy(dst, cur + 4, f1 * per);
                    dst += f1 * per;
                    cur += 4 + f1 * per;
                }
                sc->mat_anim_count++;
            }
        }
        /* Modelo com delta de no pode sair da bbox de repouso (contagem
         * escala, win pula): folga p/ o culling nao comer o modelo.
         * Fase 16 frente B: so modelo com vert_nodes (piloto/chefe/
         * MapObj com NSBCA); antes expandia TODOS, e com node_anim de
         * MapObj no bundle da pista isso inflava a bbox do
         * course_model/skybox (culling frouxo, raio de instancia
         * errado). Conversor so marca vert_nodes nos animados. */
        if (sc->node_anim_count > 0)
            for (u32 mi = 0; mi < num_models; mi++) {
                SceneModel *sm = &sc->models[mi];
                int animated = 0;
                for (u32 vi = 0; vi < sm->mesh.vertex_count; vi++)
                    if (sm->vert_nodes[vi]) { animated = 1; break; }
                if (!animated) continue;
                Mesh *mesh = &sm->mesh;
                for (int a = 0; a < 3; a++) {
                    float c = (mesh->bbox_min[a] + mesh->bbox_max[a]) * 0.5f;
                    float e = (mesh->bbox_max[a] - mesh->bbox_min[a]) * 1.5f + 1.0f;
                    mesh->bbox_min[a] = c - e;
                    mesh->bbox_max[a] = c + e;
                }
            }
    }
    sc->model_count = (int)num_models;
    sc->valid = 1;
    return 0;
}

/* Fase 15D (visual bugado no PS2 real): gsKit_vram_alloc devolve
 * 0 quando a VRAM (4 MB) estoura -- conferido no ELF: alinhamento
 * 256 p/ USERBUFFER, teto 0x400000, retorno 0 sem avancar o
 * ponteiro. Sem guarda, a textura ficava com Vram=0 = inicio do
 * framebuffer: amostragem de lixo na tela. Orcamento real em
 * 640x448: 2 framebuffers CT32 + Z16 = 2.867.200 B, sobram
 * 1.327.104 B p/ texturas. ATENCAO (frente 28): gsKit_texture_size
 * NAO e bytes crus, e footprint em blocos GS de 256 B com minimo
 * de pagina: PSMT8 32x32 = 8192 + CLUT 16x16 CT32 = 8192 (16 KB
 * p/ 1024 texels) e kart custava ~51 KB de VRAM, nao ~9,6 KB --
 * a corrida na pior pista estourava (~110% sem HUD/fonte) e a
 * guarda abaixo trocava textura tardia pela branca em silencio.
 * Frente 28 (upscale.py): formato de menor footprint
 * (CT16 gs_format=3 onde alpha binario, cor 555 do DS) + upscale-limpo
 * seletivo; pior corrida ~82% sem HUD/fonte. Bundles de menu
 * acumulados sem vram_clear ainda estouram
 * facil. Agora: branca sobe PRIMEIRO e textura que nao cabe vira
 * a branca (cor do vertice, degradacao localizada) com printf
 * nomeando quantas; nunca Vram=0 silencioso. */
#define VRAM_TOTAL_BYTES (4u * 1024u * 1024u)
static int vram_would_overflow(GSGLOBAL *gs, u32 bytes)
{
    u32 aligned = (bytes + 255u) & ~255u;
    return gs->CurrentPointer != 0 &&
           gs->CurrentPointer + aligned > VRAM_TOTAL_BYTES;
}

int scene_upload_textures(Scene *sc, GSGLOBAL *gs, const void *bufv)
{
    const u8 *buf = (const u8 *)bufv;
    if (!sc || !gs || !buf) return -1;
    u32 ofs_textures = rd32(buf + 48);
    u32 total = 0;
    int overflow = 0;
#ifndef SHIM_GSKIT_H
    /* Frente 28: CT16 expande alpha de 1 bit via TEXA (bit0->TA0,
     * bit1->TA1). Fixa TA0=0, AEM=0, TA1=128 (opaco GS) p/ nao
     * depender do reset/init: cutout AREF 64 e blend veem o mesmo
     * alpha 0/128 do CT32 antigo. Nao afeta CLUT/CT32. */
    {
        u64 *p_data = gsKit_heap_alloc(gs, 1, 16, GIF_AD);
        *p_data++ = GIF_TAG_AD(1);
        *p_data++ = GIF_AD;
        *p_data++ = GS_SETREG_TEXA(0, 0, 128);
        *p_data++ = GS_TEXA;
    }
#endif
    /* Textura branca 8x8 CT32 (material sem textura: cor do
     * vertice) PRIMEIRO: e' o fallback de overflow (fase 15D).
     * Branca de verdade: RGB 255 (modula vertice/128 sem
     * escurecer; 0x80808080 deixava material sem textura com
     * metade do brilho), alpha 128 (opaco GS). Bytes LE:
     * FF FF FF 80. */
    for (int i = 0; i < 64; i++) sc->white_data[i] = 0x80FFFFFFu;
    GSTEXTURE *wt = &sc->textures[sc->texture_count];
    memset(wt, 0, sizeof(*wt));
    wt->Width = 8; wt->Height = 8;
    wt->PSM = GS_PSM_CT32;
    wt->Filter = GS_FILTER_NEAREST;
    wt->Mem = sc->white_data;
    u32 wb = gsKit_texture_size(8, 8, GS_PSM_CT32);
    wt->Vram = vram_would_overflow(gs, wb) ? 0
        : gsKit_vram_alloc(gs, wb, GSKIT_ALLOC_USERBUFFER);
    if (wt->Vram) gsKit_texture_upload(gs, wt);
    total += wb;
    for (int t = 0; t < sc->texture_count; t++) {
        const u8 *tex = buf + ofs_textures + t * TEX_SIZE;
        int w = rd16(tex + 16), h = rd16(tex + 18);
        u8 gs_format = tex[20]; /* 0=PSMT8 1=PSMT4 2=CT32 3=CT16 (front 28) */
        u32 data_off = rd32(tex + 24);
        u32 clut_off = rd32(tex + 32);
        GSTEXTURE *gt = &sc->textures[t];
        memset(gt, 0, sizeof(*gt));
        gt->Width = w;
        gt->Height = h;
        gt->PSM = (gs_format == 1) ? GS_PSM_T4 : (gs_format == 2) ? GS_PSM_CT32
            : (gs_format == 3) ? GS_PSM_CT16 : GS_PSM_T8;
        gt->ClutPSM = GS_PSM_CT32;
        gt->ClutStorageMode = 0; /* CSM1: CLUT PSMT8 already comes swizzlada */
        gt->Filter = GS_FILTER_NEAREST; /* DS uses nearest: bilinear
            without mipmap borrava near e cintilava far (phase 14) */
        gt->Mem = (u32 *)(buf + data_off);
        gt->Clut = (u32 *)(buf + clut_off);
        u32 data_bytes = gsKit_texture_size(w, h, gt->PSM);
        u32 clut_bytes = (gt->PSM == GS_PSM_CT32 ||
                          gt->PSM == GS_PSM_CT16) ? 0
            : (gt->PSM == GS_PSM_T8)
            ? gsKit_texture_size(16, 16, GS_PSM_CT32)
            : gsKit_texture_size(8, 2, GS_PSM_CT32);
        if (vram_would_overflow(gs, data_bytes + clut_bytes)) {
            overflow++;
            *gt = *wt; /* white: never amostrar o framebuffer */
            continue;
        }
        gt->Vram = gsKit_vram_alloc(gs, data_bytes, GSKIT_ALLOC_USERBUFFER);
        gt->VramClut = clut_bytes
            ? gsKit_vram_alloc(gs, clut_bytes, GSKIT_ALLOC_USERBUFFER) : 0;
        if (!gt->Vram || (clut_bytes && !gt->VramClut)) {
            overflow++;
            *gt = *wt;
            continue;
        }
        gsKit_texture_upload(gs, gt);
        total += data_bytes + clut_bytes;
    }
    sc->vram_bytes = total;
    return overflow ? -overflow : (int)total;
}

void scene_draw(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                const MeshCamera *cam, MeshStats *stats)
{
    /* Skybox primeiro, depois o resto na ordem do arquivo
     * (opacos antes de translucidos dentro de cada modelo). */
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < sc->model_count; i++) {
            SceneModel *sm = &sc->models[i];
            int is_sky = (sm->flags & 1) != 0;
            if ((pass == 0) != is_sky)
                continue;
            /* MapObj (bit2): modelo em espaco local; instancias vem do
             * OBJI/NKM (fase 2). Desenhar na origem empilharia tudo no
             * centro da pista -- melhor nao desenhar nesta fase. */
            if (sm->flags & 4)
                continue;
            if (is_sky) {
                /* course_model_V (fase 8): forcamento de fog proprio,
                 * separado do course_model (Init/SetCourseModelsFog-
                 * EnableFlags). Antes o V herdava o do curso: em
                 * Rainbow o ceu inteiro era fogado (so o material
                 * fog_bg tem flag na ROM) e pos-trovao o V nao
                 * apagava fora de Rainbow. Restaura o force de quem
                 * chamou p/ os modelos seguintes. */
                int prev = mesh_env_fog_force();
                mesh_env_set_fog_force(mesh_fog_force_current_course(1));
                mesh_draw(gs, &sm->mesh, model, cam, sc->textures, stats);
                mesh_env_set_fog_force(prev);
            } else {
                mesh_draw(gs, &sm->mesh, model, cam, sc->textures, stats);
            }
        }
    }
}

static int name_contains_ci(const char *name, const char *sub)
{
    if (!sub || !sub[0]) return 1;
    for (const char *p = name; *p; p++) {
        const char *a = p, *b = sub;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca += 32;
            if (cb >= 'A' && cb <= 'Z') cb += 32;
            if (ca != cb) break;
            a++; b++;
        }
        if (!*b) return 1;
    }
    return 0;
}

static int name_equals_ci(const char *name, const char *want)
{
    while (*name && *want) {
        char a = *name, b = *want;
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return 0;
        name++; want++;
    }
    return *name == *want;
}

/* Fase 16 frente B: delta NSBCA por modelo. Convencao do conversor:
 * node_anim de MapObj tem o nome do modelo NSBMD. apply poe os deltas
 * do frame (loop) em mesh.node_mats; clear desfaz. Compartilhado por
 * scene_draw_node_anim e pelo desenho de instancias MapObj. */
static SceneNodeAnim *find_model_node_anim(Scene *sc, const char *model)
{
    /* Cache do ultimo (fps30): instancias do mesmo MapObj
     * repetem a busca por frame. Validado pelo nome. */
    static Scene *c_sc; static int c_idx = -1;
    if (c_sc == sc && c_idx >= 0 && c_idx < sc->node_anim_count &&
        name_equals_ci(sc->node_anims[c_idx].name, model))
        return &sc->node_anims[c_idx];
    for (int i = 0; i < sc->node_anim_count; i++)
        if (name_equals_ci(sc->node_anims[i].name, model)) {
            c_sc = sc; c_idx = i;
            return &sc->node_anims[i];
        }
    return NULL;
}

static void apply_node_anim(SceneModel *sm, SceneNodeAnim *na, int frame)
{
    if (!na || na->frames <= 0) return;
    int fr = frame % na->frames;
    if (fr < 0) fr += na->frames;
    if (na->format == SCENE_ANIM_FMT_S16) {
        /* Dequantiza o frame p/ scratch (nos <= 64; maior real
         * e iwante com 17). Custo: nodes*12 mults por desenho. */
        static MeshMat34 scratch[64];
        int nodes = na->nodes > 64 ? 64 : na->nodes;
        const s16 *q = (const s16 *)((const u8 *)na->deltas + 8) +
                       (u32)fr * na->nodes * 12;
        for (int n = 0; n < nodes; n++)
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++)
                    scratch[n].m[r][c] =
                        q[n * 12 + r * 4 + c] * na->scale_rot;
                scratch[n].m[r][3] =
                    q[n * 12 + r * 4 + 3] * na->scale_trans;
            }
        sm->mesh.node_mats = scratch;
        sm->mesh.node_count = nodes;
    } else {
        sm->mesh.node_mats = (const MeshMat34 *)
            (na->deltas + (u32)fr * na->nodes * 12);
        sm->mesh.node_count = na->nodes;
    }
}

static void clear_node_anim(SceneModel *sm)
{
    sm->mesh.node_mats = NULL;
    sm->mesh.node_count = 0;
}

/* Contador p/ scene_draw_mapobj_exact/instances (sem frame do
 * chamador): avanca 1 por chamada. So afeta modelo com NSBCA
 * assada; os 29 estaticos da fase 15 nao tem e nao mudam. */
static int mapobj_auto_frame;

static void draw_mapobj_instances_impl(Scene *sc, GSGLOBAL *gs,
                                 const MeshCamera *cam, MeshStats *stats,
                                 const char *model_name, int exact,
                                 const float *positions,
                                 const float *scales_xyz, int count,
                                 float scale)
{
    int frame = mapobj_auto_frame; mapobj_auto_frame += 2; /* fps30: render 30, anim 60 */
    for (int i = 0; i < sc->model_count; i++) {
        SceneModel *sm = &sc->models[i];
        if (!(sm->flags & 4)) continue;
        if (exact ? !name_equals_ci(sm->name, model_name)
                  : !name_contains_ci(sm->name, model_name))
            continue;
        /* Quad plano (CrossTree1: 10,5 x 20,25 x 0) = billboard no
         * DS; modelo com volume mantem orientacao propria. */
        float depth = sm->mesh.bbox_max[2] - sm->mesh.bbox_min[2];
        float width = sm->mesh.bbox_max[0] - sm->mesh.bbox_min[0];
        int billboard = depth < 0.05f * (width > 0.0f ? width : 1.0f);
        float radius = 0.5f * sqrtf(
            width * width +
            (sm->mesh.bbox_max[1] - sm->mesh.bbox_min[1]) *
            (sm->mesh.bbox_max[1] - sm->mesh.bbox_min[1]) +
            depth * depth);
        /* NSBCA assada do modelo (fase 16): mesmo frame p/ todas as
         * instancias, como o Draw<Kind> do DS sem fase por instancia
         * (chandelier/picture tem fase propria la; aqui e o relogio
         * comum -- documentado, nao e o estado por objeto). */
        apply_node_anim(sm, find_model_node_anim(sc, sm->name), frame);
        for (int j = 0; j < count; j++) {
            float px = positions[j * 3], py = positions[j * 3 + 1];
            float pz = positions[j * 3 + 2];
            float sx = scales_xyz ? scales_xyz[j * 3] * scale : scale;
            float sy = scales_xyz ? scales_xyz[j * 3 + 1] * scale : scale;
            float sz = scales_xyz ? scales_xyz[j * 3 + 2] * scale : scale;
            float dx = cam->pos[0] - px;
            float dy = cam->pos[1] - (py + (sm->mesh.bbox_max[1] +
                                            sm->mesh.bbox_min[1]) * 0.5f * sy);
            float dz = cam->pos[2] - pz;
            float dist2 = dx * dx + dz * dz;
            /* Distancia: arvore (20 unid. alta) a 320 unid. ainda
             * tem ~25 px de altura; alem disso nao vale o custo. */
            if (dist2 > 320.0f * 320.0f) continue;
            /* Frustum: centro da instancia na frente e dentro do
             * cone (margem = raio). Atras da camera nem chama
             * mesh_draw (antes chamava p/ todas as instancias). */
            float r = radius * (sy > sx ? sy : sx);
            float cz = -dx * cam->fwd[0] - dy * cam->fwd[1]
                     - dz * cam->fwd[2];
            if (cz < -r) continue;
            float cx = -dx * cam->right[0] - dy * cam->right[1]
                     - dz * cam->right[2];
            float cy = -dx * cam->up[0] - dy * cam->up[1]
                     - dz * cam->up[2];
            float tan_x = (cam->width * 0.5f + 32.0f) /
                          mesh_focal_x(cam);
            float tan_y = (cam->height * 0.5f + 32.0f) /
                          mesh_focal_y(cam);
            if (cz > 0.0f && (cx > tan_x * cz + r || cx < -tan_x * cz - r ||
                              cy > tan_y * cz + r || cy < -tan_y * cz - r))
                continue;
            /* Normal local +Z apos mesh_mat_yaw_pos = (-sin,0,cos).
             * Para apontar p/ a camera (dx,dz): yaw = atan2(-dx,dz). */
            float yaw = billboard ? atan2f(-dx, dz) : 0.0f;
            MeshMat34 m;
            mesh_mat_yaw_pos(&m, yaw, &positions[j * 3]);
            /* Escala XYZ no espaco local (antes da rotacao): coluna
             * c da matriz e' o eixo local c em mundo. */
            float sxyz[3] = { sx, sy, sz };
            for (int c = 0; c < 3; c++)
                for (int r2 = 0; r2 < 3; r2++)
                    m.m[r2][c] *= sxyz[c];
            mesh_draw(gs, &sm->mesh, &m, cam, sc->textures, stats);
        }
        clear_node_anim(sm);
    }
}

void scene_draw_mapobj_instances(Scene *sc, GSGLOBAL *gs,
                                 const MeshCamera *cam, MeshStats *stats,
                                 const char *model_name,
                                 const float *positions,
                                 const float *scales_xyz, int count,
                                 float scale)
{
    draw_mapobj_instances_impl(sc, gs, cam, stats, model_name, 0,
                               positions, scales_xyz, count, scale);
}

/* Fase 15F: instancia UM modelo MapObj pelo nome EXATO do NSBMD
 * (ex. "CrossTree1"), nas posicoes/escalas XYZ dos OBJI do kind
 * dele. Substring ("tree") misturava modelos e, pior, o main
 * passava as posicoes do kind errado (101 = caixa de item). */
void scene_draw_mapobj_exact(Scene *sc, GSGLOBAL *gs,
                             const MeshCamera *cam, MeshStats *stats,
                             const char *model_name,
                             const float *positions,
                             const float *scales_xyz, int count)
{
    draw_mapobj_instances_impl(sc, gs, cam, stats, model_name, 1,
                               positions, scales_xyz, count, 1.0f);
}

void scene_draw_mapobj(Scene *sc, GSGLOBAL *gs, const MeshCamera *cam,
                       MeshStats *stats, const float *positions, int count,
                       float scale)
{
    /* Legado (teste de host): modelos com "tree" no nome. O main
     * usa scene_draw_mapobj_exact por kind OBJI (fase 15F). */
    scene_draw_mapobj_instances(sc, gs, cam, stats, "tree",
                                positions, NULL, count, scale);
}

/* ---- Fase 16 frente B: MapObj animados/especiais fixos ----
 * Tabela conferida na decompilacao (gMapObjectKindRows +
 * Create<Kind> de cada arquivo em src/Main/MapObjects): modelo,
 * modo de desenho e settings. Ver scene.h p/ o que ficou de fora
 * (path/IA) e o ponto de integracao no main. */
const SceneMapObjKind scene_mapobj_anim_kinds[] = {
    {1,   "beach_waterA",   "beach_waterC",   SCENE_MAPOBJ_WATER,     900.0f, NULL, 0},
    {3,   "town_waterA",    "town_waterC",    SCENE_MAPOBJ_WATER,     900.0f, NULL, 0},
    {6,   NULL,             "yoshi_waterC",   SCENE_MAPOBJ_WATER,     900.0f, NULL, 0},
    {9,   "hyudoro_waterA", "hyudoro_waterC", SCENE_MAPOBJ_WATER,     900.0f, NULL, 0},
    {12,  "mini_stage3_wat","mini_stage3_wat",SCENE_MAPOBJ_WATER,     900.0f, NULL, 0},
    {13,  "puddle",         NULL, SCENE_MAPOBJ_FIXED,     320.0f, NULL, 0},
    {103, "woodbox1",       NULL, SCENE_MAPOBJ_FIXED,     320.0f, NULL, 0},
    {203, "gear_black",     "gear_white", SCENE_MAPOBJ_ROTARY,    420.0f, NULL, 0},
    {204, "bridge",         NULL, SCENE_MAPOBJ_BRIDGE,    420.0f, NULL, 0},
    {205, "second_hand",    NULL, SCENE_MAPOBJ_ROTARY,    420.0f, NULL, 0},
    {206, "test_cylinder",  NULL, SCENE_MAPOBJ_ROTARY,    420.0f, NULL, 0},
    {207, "pendulum",       NULL, SCENE_MAPOBJ_PENDULUM,  420.0f, NULL, 0},
    {208, "rotary_room",    NULL, SCENE_MAPOBJ_ROTARY,    420.0f, NULL, 0},
    {209, "rotary_bridge",  NULL, SCENE_MAPOBJ_ROTARY,    520.0f, NULL, 0},
    {210, "dram",           NULL, SCENE_MAPOBJ_DRAM,      420.0f, NULL, 0},
    {303, "earthen_pipe1",  NULL, SCENE_MAPOBJ_BILLBOARD, 320.0f, NULL, 0},
    {308, "cow",            NULL, SCENE_MAPOBJ_BILLBOARD, 320.0f, NULL, 0},
    {320, "chandelier",     NULL, SCENE_MAPOBJ_FIXED,     420.0f, NULL, 0},
    {337, "picture1",       NULL, SCENE_MAPOBJ_FIXED,     320.0f, NULL, 0},
    {338, "picture2",       NULL, SCENE_MAPOBJ_FIXED,     320.0f, NULL, 0},
    {340, "RainStar",       NULL, SCENE_MAPOBJ_RAINSTAR,  520.0f, NULL, 0},
    {343, "TownMonte",      NULL, SCENE_MAPOBJ_BILLBOARD, 320.0f, NULL, 0},
    {408, "mkd_ef_bubble",  NULL, SCENE_MAPOBJ_BILLBOARD, 320.0f, NULL, 0},
    {420, "mkd_ef_burner",  NULL, SCENE_MAPOBJ_BILLBOARD, 320.0f, NULL, 0},
    {424, "bound",          NULL, SCENE_MAPOBJ_FIXED,     320.0f, NULL, 0},
    {425, "flipper",        NULL, SCENE_MAPOBJ_FLIPPER,   320.0f, NULL, 0},
    {429, "sun",            NULL, SCENE_MAPOBJ_BILLBOARD, 900.0f, NULL, 0},
    {436, "cream",          NULL, SCENE_MAPOBJ_FIXED,     320.0f, NULL, 0},
    {437, "berry",          NULL, SCENE_MAPOBJ_FIXED,     320.0f, NULL, 0},
    /* Fase 17: kinds moveis desenhados do estado (race.mapobj).
     * model2/model3 = partes (pneu, topo, boca/cabeca, corrente).
     * O main monta instancias SCENE_MAPOBJ_STATE por frame e pula
     * estes kinds na lista anim (race_mapobj_kind_draws_from_state).
     * 408/420/424/425/429/436/437 acima ficam so p/ compatibilidade
     * da tabela; quem desenha e o estado. */
    {105, "balloon",        NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 0},
    {107, "shine16",        "shine_balloon", SCENE_MAPOBJ_STATE, 420.0f, "shine", 1},
    {202, "koopa_block",    NULL, SCENE_MAPOBJ_STATE,     520.0f, NULL, 0},
    {303, "earthen_pipe1",  NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {313, "kamome",         NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {315, "teresa",         NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {316, "bakubaku",       NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {344, "airship",        NULL, SCENE_MAPOBJ_STATE,     900.0f, NULL, 0},
    {401, "kuribo",         NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {402, "rock",           NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {403, "dossun",         NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {405, "truck_a",        "car_tire", SCENE_MAPOBJ_STATE, 520.0f, NULL, 0},
    {406, "wanwan",         "wanwan_chain", SCENE_MAPOBJ_STATE, 420.0f, "wanwan_kui", 0},
    {409, "choropu",        NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {410, "car_a",          "car_tire", SCENE_MAPOBJ_STATE, 520.0f, NULL, 0},
    {411, "pukupuku",       NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {412, "bus_a",          "car_tire", SCENE_MAPOBJ_STATE, 520.0f, NULL, 0},
    {413, "sman_bottom",    "sman_top", SCENE_MAPOBJ_STATE, 320.0f, NULL, 1},
    {414, "kanoke_64",      NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 0},
    {415, "basabasa",       NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {417, "NsKiller1",      NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {418, "NsKiller2",      NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {419, "move_tree",      NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {421, "wanwan",         NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {422, "ob_pakkun_sf",   NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {423, "cover",          "poo", SCENE_MAPOBJ_STATE,    320.0f, "hole", 0},
    {426, "PakkunBody",     "PakkunMouth", SCENE_MAPOBJ_STATE, 420.0f, "PakkunZHead", 0},
    {427, "FireBall",       NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {428, "crab",           "crab_hand", SCENE_MAPOBJ_STATE, 320.0f, NULL, 1},
    {430, "FireBall",       NULL, SCENE_MAPOBJ_STATE,     320.0f, NULL, 1},
    {431, "fireball2",      NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 1},
    {432, "IronBall",       NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {433, "rock2",          NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
    {434, "sanbo_b",        "sanbo_h", SCENE_MAPOBJ_STATE, 320.0f, NULL, 1},
    {435, "IronBall",       NULL, SCENE_MAPOBJ_STATE,     420.0f, NULL, 0},
};
const int scene_mapobj_anim_kind_count =
    (int)(sizeof(scene_mapobj_anim_kinds) /
          sizeof(scene_mapobj_anim_kinds[0]));

const SceneMapObjKind *scene_mapobj_kind_info(int kind)
{
    for (int i = 0; i < scene_mapobj_anim_kind_count; i++)
        if (scene_mapobj_anim_kinds[i].kind == kind)
            return &scene_mapobj_anim_kinds[i];
    return NULL;
}

#define DEG2RAD 0.01745329252f

/* Integral do perfil de velocidade rotary (rotary_state.c): rampa
 * de subida R frames (fracao 0->1), constante S, rampa de descida
 * R, pausa P, e inverte o sentido. settings[1]=0 com R=P=0 e o
 * caso "constant forever" (rotary_room/second_hand: o estado
 * steady so sai se steadyFrameCount != 0). Retorna graus. */
float scene_mapobj_rotary_angle_deg(const s16 settings[8], int frame)
{
    if (!settings || frame <= 0) return 0.0f;
    float apf = settings[0] * 0x80 / 100.0f; /* u16/frame */
    if (settings[4]) apf = -apf;
    float r = settings[2] > 0 ? settings[2] : 0;
    float s = settings[1] > 0 ? settings[1] : 0;
    float p = settings[3] > 0 ? settings[3] : 0;
    float half = 2.0f * r + s + p;
    float deg;
    if (half <= 0.0f) {
        deg = apf * frame;
    } else {
        float cycle = 2.0f * half;
        float t = frame - cycle * (float)(int)(frame / cycle);
        float sign = 1.0f;
        if (t >= half) { t -= half; sign = -1.0f; }
        float integ; /* frames equivalentes a speed full */
        if (t < r)
            integ = t * t / (2.0f * r);
        else if (t < r + s)
            integ = 0.5f * r + (t - r);
        else if (t < 2.0f * r + s) {
            float u = t - r - s;
            integ = 0.5f * r + s + u - u * u / (2.0f * r);
        } else
            integ = r + s;
        /* metades completas if cancelam (ida e lap) */
        deg = sign * apf * integ;
    }
    return deg * (360.0f / 65536.0f);
}

float scene_mapobj_pendulum_angle_deg(const s16 settings[8], int frame)
{
    if (!settings || settings[0] <= 0) return 0.0f;
    /* InitPendulum: perFrame = 0x640000/settings[0]/0xf0 (u16),
     * amplitude = settings[1]*0x1111/100 (u16); angulo =
     * amplitude * sin(perFrame*frame). */
    int per_frame = (0x640000 / settings[0]) / 0xf0;
    float amp_deg = settings[1] * 0x1111 / 100.0f * (360.0f / 65536.0f);
    float swing = per_frame * (float)frame * (2.0f * 3.14159265f / 65536.0f);
    return amp_deg * sinf(swing);
}

/* Bridge (bridge_animation_frame.c): angleX = -(amp + amp*sin(
 * swing)), amp = settings[0]/2 graus, swing avanca
 * (65536/settings[1])>>1 u16/frame com pausa settings[2] no pico
 * e settings[3] no vale. Retorna angleX em graus (-settings[0]..0).
 * settings[4] e a fase so no modo WiFi da decompilacao: ignorado. */
float scene_mapobj_bridge_angle_deg(const s16 settings[8], int frame)
{
    if (!settings || settings[1] <= 0) return 0.0f;
    float amp = settings[0] * 0.5f;
    float swing_frames = 2.0f * settings[1]; /* periodo do seno */
    float pause_peak = settings[2] > 0 ? settings[2] : 0;
    float pause_trough = settings[3] > 0 ? settings[3] : 0;
    float cycle = swing_frames + pause_peak + pause_trough;
    float t = frame - cycle * (float)(int)(frame / cycle);
    if (frame < 0) t = 0;
    float quarter = swing_frames * 0.25f;
    float swing; /* fracao do ciclo do seno, 0..1 */
    if (t < quarter)
        swing = t / swing_frames;
    else if (t < quarter + pause_peak)
        swing = 0.25f;
    else if (t < quarter + pause_peak + swing_frames * 0.5f)
        swing = 0.25f + (t - quarter - pause_peak) / swing_frames;
    else if (t < quarter + pause_peak + swing_frames * 0.5f +
                 pause_trough)
        swing = 0.75f;
    else
        swing = 0.75f + (t - quarter - pause_peak -
                         swing_frames * 0.5f - pause_trough) /
                        swing_frames;
    return -amp * (1.0f + sinf(swing * 2.0f * 3.14159265f));
}

/* Dram (dram.c + dram_box.c InitDram): espera settings[3], rampa
 * settings[2], constante settings[1], rampa, alinha p/ multiplo de
 * 0x1999 u16 (36 graus). Velocidade sorteada entre settings[0],
 * media e settings[4] (% x 0x80/100 u16/frame) em permutacao das 3
 * instancias: aqui deterministico por indice (sem RNG do DS). */
static float dram_angle_deg(const s16 settings[8], int frame, int index)
{
    if (!settings || frame <= 0) return 0.0f;
    float choices[3];
    choices[0] = settings[0] * 0x80 / 100.0f;
    choices[2] = settings[4] * 0x80 / 100.0f;
    choices[1] = (choices[0] + choices[2]) * 0.5f;
    float apf = choices[index % 3 < 0 ? 0 : index % 3];
    float delay = settings[3] > 0 ? settings[3] : 0;
    float ramp = settings[2] > 0 ? settings[2] : 0;
    float steady = settings[1] > 0 ? settings[1] : 0;
    /* angle by ciclo (u16) without o alinhamento + folga do align */
    float cycle_angle = apf * (ramp + steady);
    float align_step = 0x96; /* DRAM_MIN_ANGLE_STEP u16/frame */
    float rem = 0x1999 - (float)((int)cycle_angle % 0x1999);
    float align_frames = rem / align_step + 1.0f;
    float cycle = delay + 2.0f * ramp + steady + align_frames;
    if (cycle <= 0.0f) return 0.0f;
    int cycles = (int)(frame / cycle);
    float t = frame - cycles * cycle;
    float integ = 0.0f;
    if (t > delay) {
        float u = t - delay;
        if (u < ramp)
            integ = ramp > 0 ? u * u / (2.0f * ramp) : 0.0f;
        else if (u < ramp + steady)
            integ = 0.5f * ramp + (u - ramp);
        else if (u < 2.0f * ramp + steady) {
            float v = u - ramp - steady;
            integ = 0.5f * ramp + steady +
                    (ramp > 0 ? v - v * v / (2.0f * ramp) : 0.0f);
        } else {
            float v = u - 2.0f * ramp - steady;
            integ = ramp + steady +
                    (v * align_step < rem ? v * align_step / apf
                                          : rem / apf);
            if (apf == 0.0f) integ = 0.0f;
        }
    }
    float total = cycles * (cycle_angle + rem) + apf * integ;
    /* DrawDram uses RotX(-angleX) */
    return -total * (360.0f / 65536.0f);
}

/* Flipper (flipper.c): repouso a 45 graus (ANGLE_EIGHTH_TURN),
 * swing-out de 29 passos de 0x16c u16 (2,03 graus) e volta, espera
 * aleatoria 0..220 frames entre swings. Deterministico: espera
 * media de 110. settings[0]=1 espelha (angulo negado + mirror X). */
static float flipper_angle_deg(const s16 settings[8], int frame)
{
    const float wait = 110.0f, steps = 29.0f;
    float cycle = wait + 2.0f * steps;
    float t = frame - cycle * (float)(int)(frame / cycle);
    if (frame < 0) t = 0;
    float swing = 0.0f;
    if (t >= wait && t < wait + steps)
        swing = t - wait;
    else if (t >= wait + steps)
        swing = 2.0f * steps - (t - wait);
    float angle = 45.0f - swing * (0x16c * 360.0f / 65536.0f);
    return settings && settings[0] ? -angle : angle;
}

static SceneModel *find_mapobj_model(Scene *sc, const char *name,
                                     int nth)
{
    if (!name) return NULL;
    int nth_orig = nth;
    /* Cache do ultimo (fps30): instancias do mesmo kind repetem
     * a varredura de modelos por frame. Validado nome+flags. */
    static Scene *c_sc; static SceneModel *c_sm; static int c_nth;
    if (c_sc == sc && c_nth == nth && c_sm &&
        c_sm >= sc->models && c_sm < sc->models + sc->model_count &&
        (c_sm->flags & 4) && name_equals_ci(c_sm->name, name))
        return c_sm;
    for (int i = 0; i < sc->model_count; i++) {
        SceneModel *sm = &sc->models[i];
        if (!(sm->flags & 4)) continue;
        if (!name_equals_ci(sm->name, name)) continue;
        if (nth-- == 0) {
            c_sc = sc; c_sm = sm; c_nth = nth_orig;
            return sm;
        }
    }
    return NULL;
}

/* Matriz rotacao XYZ (graus) + posicao, convencao do yaw do
 * mesh_mat_yaw_pos (rotY = yaw) e rotX/rotZ analogos. Ordem
 * Y*X*Z (yaw por fora), como QuaternionFromVec3Degrees do DS na
 * pratica p/ os valores reais (quase sempre um eixo so). */
static void mat_rot_deg_pos(MeshMat34 *out, const float rot_deg[3],
                            const float pos[3])
{
    float ax = rot_deg[0] * DEG2RAD, ay = rot_deg[1] * DEG2RAD;
    float az = rot_deg[2] * DEG2RAD;
    float cx = cosf(ax), sx = sinf(ax);
    float cy = cosf(ay), sy = sinf(ay);
    float cz = cosf(az), sz = sinf(az);
    /* Ry(ay) no sinal do mesh_mat_yaw_pos, Rx/Rz analogos */
    float ry[3][3] = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}};
    float rx[3][3] = {{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}};
    float rz[3][3] = {{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}};
    float tmp[3][3];
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) {
            tmp[r][c] = rx[r][0] * rz[0][c] + rx[r][1] * rz[1][c] +
                        rx[r][2] * rz[2][c];
        }
    mesh_mat_identity(out);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            out->m[r][c] = ry[r][0] * tmp[0][c] + ry[r][1] * tmp[1][c] +
                           ry[r][2] * tmp[2][c];
    out->m[0][3] = pos[0]; out->m[1][3] = pos[1]; out->m[2][3] = pos[2];
}

static int mapobj_visible(const MeshCamera *cam, const float pos[3],
                          float radius, float draw_dist)
{
    float dx = cam->pos[0] - pos[0];
    float dy = cam->pos[1] - pos[1];
    float dz = cam->pos[2] - pos[2];
    if (dx * dx + dz * dz > draw_dist * draw_dist) return 0;
    float cz = -dx * cam->fwd[0] - dy * cam->fwd[1] - dz * cam->fwd[2];
    if (cz < -radius) return 0;
    float cx = -dx * cam->right[0] - dy * cam->right[1] -
               dz * cam->right[2];
    float cy = -dx * cam->up[0] - dy * cam->up[1] - dz * cam->up[2];
    float tan_x = (cam->width * 0.5f + 32.0f) / mesh_focal_x(cam);
    float tan_y = (cam->height * 0.5f + 32.0f) / mesh_focal_y(cam);
    if (cz > 0.0f && (cx > tan_x * cz + radius ||
                      cx < -tan_x * cz - radius ||
                      cy > tan_y * cz + radius ||
                      cy < -tan_y * cz - radius))
        return 0;
    return 1;
}

static float model_radius(const SceneModel *sm, const float scale[3])
{
    float ex = (sm->mesh.bbox_max[0] - sm->mesh.bbox_min[0]) * scale[0];
    float ey = (sm->mesh.bbox_max[1] - sm->mesh.bbox_min[1]) * scale[1];
    float ez = (sm->mesh.bbox_max[2] - sm->mesh.bbox_min[2]) * scale[2];
    return 0.5f * sqrtf(ex * ex + ey * ey + ez * ez);
}

static void draw_mapobj_model_at(Scene *sc, GSGLOBAL *gs,
                                 const MeshCamera *cam, MeshStats *stats,
                                 SceneModel *sm, const MeshMat34 *mat,
                                 int anim_frame)
{
    apply_node_anim(sm, find_model_node_anim(sc, sm->name), anim_frame);
    mesh_draw(gs, &sm->mesh, mat, cam, sc->textures, stats);
    clear_node_anim(sm);
}

/* Agua (water.c InitWaterFields/UpdateWater/DrawWater): planos A/C
 * enormes centrados na origem do modelo, desenhados no centro OBJI
 * + circulo (raio A/C, angulo C defasado) e altura que sobe/desce
 * com pausa no topo/fundo. Constantes por kind em unid. de modelo
 * (fx12 mundo/16): high/low, raios, offset do angulo C, frames do
 * ciclo e pausas. Alpha de material forcado do DS (mModelAAlpha/
 * mModelCMaterialAlpha) nao e aplicado: vale o alpha do material
 * convertido. water_efct (kinds 5/14/15) e efeito no kart, nao
 * desenha na posicao OBJI. */
static void draw_mapobj_water(Scene *sc, GSGLOBAL *gs,
                              const MeshCamera *cam, MeshStats *stats,
                              const SceneMapObjKind *info,
                              const SceneMapObjInstance *inst, int frame)
{
    static const struct {
        int kind;
        float high, low, radius_a, radius_c, offset_deg;
        int cycle, hold_high, hold_low;
    } water_params[] = {
        {1,  7.5f,   6.125f, 5.0f,    4.1875f, 180.0f,  500, 150, 150},
        {3,  0.0f,   0.0f,   2.5625f, 1.875f,  110.0f,  300, 120, 30},
        {6,  0.0f,   0.0f,   0.0f,    5.3125f, 180.0f,  450, 120, 30},
        {9,  0.0f,   0.0f,   6.1875f, 4.8125f, 180.0f,  450, 120, 30},
        {12, 14.5f, 12.3125f,5.0f,    3.125f,  180.0f,  500, 300, 300},
    };
    const void *found = NULL;
    for (unsigned i = 0; i < sizeof(water_params) /
                             sizeof(water_params[0]); i++)
        if (water_params[i].kind == info->kind) found = &water_params[i];
    if (!found) return;
    const struct { int kind; float high, low, radius_a, radius_c,
                   offset_deg; int cycle, hold_high, hold_low; }
        *wp = found;
    /* height: seno with pause no topo/fundo (4 states do DS) */
    float mid = (wp->high + wp->low) * 0.5f;
    float amp = (wp->high - wp->low) * 0.5f;
    float total = wp->cycle + wp->hold_high + wp->hold_low;
    float t = frame - total * (float)(int)(frame / total);
    if (frame < 0) t = 0;
    float quarter = wp->cycle * 0.25f;
    float phase;
    if (t < quarter)
        phase = t / wp->cycle;
    else if (t < quarter + wp->hold_high)
        phase = 0.25f;
    else if (t < quarter + wp->hold_high + wp->cycle * 0.5f)
        phase = 0.25f + (t - quarter - wp->hold_high) / wp->cycle;
    else if (t < quarter + wp->hold_high + wp->cycle * 0.5f +
                 wp->hold_low)
        phase = 0.75f;
    else
        phase = 0.75f + (t - quarter - wp->hold_high -
                         wp->cycle * 0.5f - wp->hold_low) / wp->cycle;
    float height = mid + amp * sinf(phase * 2.0f * 3.14159265f);
    /* circle: angle advances heightAnglePerFrame>>2 by frame */
    float circle = frame * (2.0f * 3.14159265f / wp->cycle) * 0.25f;
    /* A primeiro (mDrawModelAFirst=1 nos 5 kinds), depois C.
     * mini_stage3: A e C tem o mesmo nome truncado no bundle
     * ("mini_stage3_wat"); a ordem no arquivo e A, C. */
    for (int pass = 0; pass < 2; pass++) {
        const char *name = pass == 0 ? info->model : info->model2;
        if (!name) continue;
        int nth = (pass == 1 && info->model &&
                   name_equals_ci(info->model, info->model2)) ? 1 : 0;
        SceneModel *sm = find_mapobj_model(sc, name, nth);
        if (!sm) continue;
        float radius = pass == 0 ? wp->radius_a : wp->radius_c;
        float ang = circle - (pass == 1 ? wp->offset_deg * DEG2RAD
                                        : 0.0f);
        float pos[3] = { inst->pos[0] + radius * sinf(ang), height,
                         inst->pos[2] + radius * cosf(ang) };
        float scale[3] = {1.0f, 1.0f, 1.0f};
        if (!mapobj_visible(cam, pos, model_radius(sm, scale),
                            info->draw_dist))
            continue;
        MeshMat34 m;
        mesh_mat_yaw_pos(&m, 0.0f, pos);
        draw_mapobj_model_at(sc, gs, cam, stats, sm, &m, frame);
    }
}

void scene_draw_mapobj_kind(Scene *sc, GSGLOBAL *gs,
                            const MeshCamera *cam, MeshStats *stats,
                            int kind, const SceneMapObjInstance *inst,
                            int count, int frame)
{
    const SceneMapObjKind *info = scene_mapobj_kind_info(kind);
    if (!sc || !info || !inst || count <= 0) return;
    if (info->mode == SCENE_MAPOBJ_WATER) {
        for (int j = 0; j < count; j++)
            draw_mapobj_water(sc, gs, cam, stats, info, &inst[j],
                              frame);
        return;
    }
    for (int j = 0; j < count; j++) {
        const SceneMapObjInstance *in = &inst[j];
        const char *model_name = info->model;
        /* gear 203: settings[5]==0 -> gear_white (InitRotary) */
        if (kind == 203 && in->settings[5] == 0)
            model_name = info->model2;
        /* phase 17 STATE: parte seleciona o model */
        if (info->mode == SCENE_MAPOBJ_STATE) {
            if (in->part == 1 && info->model2)
                model_name = info->model2;
            else if (in->part == 2 && info->model3)
                model_name = info->model3;
        }
        SceneModel *sm = find_mapobj_model(sc, model_name, 0);
        if (!sm) continue;
        float scale[3] = { in->scale[0], in->scale[1], in->scale[2] };
        for (int a = 0; a < 3; a++)
            if (scale[a] == 0.0f) scale[a] = 1.0f;
        if (!mapobj_visible(cam, in->pos, model_radius(sm, scale),
                            info->draw_dist))
            continue;
        float rot[3] = { in->rot_deg[0], in->rot_deg[1],
                         in->rot_deg[2] };
        float pos[3] = { in->pos[0], in->pos[1], in->pos[2] };
        int anim_frame = frame;
        if (info->mode == SCENE_MAPOBJ_STATE &&
            (info->billboard || in->billboard)) {
            float dx = cam->pos[0] - pos[0];
            float dz = cam->pos[2] - pos[2];
            rot[1] = atan2f(-dx, dz) / DEG2RAD;
        }
        switch (info->mode) {
        case SCENE_MAPOBJ_BILLBOARD: {
            float dx = cam->pos[0] - pos[0];
            float dz = cam->pos[2] - pos[2];
            rot[0] = 0.0f; rot[2] = 0.0f;
            rot[1] = atan2f(-dx, dz) / DEG2RAD;
            break;
        }
        case SCENE_MAPOBJ_ROTARY:
            rot[1] += scene_mapobj_rotary_angle_deg(in->settings,
                                                    frame);
            break;
        case SCENE_MAPOBJ_PENDULUM: {
            /* InitPendulum/UpdatePendulum: pos = centro OBJI -
             * distancia (scale.y*0x1f4000 fx12 mundo = scale.y*31,25
             * unid. modelo) ao longo do eixo Y rodado; balanco em Z
             * sobre a rotacao do OBJI. */
            float ang = scene_mapobj_pendulum_angle_deg(in->settings,
                                                        frame);
            float dist = scale[1] * 31.25f;
            float yaw = rot[1] * DEG2RAD;
            float swing = ang * DEG2RAD;
            pos[0] += -sinf(yaw) * sinf(swing) * dist;
            pos[1] += -cosf(swing) * dist;
            pos[2] += -cosf(yaw) * sinf(swing) * dist;
            rot[2] += ang;
            break;
        }
        case SCENE_MAPOBJ_BRIDGE: {
            float ang = scene_mapobj_bridge_angle_deg(in->settings,
                                                      frame);
            rot[0] += ang;
            /* frame NSBCA proporcional a magnitude (DrawBridge:
             * frame ~= |angleX| graus x2, clamp no apply) */
            anim_frame = (int)(-ang * 2.0f + 0.5f);
            break;
        }
        case SCENE_MAPOBJ_DRAM:
            rot[0] += dram_angle_deg(in->settings, frame, j);
            break;
        case SCENE_MAPOBJ_RAINSTAR:
            /* UpdateRainStar: mAngle += 0x111 u16/frame */
            rot[1] += frame * (0x111 * 360.0f / 65536.0f);
            break;
        case SCENE_MAPOBJ_FLIPPER:
            rot[1] += flipper_angle_deg(in->settings, frame);
            if (in->settings[0]) scale[0] = -scale[0]; /* mirror X */
            break;
        default:
            break;
        }
        MeshMat34 m;
        mat_rot_deg_pos(&m, rot, pos);
        for (int c = 0; c < 3; c++)
            for (int r = 0; r < 3; r++)
                m.m[r][c] *= scale[c];
        if (info->mode == SCENE_MAPOBJ_STATE && in->alpha >= 0 &&
            in->alpha < 31) {
            mesh_env_set_alpha_scale(in->alpha / 31.0f);
            draw_mapobj_model_at(sc, gs, cam, stats, sm, &m,
                                 anim_frame);
            mesh_env_set_alpha_scale(0.0f);
        } else {
            draw_mapobj_model_at(sc, gs, cam, stats, sm, &m,
                                 anim_frame);
        }
    }
}

/* Desenha UM modelo da cena pelo indice (fase 15F: caixa de item
 * box=0/question=1 com alpha proprio via env.alpha_scale). */
void scene_draw_model(Scene *sc, GSGLOBAL *gs, int model_idx,
                      const MeshMat34 *model, const MeshCamera *cam,
                      MeshStats *stats)
{
    if (!sc || model_idx < 0 || model_idx >= sc->model_count) return;
    mesh_draw(gs, &sc->models[model_idx].mesh, model, cam,
              sc->textures, stats);
}

/* Frente 10: delta de no de uma roda: T(centro)*RotY(esterco,
 * so' frente z>0)*RotX(giro)*T(-centro), em coords locais do
 * modelo (nariz +Z, eixo da roda X, esquerda +X: RotY positivo
 * vira a roda p/ esquerda, RotX positivo rola p/ frente). */
static void tire_node_delta(const float c[3], float spin, float steer,
                            MeshMat34 *out)
{
    float cs = cosf(spin), sn = sinf(spin);
    float cy = cosf(steer), sy = sinf(steer);
    /* R = RotY * RotX */
    float r[3][3] = {
        { cy, sy * sn, sy * cs },
        { 0.0f, cs, -sn },
        { -sy, cy * sn, cy * cs } };
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) out->m[i][j] = r[i][j];
        out->m[i][3] = c[i] - (r[i][0] * c[0] + r[i][1] * c[1] +
                               r[i][2] * c[2]);
    }
}

void scene_draw_kart_ex2(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                         const MeshCamera *cam, MeshStats *stats, float dist,
                         int skip_driver, float tire_spin, float tire_steer)
{
    if (dist > 260.0f) return; /* <6 px: nem transforma */
    /* Kart+piloto (fase 8): forcamento proprio do SetKartModelsFog-
     * Enable (fade do trovao desliga, pos-fade liga permanente), do
     * estado espelhado em mesh.c -- nao depende de quem chamou ter
     * trocado o env. Restaura no fim. */
    int prev_force = mesh_env_fog_force();
    mesh_env_set_fog_force(mesh_fog_force_current_kart());
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < sc->model_count; i++) {
            SceneModel *sm = &sc->models[i];
            int is_sky = (sm->flags & 1) != 0;
            if ((pass == 0) != is_sky) continue;
            if (sm->flags & 4) continue;
            /* Piloto (E_MR etc.) longe vira poucos px: pula o
             * modelo inteiro (109 de 290 tris do Mario). skip_driver:
             * jogador desenha o P_* animado em vez do E_* estatico. */
            if (sm->name[0] == 'E' && sm->name[1] == '_' &&
                (skip_driver || dist > 75.0f))
                continue;
            /* Front 10: pneu redondo with giro/esterco; far not
             * draws (LOD, see scene.h). */
            if (sm->tire_wheels > 0) {
                if (dist > 75.0f) continue;
                static MeshMat34 tire_mats[4];
                for (int w = 0; w < 4; w++)
                    tire_node_delta(sm->tire_center[w], tire_spin,
                                    sm->tire_center[w][2] > 0.0f
                                        ? tire_steer : 0.0f,
                                    &tire_mats[w]);
                sm->mesh.node_mats = tire_mats;
                sm->mesh.node_count = 4;
                mesh_draw(gs, &sm->mesh, model, cam, sc->textures, stats);
                sm->mesh.node_mats = NULL;
                sm->mesh.node_count = 0;
                continue;
            }
            mesh_draw(gs, &sm->mesh, model, cam, sc->textures, stats);
        }
    }
    mesh_env_set_fog_force(prev_force);
}

void scene_draw_kart_ex(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                        const MeshCamera *cam, MeshStats *stats, float dist,
                        int skip_driver)
{
    scene_draw_kart_ex2(sc, gs, model, cam, stats, dist, skip_driver,
                        0.0f, 0.0f);
}

void scene_draw_kart(Scene *sc, GSGLOBAL *gs, const MeshMat34 *model,
                     const MeshCamera *cam, MeshStats *stats, float dist)
{
    scene_draw_kart_ex(sc, gs, model, cam, stats, dist, 0);
}

/* Frente 10: cores de material kart/piloto (ver scene.h).
 * kartcrsmat.bin (KartModelMainA): 50 registros diff/amb/spec/emi
 * 555 por COURSE_ID (indice = course_id-1, karts.c:843); spec e'
 * 0 em todos. So' os registros que fogem do padrao vao na tabela:
 * padrao amb 0x1ce7 (7,7,7), diff branco, emi 0x2108 (8,8,8);
 * excecoes medidas na ROM europeia abaixo. */
static void set_material_colors555(Scene *sc, u16 diff, u16 amb, u16 emi)
{
    if (!sc) return;
    for (int mi = 0; mi < sc->model_count; mi++) {
        SceneModel *sm = &sc->models[mi];
        for (u32 ri = 0; ri < sm->mesh.range_count; ri++) {
            MeshRangeEx *ex = &sm->range_ex[ri];
            ex->diffuse[0] = (u8)((diff & 31) * 128 / 31);
            ex->diffuse[1] = (u8)(((diff >> 5) & 31) * 128 / 31);
            ex->diffuse[2] = (u8)(((diff >> 10) & 31) * 128 / 31);
            ex->ambient[0] = (u8)((amb & 31) * 128 / 31);
            ex->ambient[1] = (u8)(((amb >> 5) & 31) * 128 / 31);
            ex->ambient[2] = (u8)(((amb >> 10) & 31) * 128 / 31);
            ex->emission[0] = (u8)((emi & 31) * 128 / 31);
            ex->emission[1] = (u8)(((emi >> 5) & 31) * 128 / 31);
            ex->emission[2] = (u8)(((emi >> 10) & 31) * 128 / 31);
            ex->specular[0] = ex->specular[1] = ex->specular[2] = 0;
        }
    }
}

void scene_set_kart_course_colors(Scene *sc, int course_id)
{
    /* record = course_id-1 (0..49); outside disso, default */
    int rec = course_id - 1;
    u16 diff = 0x7fff, amb = 0x1ce7, emi = 0x2108;
    if (rec == 0) amb = 0x294c;                    /* (12,10,10) */
    else if (rec == 9) amb = 0x318c;               /* (12,12,12) */
    else if (rec == 15) {                          /* track dark */
        diff = 0x7a8b; amb = 0x7ce5; emi = 0x4528;
    }
    set_material_colors555(sc, diff, amb, emi);
}

void scene_set_kart_menu_colors(Scene *sc)
{
    /* KART_MODEL_COLORS_MENU (karts.c): diff branco, amb 0x14a5
     * (5,5,5), emi 0x2108 (8,8,8), spec 0. */
    set_material_colors555(sc, 0x7fff, 0x14a5, 0x2108);
}

void scene_set_texture_filter(Scene *sc, int linear)
{
    if (!sc || !sc->textures) return;
    for (int t = 0; t < sc->texture_count; t++)
        sc->textures[t].Filter = linear ? GS_FILTER_LINEAR
                                        : GS_FILTER_NEAREST;
}

int scene_find_node_anim(const Scene *sc, const char *name)
{
    /* Cache do ultimo (fps30): piloto/countdown buscam o mesmo
     * nome todo frame. Validado pelo nome na entrada. */
    static const Scene *c_sc; static int c_idx = -1;
    if (c_sc == sc && c_idx >= 0 && c_idx < sc->node_anim_count &&
        strcmp(sc->node_anims[c_idx].name, name) == 0)
        return c_idx;
    for (int i = 0; i < sc->node_anim_count; i++)
        if (strcmp(sc->node_anims[i].name, name) == 0) {
            c_sc = sc; c_idx = i;
            return i;
        }
    return -1;
}

/* Fase 11 frente B: animacao NSBCA por (chefe, script). Scripts =
 * F6BossScript de include/fase6.h (WAIT=0..DEFEATED=21); nomes =
 * dict NSBCA da ROM; escolha conferida nos indices
 * *AnimationEntry dos .prm (ver scene.h). Linha por kind, coluna
 * por script; NULL = fallback do chamador. */
#define BOSS_SCRIPTS 22
static const char *const boss_anim_501[BOSS_SCRIPTS] = {
    "walk","walk","walk",0,0,0,"walk","hit","walk",0,
    "walk",0,0,0,"dead","walk","walk",0,0,"hit","hit","dead" };
static const char *const boss_anim_502[BOSS_SCRIPTS] = {
    "wait","walk","walk",0,0,0,"jump_ed","hit","wait",0,
    "walk",0,0,0,"dead","walk","jump_ed",0,0,"hit","hit","dead" };
static const char *const boss_anim_503[BOSS_SCRIPTS] = {
    "wait","walk","spawn","spawn",0,0,"jump_st","down","wait",
    "anger","walk",0,0,0,0,0,0,0,0,0,0,"down" };
static const char *const boss_anim_504[BOSS_SCRIPTS] = {
    "wait1","walk1","walk1","start","throw","walk2","jump_up",
    "struggle","stand_up",0,"walk1",0,0,0,0,0,0,0,0,0,0,"dead_st" };
static const char *const boss_anim_507[BOSS_SCRIPTS] = {
    "wait_l","goo_l","goo_l",0,0,0,"goo_l","damage_l","wait_l",0,
    "wait_l","goo_l","goo_l","goo_l",0,0,0,0,0,0,0,"dead_l" };
static const char *const boss_anim_508[BOSS_SCRIPTS] = {
    "wait_head","walk_head","walk_head",0,0,0,"walk_head",
    "wait_head","wait_head",0,"look_head_R",0,0,0,0,0,0,0,0,0,0,
    "dead_head" };
static const char *const boss_anim_509[BOSS_SCRIPTS] = {
    "wait","wait","wait",0,0,0,"wait","fright","fright",0,
    "wait",0,0,0,0,0,0,"wait","damage",0,0,"happy" };
static const char *const boss_anim_600[BOSS_SCRIPTS] = {
    "wait_body_S","walk_body_S","walk_body_S",0,0,0,"walk_body_S",
    "wait_body_S","wait_body_S",0,"look_body_S",0,0,0,0,0,0,0,0,0,0,
    "dead_body_S" };
static const char *const boss_anim_601[BOSS_SCRIPTS] = {
    "wait_body_L","walk_body_L","walk_body_L",0,0,0,"walk_body_L",
    "wait_body_L","wait_body_L",0,"look_body_S",0,0,0,0,0,0,0,0,0,0,
    "dead_body_L" };

const char *scene_boss_anim_name(int kind, int script)
{
    const char *const *tab = NULL;
    switch (kind) {
    case 501: tab = boss_anim_501; break;
    case 502: tab = boss_anim_502; break;
    case 503: tab = boss_anim_503; break;
    case 504: tab = boss_anim_504; break;
    case 507: tab = boss_anim_507; break;
    case 508: tab = boss_anim_508; break;
    case 509: tab = boss_anim_509; break;
    case 600: tab = boss_anim_600; break;
    case 601: tab = boss_anim_601; break;
    default: return NULL;
    }
    if (script < 0 || script >= BOSS_SCRIPTS) return NULL;
    return tab[script];
}

int scene_find_boss_anim(const Scene *sc, int kind, int script)
{
    const char *name = scene_boss_anim_name(kind, script);
    int idx = name ? scene_find_node_anim(sc, name) : -1;
    if (idx >= 0) return idx;
    idx = scene_find_node_anim(sc, "anim"); /* asset old (1 anim) */
    if (idx >= 0) return idx;
    return sc->node_anim_count > 0 ? 0 : -1;
}

int scene_find_mat_anim(const Scene *sc, const char *name)
{
    static const Scene *c_sc; static int c_idx = -1;
    if (c_sc == sc && c_idx >= 0 && c_idx < sc->mat_anim_count &&
        strcmp(sc->mat_anims[c_idx].name, name) == 0)
        return c_idx;
    for (int i = 0; i < sc->mat_anim_count; i++)
        if (strcmp(sc->mat_anims[i].name, name) == 0) {
            c_sc = sc; c_idx = i;
            return i;
        }
    return -1;
}

void scene_set_mat_anim(Scene *sc, int anim_idx, int frame)
{
    if (anim_idx < 0 || anim_idx >= sc->mat_anim_count) return;
    SceneMatAnim *ma = &sc->mat_anims[anim_idx];
    u32 per = ma->kind == 0 ? 2 : ma->kind == 1 ? 24 : 16;
    int fr = frame;
    if (fr >= ma->frames) fr = ma->frames - 1;
    for (int e = 0; e < ma->entries; e++) {
        const u8 *data = ma->data + (u32)e * ma->frames * per +
                         (fr >= 0 ? (u32)fr * per : 0);
        for (int mi = 0; mi < sc->model_count; mi++) {
            SceneModel *sm = &sc->models[mi];
            for (u32 ri = 0; ri < sm->mesh.range_count; ri++) {
                if (sm->range_mat[ri] != ma->mat_idx[e]) continue;
                MeshRangeEx *ex = &sm->range_ex[ri];
                if (fr < 0) {
                    ex->has_uv_anim = 0;
                    ex->has_col_anim = 0;
                    continue;
                }
                if (ma->kind == 0) {
                    s16 tex = rds16(data);
                    sm->ranges[ri].texture_id =
                        (tex >= 0 && tex < sc->texture_count)
                        ? (u16)tex : (u16)sc->texture_count;
                } else if (ma->kind == 1) {
                    float d[6];
                    for (int k = 0; k < 6; k++) d[k] = rdf32(data + 4 * k);
                    float tw = sm->range_tex_w[ri] > 0 ? sm->range_tex_w[ri] : 1;
                    float th = sm->range_tex_h[ri] > 0 ? sm->range_tex_h[ri] : 1;
                    /* delta normalizada -> texels */
                    ex->uv_mat[0] = d[0];
                    ex->uv_mat[1] = d[1] * tw / th;
                    ex->uv_mat[2] = d[2] * th / tw;
                    ex->uv_mat[3] = d[3];
                    ex->uv_mat[4] = d[4] * tw;
                    ex->uv_mat[5] = d[5] * th;
                    ex->has_uv_anim = 1;
                } else {
                    memcpy(ex->diffuse, data, 4);
                    memcpy(ex->ambient, data + 4, 4);
                    memcpy(ex->specular, data + 8, 4);
                    memcpy(ex->emission, data + 12, 4);
                    ex->has_col_anim = 1;
                }
            }
        }
    }
}

void scene_draw_node_anim(Scene *sc, GSGLOBAL *gs, int model_idx,
                          int anim_idx, int frame,
                          const MeshMat34 *model, const MeshCamera *cam,
                          MeshStats *stats)
{
    if (model_idx < 0 || model_idx >= sc->model_count) return;
    SceneModel *sm = &sc->models[model_idx];
    if (anim_idx >= 0 && anim_idx < sc->node_anim_count) {
        SceneNodeAnim *na = &sc->node_anims[anim_idx];
        int fr = frame;
        if (fr < 0) fr = 0;
        if (fr >= na->frames) fr = na->frames - 1;
        apply_node_anim(sm, na, fr); /* fr already clampado: loop = clamp */
    }
    mesh_draw(gs, &sm->mesh, model, cam, sc->textures, stats);
    clear_node_anim(sm);
}

void scene_draw_preview(Scene *sc, GSGLOBAL *gs, float yaw,
                        float rect_x, float rect_y, float rect_w,
                        float rect_h, float scale, MeshStats *stats)
{
    if (!sc->valid || rect_w <= 0.0f || rect_h <= 0.0f ||
        !(scale > 0.0f))
        return;
    for (int i = 0; i < 3; i++)
        if (!isfinite(sc->bounds_min[i]) ||
            !isfinite(sc->bounds_max[i]) ||
            sc->bounds_max[i] < sc->bounds_min[i])
            return; /* bounds invalidos: without preview, without NaN no GS */
    float ex = (sc->bounds_max[0] - sc->bounds_min[0]) * scale;
    float ey = (sc->bounds_max[1] - sc->bounds_min[1]) * scale;
    float ez = (sc->bounds_max[2] - sc->bounds_min[2]) * scale;
    float center[3];
    for (int i = 0; i < 3; i++)
        center[i] = (sc->bounds_min[i] + sc->bounds_max[i]) * 0.5f * scale;
    /* Radius horizontal to the girar in Y + meia altura. */
    float rx = 0.5f * sqrtf(ex * ex + ez * ez);
    float ry = 0.5f * ey;
    float fov = 42.0f;
    float focal = 224.0f / tanf(fov * 0.5f * 3.14159265f / 180.0f);
    /* focal_x = focal_y*1,0714 (PAR, see mesh.h) */
    float dist_x = focal * 1.0714286f * rx / (rect_w * 0.5f * 0.92f);
    float dist_y = focal * ry / (rect_h * 0.5f * 0.92f);
    float dist = dist_x > dist_y ? dist_x : dist_y;
    if (dist < ry * 3.0f) dist = ry * 3.0f;

    MeshCamera cam;
    memset(&cam, 0, sizeof(cam));
    cam.fov_y_deg = fov;
    cam.near_z = 0.5f;
    cam.far_z = dist + rx * 4.0f + 10.0f;
    cam.width = 640;
    cam.height = 448;
    cam.center_x = rect_x + rect_w * 0.5f;
    cam.center_y = rect_y + rect_h * 0.5f;
    cam.clip_x0 = rect_x; cam.clip_x1 = rect_x + rect_w;
    cam.clip_y0 = rect_y; cam.clip_y1 = rect_y + rect_h;
    /* Olho of frente/lado, levemente above; target = center (source). */
    float eye[3] = { sinf(0.6f) * dist, ry * 0.55f, cosf(0.6f) * dist };
    float target[3] = { 0.0f, 0.0f, 0.0f };
    const float up[3] = { 0.0f, 1.0f, 0.0f };
    mesh_camera_look_at(&cam, eye, target, up);

    /* Model turning with o center of the bounds in the origem. */
    float pos[3] = { 0.0f, 0.0f, 0.0f };
    MeshMat34 m;
    mesh_mat_yaw_pos(&m, yaw, pos);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) m.m[r][c] *= scale;
    for (int r = 0; r < 3; r++)
        m.m[r][3] = -(m.m[r][0] * (center[0] / scale) +
                      m.m[r][1] * (center[1] / scale) +
                      m.m[r][2] * (center[2] / scale));
    scene_draw(sc, gs, &m, &cam, stats);
}

void scene_free(Scene *sc)
{
    if (!sc) return;
    for (int i = 0; i < SCENE_MAX_MODELS; i++) {
        free(sc->models[i].verts);
        free(sc->models[i].indices);
        free(sc->models[i].ranges);
        free(sc->models[i].chunks);
        free(sc->models[i].normals);
        free(sc->models[i].vert_nodes);
        free(sc->models[i].range_ex);
        free(sc->models[i].range_mat);
        free(sc->models[i].range_tex_w);
        free(sc->models[i].range_tex_h);
    }
    for (int i = 0; i < sc->node_anim_count; i++)
        if (sc->node_anims[i].owned)
            free(sc->node_anims[i].deltas);
    for (int i = 0; i < sc->mat_anim_count; i++) {
        free(sc->mat_anims[i].mat_idx);
        free(sc->mat_anims[i].data);
    }
    free(sc->textures);
    memset(sc, 0, sizeof(*sc));
}

/* ---- Cerimonia Award dirigindo (phase 9 front C, see scene.h) ---- */
/* Rotas EPAT do course_map.nkm do Award (ROM europeia): inicio,
 * contagem e rotas seguintes. Rota 0 bifurca p/ 1/2/3 (o indice
 * escolhido e o rank, AdvanceAwardPointLinkCursor), as tres
 * faixas convergem p/ a rota 4 e ela volta p/ a rota 0. */
static const struct { int start, count, next[3], next_count; }
award_routes[5] = {
    { 0,   2,  {1, 2, 3}, 3 },
    { 2,   37, {4, 0, 0}, 1 },
    { 39,  37, {4, 0, 0}, 1 },
    { 76,  37, {4, 0, 0}, 1 },
    { 113, 7,  {0, 0, 0}, 1 },
};

int scene_award_next_link(int link, int rank)
{
    if (rank < 0) rank = 0;
    if (rank > 2) rank = 2;
    for (int r = 0; r < 5; r++) {
        int s = award_routes[r].start, c = award_routes[r].count;
        if (link >= s && link < s + c) {
            if (link < s + c - 1) return link + 1;
            int nr = award_routes[r].next_count > 1
                   ? award_routes[r].next[rank]
                   : award_routes[r].next[0];
            return award_routes[nr].start;
        }
    }
    return 0;
}

int scene_award_path_init(SceneAwardPath *path, const float *pos3,
                          const float *radius, const s16 *values4,
                          int count)
{
    if (!path || !pos3 || !radius || !values4) return -1;
    if (count != SCENE_AWARD_POINTS) return -1;
    memset(path, 0, sizeof(*path));
    for (int i = 0; i < count; i++) {
        path->pos[i][0] = pos3[i * 3];
        path->pos[i][1] = pos3[i * 3 + 1];
        path->pos[i][2] = pos3[i * 3 + 2];
        path->radius[i] = radius[i];
        for (int j = 0; j < 4; j++)
            path->values[i][j] = values4[i * 4 + j];
    }
    path->count = count;
    return 0;
}

void scene_award_kart_init(SceneAwardKart *kart, int rank,
                           float base_speed)
{
    /* gKartAwardStartPositions (course_models.c da decompilacao),
     * mundo fx12 -> modelo (/4096/16): vencedor a frente no
     * centro, 2o/3o atras dos lados. Y e so semente: o chamador
     * poe o Y do chao KCL ao desenhar. */
    static const float start_pos[3][3] = {
        { -88.4375f, 48.25f, 0.0f },
        { -92.8125f, 48.25f, -4.375f },
        { -92.8125f, 48.25f, 4.375f },
    };
    if (rank < 0) rank = 0;
    if (rank > 2) rank = 2;
    memset(kart, 0, sizeof(*kart));
    kart->pos[0] = start_pos[rank][0];
    kart->pos[1] = start_pos[rank][1];
    kart->pos[2] = start_pos[rank][2];
    kart->yaw = -1.5707963f; /* KTPS 90 degrees, convencao race.h */
    kart->move_yaw = kart->yaw;
    kart->speed = base_speed; /* InitKartAiRaceSpeedLimit (Award) */
    kart->link = 0;
    kart->prev_link = SCENE_AWARD_POINTS - 1; /* last of the route 4 */
    kart->rank = rank;
    kart->anim = 0;
}

void scene_award_kart_step(const SceneAwardPath *path,
                           SceneAwardKart *kart, u32 frame,
                           float base_speed, float accel,
                           float end_accel, float end_ratio)
{
    static const int anim_of_value[4] = {0, 2, 3, 1};
    if (!path || path->count != SCENE_AWARD_POINTS || !kart) return;
    int link = kart->link, prev = kart->prev_link;
    /* AdvanceKartAiAlongLinks: avanca quando passou do plano do
     * link (IsPastPointLink, direcao prev->link) ou entrou no
     * raio XZ do link (IsWithinPointLinkDistance). Um avanco por
     * frame, como o original. */
    {
        float dx = kart->pos[0] - path->pos[link][0];
        float dz = kart->pos[2] - path->pos[link][2];
        float dirx = path->pos[link][0] - path->pos[prev][0];
        float dirz = path->pos[link][2] - path->pos[prev][2];
        float dl = sqrtf(dirx * dirx + dirz * dirz);
        int reached = dx * dx + dz * dz <
                      path->radius[link] * path->radius[link];
        if (!reached && dl > 0.001f &&
            (dx * dirx + dz * dirz) / dl > 0.0f)
            reached = 1;
        if (reached) {
            /* PickKartAiDriftAtLink roda no link alcancado,
             * ANTES do cursor avancar (AdvanceKartAiAlongLinks):
             * values[0] 1..4 inicia (1/2 esquerda, 3/4 direita;
             * roll/no-roll nao importa no Award, carga = 0),
             * 5 solta. Condicoes originais: velocidade >=
             * mMinVelocityLength (base x 0x99a fx12) e distancia
             * lateral ao link < raio dele; o sorteio sempre
             * passa (mDriftStartRandomLimit = 1,0 no Award). */
            int dv = path->values[link][0];
            if (dv == 5 && kart->drift_dir != 0) {
                kart->drift_dir = 0; /* RELEASE_PENDING -> end */
                kart->drift_frames = 0;
            } else if (dv >= 1 && dv <= 4 && kart->drift_dir == 0 &&
                       !kart->hopping &&
                       kart->speed >= base_speed * (0x99a / 4096.0f)) {
                float side_x = path->pos[link][0] - path->pos[prev][0];
                float side_z = path->pos[link][2] - path->pos[prev][2];
                float sl = sqrtf(side_x * side_x + side_z * side_z);
                float lat = sl > 0.001f
                    ? fabsf((dx * side_z - dz * side_x) / sl) : 0.0f;
                if (lat < path->radius[link]) {
                    kart->drift_dir = dv <= 2 ? 1 : -1;
                    kart->drift_frames = 0;
                    kart->hopping = 1; /* HOP_PENDING -> R no ar */
                    kart->hop_vy = 538.0f / 4096.0f; /* 0x21a2>>4 */
                    kart->hop_y = 0.0f;
                }
            }
            prev = link;
            link = scene_award_next_link(link, kart->rank);
            kart->prev_link = prev;
            kart->link = link;
            /* AdvanceAwardPointLinkCursor troca a animacao do
             * piloto pelo values[2] do link novo. */
            kart->anim = anim_of_value[path->values[link][2] & 3];
        }
    }
    /* Erro de heading recalculado a cada 8 frames, no turno do
     * kart (AdvanceKartAiAlongLinks: frame % 8 == indice). */
    float tx = path->pos[link][0] - kart->pos[0];
    float tz = path->pos[link][2] - kart->pos[2];
    float desired = atan2f(-tx, -tz); /* front = (-sin,-cos) */
    /* Heading da IA sobre a direcao do movimento; no drift o
     * original mira com mTurnedForward (AdvanceAwardMission-
     * RunKartAi), que e o move_yaw aqui. */
    float err = desired - kart->move_yaw;
    while (err > 3.14159265f) err -= 6.2831853f;
    while (err < -3.14159265f) err += 6.2831853f;
    if ((frame & 7u) == (u32)kart->rank)
        kart->turn_deg = fabsf(err) * 57.29578f;
    /* AdvanceKartAiHeading: so vira com erro > 2 graus
     * (KART_AI_STEER_MIN_TURN_ANGLE 0x2000 fx12), passo = 4% do
     * erro x speedFactor (velocidade mundo x 0x333, teto 1). */
    if (kart->turn_deg > 2.0f) {
        float sf = kart->speed * 16.0f * (0x333 / 4096.0f);
        if (sf > 1.0f) sf = 1.0f;
        if (sf < 0.0f) sf = 0.0f;
        float step = kart->turn_deg * 0.0174533f * 0.04f * sf;
        kart->move_yaw += err > 0.0f ? step : -step;
    }
    /* Limite: base x razao do EPOI (values[1] x 0x29 fx12), com
     * o teto de curva do AdvanceKartAiTurnSpeedLimit (erro > 5
     * graus: limite absoluto (1 - min(1,(erro-5)*0x5b fx12) x
     * 0x668 fx12) x 0xa000 mundo -> /65536 em modelo). */
    float ratio = path->values[link][1] * (0x29 / 4096.0f);
    float goal = base_speed * ratio;
    if (kart->turn_deg > 5.0f) {
        float excess = (kart->turn_deg - 5.0f) * (0x5b / 4096.0f);
        if (excess > 1.0f) excess = 1.0f;
        float turn_lim = (1.0f - excess * (0x668 / 4096.0f)) *
                         (0xa000 / 65536.0f) * ratio;
        if (turn_lim < goal) goal = turn_lim;
    }
    if (goal < 0.0f) goal = 0.0f;
    /* Velocidade persegue o limite com a curva de aceleracao do
     * kartphysicalparam (accel ate 50% do limite, end_accel apos
     * end_ratio, interpola no meio; freio -0x19a mundo/frame
     * quando o limite cai abaixo da velocidade). */
    if (kart->speed < goal) {
        float r = goal > 0.001f ? kart->speed / goal : 1.0f;
        float a;
        if (r < 0.5f) a = accel;
        else if (r > end_ratio) a = end_accel;
        else {
            float t = (r - 0.5f) / (end_ratio - 0.5f > 0.001f
                                    ? end_ratio - 0.5f : 0.001f);
            a = accel + (end_accel - accel) * t;
        }
        kart->speed += a;
        if (kart->speed > goal) kart->speed = goal;
    } else if (kart->speed > goal) {
        kart->speed -= 26.0f / 4096.0f; /* 0x19a>>4 fx32 model */
        if (kart->speed < goal) kart->speed = goal;
    }
    kart->pos[0] += -sinf(kart->move_yaw) * kart->speed;
    kart->pos[2] += -cosf(kart->move_yaw) * kart->speed;
    kart->dist += kart->speed;
    /* Drift (fase 10): pulinho com gravidade 0x2b9>>4, depois
     * mTurnAngle sobe 375 unid./f (147 fx32 rad) ate 11000
     * (4319 fx32 = 1,054 rad) p/ dentro; ao soltar decai pelo
     * turn_step padrao (0,023 rad/f; o por-kart nao entra na
     * assinatura). Velocidade abaixo de 0,55x base encerra o
     * drift (AdvanceKartAiDrift: vel > base x 0x8cd mantem). */
    if (kart->hopping) {
        kart->hop_y += kart->hop_vy;
        kart->hop_vy -= 44.0f / 4096.0f; /* 0x2b9>>4 = 43,6 */
        if (kart->hop_y <= 0.0f) {
            kart->hop_y = 0.0f;
            kart->hop_vy = 0.0f;
            kart->hopping = 0;
        }
    }
    if (kart->drift_dir != 0) {
        kart->drift_frames++;
        if (!kart->hopping &&
            kart->speed <= base_speed * (0x8cd / 4096.0f)) {
            kart->drift_dir = 0;
            kart->drift_frames = 0;
        } else if (!kart->hopping) {
            float target = kart->drift_dir * (4319.0f / 4096.0f);
            kart->turn_angle += kart->drift_dir * (147.0f / 4096.0f);
            if ((kart->drift_dir > 0 && kart->turn_angle > target) ||
                (kart->drift_dir < 0 && kart->turn_angle < target))
                kart->turn_angle = target;
        }
    } else if (!kart->hopping && kart->turn_angle != 0.0f) {
        float decay = 0.023f; /* mTurnAngleStep default */
        if (kart->turn_angle > 0.0f) {
            kart->turn_angle -= decay;
            if (kart->turn_angle < 0.0f) kart->turn_angle = 0.0f;
        } else {
            kart->turn_angle += decay;
            if (kart->turn_angle > 0.0f) kart->turn_angle = 0.0f;
        }
    }
    kart->yaw = kart->move_yaw + kart->turn_angle;
    /* Y semente: interpola entre prev/link pela proximidade XZ
     * (o desenho usa o chao KCL quando o asset existe). */
    {
        float ax = path->pos[prev][0], az = path->pos[prev][2];
        float bx = path->pos[link][0], bz = path->pos[link][2];
        float ex = bx - ax, ez = bz - az;
        float len2 = ex * ex + ez * ez;
        float t = len2 > 0.001f
            ? ((kart->pos[0] - ax) * ex + (kart->pos[2] - az) * ez) /
              len2
            : 1.0f;
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        kart->pos[1] = path->pos[prev][1] +
                       (path->pos[link][1] - path->pos[prev][1]) * t;
    }
}

/* Colisao da cerimonia com paredes KCL (fase 10, ver scene.h).
 * Ponto mais proximo do centro no triangulo XZ (baricentrico
 * clampado as arestas); centro dentro do tri = empurra pela
 * normal XZ do tri (orientada p/ longe do centroide da pista
 * nao existe aqui: usa o lado de onde o kart veio, aproximado
 * pela direcao -move_yaw... na pratica o centro dentro so
 * acontece se o passo cruzou a parede inteira; a normal do
 * tri com sinal do produto vetorial XZ decide o lado). */
int scene_award_collide_walls(SceneAwardKart *kart,
                              const float *wall_tris, int tri_count,
                              float ground_y, float radius)
{
    if (!kart || !wall_tris || tri_count <= 0 || radius <= 0.0f)
        return 0;
    int hits = 0;
    for (int pass = 0; pass < 2; pass++) {
        int pushed = 0;
        for (int i = 0; i < tri_count; i++) {
            const float *t = wall_tris + i * 9;
            float ymin = t[1], ymax = t[1];
            for (int v = 1; v < 3; v++) {
                if (t[v * 3 + 1] < ymin) ymin = t[v * 3 + 1];
                if (t[v * 3 + 1] > ymax) ymax = t[v * 3 + 1];
            }
            if (ymax < ground_y || ymin > ground_y + 2.0f) continue;
            float px = kart->pos[0], pz = kart->pos[2];
            /* ponto mais proximo: projecao baricentrica clampada
             * via arestas (tri de parede e quase vertical: a
             * projecao XZ e uma faixa fina). */
            float best_d2 = 1e30f, bx = px, bz = pz;
            for (int e = 0; e < 3; e++) {
                int f = (e + 1) % 3;
                float ax = t[e * 3], az = t[e * 3 + 2];
                float ex = t[f * 3] - ax, ez = t[f * 3 + 2] - az;
                float l2 = ex * ex + ez * ez;
                float u = l2 > 1e-9f
                    ? ((px - ax) * ex + (pz - az) * ez) / l2 : 0.0f;
                if (u < 0.0f) u = 0.0f;
                if (u > 1.0f) u = 1.0f;
                float cx = ax + ex * u, cz = az + ez * u;
                float dx = px - cx, dz = pz - cz;
                float d2 = dx * dx + dz * dz;
                if (d2 < best_d2) { best_d2 = d2; bx = cx; bz = cz; }
            }
            /* inside of the projecao XZ do tri? */
            float d = (t[5] - t[8]) * (t[0] - t[6]) +
                      (t[6] - t[3]) * (t[2] - t[8]);
            int inside = 0;
            if (d > 1e-9f || d < -1e-9f) {
                float a = ((t[5] - t[8]) * (px - t[6]) +
                           (t[6] - t[3]) * (pz - t[8])) / d;
                float b = ((t[8] - t[2]) * (px - t[6]) +
                           (t[0] - t[6]) * (pz - t[8])) / d;
                inside = a >= 0.0f && b >= 0.0f && a + b <= 1.0f;
            }
            if (inside) {
                /* normal XZ do tri (produto vetorial), lado
                 * oposto ao movimento: empurra p/ tras. */
                float e1x = t[3] - t[0], e1y = t[4] - t[1];
                float e1z = t[5] - t[2];
                float e2x = t[6] - t[0], e2y = t[7] - t[1];
                float e2z = t[8] - t[2];
                float nx = e1y * e2z - e1z * e2y;
                float nz = e1z * e2x - e1x * e2z;
                float nl = sqrtf(nx * nx + nz * nz);
                if (nl < 1e-6f) continue;
                nx /= nl; nz /= nl;
                float fwd_x = -sinf(kart->move_yaw);
                float fwd_z = -cosf(kart->move_yaw);
                if (nx * fwd_x + nz * fwd_z > 0.0f) {
                    nx = -nx; nz = -nz;
                }
                kart->pos[0] = bx + nx * radius;
                kart->pos[2] = bz + nz * radius;
                hits++; pushed = 1;
            } else if (best_d2 < radius * radius) {
                float dist = sqrtf(best_d2);
                if (dist < 1e-6f) continue;
                float push = (radius - dist) / dist;
                kart->pos[0] += (px - bx) * push;
                kart->pos[2] += (pz - bz) * push;
                hits++; pushed = 1;
            }
        }
        if (!pushed) break;
    }
    return hits;
}
