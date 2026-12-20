/* Save nativo no Memory Card (mc0:/mc1:) via libmc + serializacao
 * pura versionada. Formato proprio (NAO e o save do DS).
 *
 * v1 (816 bytes): struct original gravada crua pelo build da fase 2
 *   (layout EE: magic, version, cups_unlocked, stars[32], padding,
 *   best_lap_ms[32], best_total_ms[32], emblem[512], checksum).
 * v2 (1024 bytes): cabecalho magic/version/tamanho + campos em
 *   little-endian explicito + checksum nos ultimos 4 bytes. Inclui
 *   desbloqueios, trofeus/estrelas por cc x copa, recordes TT com
 *   personagem/kart, ranking de missoes, emblema, opcoes e ultima
 *   selecao. Folga zerada no fim p/ campos futuros sem quebrar v2.
 * Checksum: h = h*33 + byte, sobre todos os bytes antes dele
 * (mesma funcao do v1).
 *
 * As funcoes puras (save_defaults/serialize/deserialize) nao usam
 * libmc e rodam no host test (tests/menu_host_test.c, compilar com
 * -DMKDS_HOST_TEST p/ pular a parte de Memory Card).
 * Todas as chamadas libmc sao assincronas: sempre mcSync apos cada
 * uma. Ghost de Time Trial vai em arquivo separado (fase do TT). */
#include <string.h>
#include "mkds_ps2.h"

#define SAVE_DIR  "MKDSPS2"
#define SAVE_FILE "MKDSPS2/MKDSPS2.SAV"

/* ---------- helpers little-endian ---------- */
static void put_u32(u8 *p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16);
    p[3] = (u8)(v >> 24);
}
static u32 get_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) |
           ((u32)p[3] << 24);
}
static u32 checksum_bytes(const u8 *p, u32 n)
{
    u32 sum = 0;
    for (u32 i = 0; i < n; i++)
        sum = sum * 33u + p[i];
    return sum;
}

/* ---------- defaults de novo jogo ---------- */
void save_defaults(MkdsSave *out)
{
    memset(out, 0, sizeof(*out));
    out->magic = MKDS_SAVE_MAGIC;
    out->version = MKDS_SAVE_VERSION;
    /* MKDS: comeca com Mushroom+Flower (Nitro) e Shell+Banana
     * (Retro); Star/Special/Leaf/Lightning destravam no GP. */
    out->cups_unlocked = (u8)((1u << 0) | (1u << 1) | (1u << 4) |
                              (1u << 5));
    out->cc_unlocked = (u8)((1u << MKDS_CC_50) | (1u << MKDS_CC_100) |
                            (1u << MKDS_CC_150)); /* Mirror: bloqueado */
    out->chars_unlocked = 0x00FF; /* 8 iniciais; Daisy/Dry Bones/
                                     Waluigi/R.O.B. sao desbloqueaveis */
    /* 2 karts por personagem no inicio (padrao + tematico); o 3o
     * destrava com trofeus, como no jogo original. */
    out->karts_unlocked = 0;
    for (int c = 0; c < 12; c++)
        out->karts_unlocked |= (3ull << (c * 3));
    memset(out->tt_char, 0xFF, sizeof(out->tt_char));
    memset(out->tt_kart, 0xFF, sizeof(out->tt_kart));
    out->options[0] = 8;  /* musica */
    out->options[1] = 8;  /* efeitos */
    out->options[2] = 0;  /* minimapa normal */
    out->options[3] = 1;  /* vibracao ligada */
    out->last_mode = 0;   /* Grand Prix */
    out->last_cc = MKDS_CC_50;
    out->last_char = 0;   /* Mario */
    out->last_kart = 0;   /* Standard MR */
}

/* ---------- serializacao v2 ----------
 * Offsets fixos (nao mudar sem subir a versao):
 *   0 magic, 4 version, 8 tamanho total, 12 cups, 13 cc,
 *   14 chars(u16), 16 karts(u64), 24 trophy[32], 56 stars[32],
 *   88 mission_rank[63], 151 pad, 152 best_lap[32]u32,
 *   280 best_total[32]u32, 408 tt_char[32], 440 tt_kart[32],
 *   472 emblem[512], 984 options[8], 992 last[4], 996..1019 folga,
 *   1020 checksum. */
u32 save_serialized_size(void) { return MKDS_SAVE_V2_SIZE; }

int save_serialize(const MkdsSave *in, u8 *buf, u32 cap)
{
    if (!in || !buf || cap < MKDS_SAVE_V2_SIZE)
        return -1;
    memset(buf, 0, MKDS_SAVE_V2_SIZE);
    put_u32(buf + 0, MKDS_SAVE_MAGIC);
    put_u32(buf + 4, MKDS_SAVE_VERSION);
    put_u32(buf + 8, MKDS_SAVE_V2_SIZE);
    buf[12] = in->cups_unlocked;
    buf[13] = in->cc_unlocked;
    buf[14] = (u8)in->chars_unlocked;
    buf[15] = (u8)(in->chars_unlocked >> 8);
    put_u32(buf + 16, (u32)in->karts_unlocked);
    put_u32(buf + 20, (u32)(in->karts_unlocked >> 32));
    memcpy(buf + 24, in->trophy, 32);
    memcpy(buf + 56, in->stars, 32);
    memcpy(buf + 88, in->mission_rank, 63);
    for (int i = 0; i < 32; i++) {
        put_u32(buf + 152 + i * 4, in->best_lap_ms[i]);
        put_u32(buf + 280 + i * 4, in->best_total_ms[i]);
    }
    memcpy(buf + 408, in->tt_char, 32);
    memcpy(buf + 440, in->tt_kart, 32);
    memcpy(buf + 472, in->emblem, 512);
    memcpy(buf + 984, in->options, 8);
    buf[992] = in->last_mode; buf[993] = in->last_cc;
    buf[994] = in->last_char; buf[995] = in->last_kart;
    put_u32(buf + MKDS_SAVE_V2_SIZE - 4,
            checksum_bytes(buf, MKDS_SAVE_V2_SIZE - 4));
    return (int)MKDS_SAVE_V2_SIZE;
}

static int deserialize_v2(MkdsSave *out, const u8 *buf, u32 size)
{
    if (size < MKDS_SAVE_V2_SIZE)
        return -1;
    u32 total = get_u32(buf + 8);
    if (total < MKDS_SAVE_V2_SIZE || total > size)
        return -2;
    if (get_u32(buf + total - 4) != checksum_bytes(buf, total - 4))
        return -3;
    save_defaults(out);
    out->cups_unlocked = buf[12];
    out->cc_unlocked = buf[13];
    out->chars_unlocked = (u16)(buf[14] | (buf[15] << 8));
    out->karts_unlocked = (u64)get_u32(buf + 16) |
                          ((u64)get_u32(buf + 20) << 32);
    memcpy(out->trophy, buf + 24, 32);
    memcpy(out->stars, buf + 56, 32);
    memcpy(out->mission_rank, buf + 88, 63);
    for (int i = 0; i < 32; i++) {
        out->best_lap_ms[i] = get_u32(buf + 152 + i * 4);
        out->best_total_ms[i] = get_u32(buf + 280 + i * 4);
    }
    memcpy(out->tt_char, buf + 408, 32);
    memcpy(out->tt_kart, buf + 440, 32);
    memcpy(out->emblem, buf + 472, 512);
    memcpy(out->options, buf + 984, 8);
    /* Fase 18: clamp -- save de build intermediaria com
     * options[0]=0 deixava a musica muda p/ sempre (vol 0). */
    if (out->options[0] > 10) out->options[0] = 8;
    if (out->options[1] > 10) out->options[1] = 8;
    if (out->options[2] > 2) out->options[2] = 0;
    if (out->options[3] > 1) out->options[3] = 1;
    out->last_mode = buf[992]; out->last_cc = buf[993];
    out->last_char = buf[994]; out->last_kart = buf[995];
    out->checksum = get_u32(buf + total - 4);
    return 0;
}

/* v1: offsets do layout gravado pelo build antigo (ver topo). */
static int deserialize_v1(MkdsSave *out, const u8 *buf, u32 size)
{
    if (size < MKDS_SAVE_V1_SIZE)
        return -1;
    if (get_u32(buf + MKDS_SAVE_V1_SIZE - 4) !=
        checksum_bytes(buf, MKDS_SAVE_V1_SIZE - 4))
        return -3;
    save_defaults(out); /* campos novos ganham defaults */
    out->cups_unlocked = buf[8];
    /* stars[32] do v1 era "por pista" sem cc: vira estrelas da
     * copa correspondente em 50cc (melhor migracao possivel). */
    for (int i = 0; i < 32; i++) {
        u8 s = buf[9 + i];
        if (s > 3) s = 3;
        if (s > out->stars[MKDS_CC_50][i / 4])
            out->stars[MKDS_CC_50][i / 4] = s;
    }
    for (int i = 0; i < 32; i++) {
        out->best_lap_ms[i] = get_u32(buf + 44 + i * 4);
        out->best_total_ms[i] = get_u32(buf + 172 + i * 4);
        if (out->best_total_ms[i])
            out->tt_char[i] = 0; /* autor desconhecido no v1 */
    }
    memcpy(out->emblem, buf + 300, 512);
    return 0;
}

int save_deserialize(MkdsSave *out, const u8 *buf, u32 size)
{
    if (!out || !buf || size < 12)
        return -1;
    if (get_u32(buf + 0) != MKDS_SAVE_MAGIC)
        return -2;
    u32 version = get_u32(buf + 4);
    if (version == 1)
        return deserialize_v1(out, buf, size);
    if (version == MKDS_SAVE_VERSION)
        return deserialize_v2(out, buf, size);
    return -4; /* versao futura/desconhecida: nao usar */
}

/* ---------- Memory Card (so no EE) ---------- */
#ifndef MKDS_HOST_TEST
#include <libmc.h>
#include <fcntl.h>
#include <kernel.h>
#include <delaythread.h>
#include <stdio.h>

/* Fase 14 frente F: mcSync(0) espera SEM timeout. Se MCMAN/
 * MCSERV nao subirem ou o card travar no IOP, o boot ficava
 * preso na leitura do save (tela parada). Agora toda operacao
 * de MC roda em thread com teto de 3 s (mesmo padrao do
 * watchdog de audio): estourou, abandona a thread, segue com
 * defaults e desativa MC na sessao (g_mc_broken) p/ nao
 * disputar a libmc com a thread abandonada. Buffers de
 * entrada/saida passam por bounce estatico: a thread tardia
 * nunca escreve na memoria do chamador. */
static volatile int g_mc_broken = 0;
static volatile int g_mc_done = 0;
static int g_mc_result = 0;
static u8 g_mc_bounce[66 * 1024];
static MkdsSave g_mc_tmp_save;
static u8 g_mc_thread_stack[32 * 1024] __attribute__((aligned(16)));

int save_mc_init(void)
{
    return mcInit(MC_TYPE_MC);
}

/* Tenta mc0 e depois mc1. Retorna a porta com card formatado, ou -1. */
static int find_card(void)
{
    for (int port = 0; port < 2; port++) {
        int type, free_kb, format, ret, cmd;
        mcGetInfo(port, 0, &type, &free_kb, &format);
        mcSync(0, &cmd, &ret);
        if (ret >= 0 && type == MC_TYPE_PS2 && format)
            return port;
    }
    return -1;
}

/* Impls rodam na thread de MC; resultado em g_mc_result. */
static int save_mc_load_impl(void)
{
    int port = find_card();
    if (port < 0)
        return -1;
    int cmd, ret;
    mcOpen(port, 0, SAVE_FILE, O_RDONLY);
    mcSync(0, &cmd, &ret);
    if (ret < 0)
        return -2; /* ainda nao existe save: normal na 1a vez */
    int fd = ret;
    mcRead(fd, g_mc_bounce, MKDS_SAVE_V2_SIZE);
    mcSync(0, &cmd, &ret);
    int rd = ret;
    mcClose(fd);
    mcSync(0, &cmd, &ret);
    /* Aceita arquivo v1 (816 B) ou v2 (1024 B); deserialize valida
     * magic/versao/checksum e migra v1 em memoria. Vai p/ o tmp:
     * o wrapper so copia p/ o chamador se terminar no prazo. */
    if (rd < (int)MKDS_SAVE_V1_SIZE)
        return -3;
    return save_deserialize(&g_mc_tmp_save, g_mc_bounce,
                            (u32)rd) == 0 ? 0 : -3;
}

static int save_mc_store_impl(int n)
{
    int port = find_card();
    if (port < 0)
        return -1;
    int cmd, ret;
    mcMkDir(port, 0, SAVE_DIR); /* erro se ja existe: ignorar */
    mcSync(0, &cmd, &ret);
    mcOpen(port, 0, SAVE_FILE, O_CREAT | O_WRONLY);
    mcSync(0, &cmd, &ret);
    if (ret < 0)
        return -2;
    int fd = ret;
    mcWrite(fd, g_mc_bounce, n);
    mcSync(0, &cmd, &ret);
    int wr = ret;
    mcClose(fd);
    mcSync(0, &cmd, &ret);
    return (wr == n) ? 0 : -3;
}
static int ghost_mc_store_impl(const char *filename, u32 len)
{
    int port = find_card();
    if (port < 0 || !filename) return -1;
    int cmd, ret;
    mcMkDir(port, 0, SAVE_DIR); mcSync(0, &cmd, &ret);
    mcOpen(port, 0, filename, O_CREAT | O_WRONLY);
    mcSync(0, &cmd, &ret);
    if (ret < 0) return -2;
    int fd = ret;
    mcWrite(fd, g_mc_bounce, (int)len); mcSync(0, &cmd, &ret);
    int wr = ret;
    mcClose(fd); mcSync(0, &cmd, &ret);
    return wr == (int)len ? 0 : -3;
}
static int ghost_mc_load_impl(const char *filename, u32 cap)
{
    int port = find_card();
    if (port < 0 || !filename) return -1;
    int cmd, ret;
    mcOpen(port, 0, filename, O_RDONLY); mcSync(0, &cmd, &ret);
    if (ret < 0) return -2;
    int fd = ret;
    mcRead(fd, g_mc_bounce, (int)cap); mcSync(0, &cmd, &ret);
    int rd = ret;
    mcClose(fd); mcSync(0, &cmd, &ret);
    return rd;
}

/* ---- wrapper com timeout (thread + teto de 3 s) ---- */
enum { MC_OP_LOAD, MC_OP_STORE, MC_OP_GHOST_STORE, MC_OP_GHOST_LOAD };
static int g_mc_op;
static const char *g_mc_filename;
static u32 g_mc_len;
static void mc_thread(void *arg)
{
    (void)arg;
    int r;
    switch (g_mc_op) {
    case MC_OP_LOAD:        r = save_mc_load_impl(); break;
    case MC_OP_STORE:       r = save_mc_store_impl((int)g_mc_len); break;
    case MC_OP_GHOST_STORE: r = ghost_mc_store_impl(g_mc_filename,
                                                    g_mc_len); break;
    default:                r = ghost_mc_load_impl(g_mc_filename,
                                                   g_mc_len); break;
    }
    g_mc_result = r;
    g_mc_done = 1;
    ExitDeleteThread();
}
/* 0 = terminou (g_mc_result vale); -5 = timeout/sem thread. */
static int mc_run_timed(int op, const char *filename, u32 len)
{
    if (g_mc_broken) return -5;
    g_mc_op = op; g_mc_filename = filename; g_mc_len = len;
    g_mc_done = 0; g_mc_result = -5;
    ee_thread_t th;
    memset(&th, 0, sizeof(th));
    th.func = (void *)mc_thread;
    th.stack = g_mc_thread_stack;
    th.stack_size = (int)sizeof(g_mc_thread_stack);
    th.gp_reg = &_gp;
    th.initial_priority = 80; /* abaixo do jogo, como o audio */
    int tid = CreateThread(&th);
    if (tid < 0 || StartThread(tid, NULL) < 0) {
        printf("MKDS-PS2 save: thread de MC nao subiu\n");
        g_mc_broken = 1;
        return -5;
    }
    for (int waited = 0; waited < 3000 && !g_mc_done; waited += 10)
        DelayThread(10 * 1000);
    if (!g_mc_done) {
        printf("MKDS-PS2 save: timeout 3s no Memory Card (op %d), "
               "seguindo sem MC\n", op);
        g_mc_broken = 1; /* nao disputar libmc com a abandonada */
        return -5;
    }
    return 0;
}

int save_mc_load(MkdsSave *out)
{
    if (!out) return -1;
    if (mc_run_timed(MC_OP_LOAD, NULL, 0) != 0) return -5;
    if (g_mc_result == 0) *out = g_mc_tmp_save;
    return g_mc_result;
}
int save_mc_store(const MkdsSave *in)
{
    if (!in) return -1;
    int n = save_serialize(in, g_mc_bounce, MKDS_SAVE_V2_SIZE);
    if (n < 0) return -4;
    if (mc_run_timed(MC_OP_STORE, NULL, (u32)n) != 0) return -5;
    return g_mc_result;
}
int ghost_mc_store_file(const char *filename, const u8 *buf, u32 len)
{
    if (!filename || !buf || len > sizeof(g_mc_bounce)) return -1;
    memcpy(g_mc_bounce, buf, len);
    if (mc_run_timed(MC_OP_GHOST_STORE, filename, len) != 0)
        return -5;
    return g_mc_result;
}
int ghost_mc_load_file(const char *filename, u8 *buf, u32 cap)
{
    if (!filename || !buf || cap > sizeof(g_mc_bounce)) return -1;
    if (mc_run_timed(MC_OP_GHOST_LOAD, filename, cap) != 0)
        return -5;
    if (g_mc_result > 0) {
        u32 n = (u32)g_mc_result < cap ? (u32)g_mc_result : cap;
        memcpy(buf, g_mc_bounce, n);
    }
    return g_mc_result;
}
#endif /* MKDS_HOST_TEST */
