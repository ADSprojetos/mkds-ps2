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

/* ---------- defaults of new game ---------- */
void save_defaults(MkdsSave *out)
{
    memset(out, 0, sizeof(*out));
    out->magic = MKDS_SAVE_MAGIC;
    out->version = MKDS_SAVE_VERSION;
    /* MKDS: comeca com Mushroom+Flower (Nitro) e Shell+Banana
     * (Retro); Star/Special/Leaf/Lightning destravam no GP. */
    out->cups_unlocked = (u8)((1u << 0) | (1u << 1) | (1u << 4) |
                              (1u << 5));
    for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
        out->cups_unlocked_by_cc[cc] = out->cups_unlocked;
    out->kart_appear_level = 1;
    out->cc_unlocked = (u8)((1u << MKDS_CC_50) | (1u << MKDS_CC_100) |
                            (1u << MKDS_CC_150)); /* Mirror: locked */
    out->chars_unlocked = 0x00FF; /* 8 iniciais; Daisy/Dry Bones/
                                     Waluigi/R.O.B. sao desbloqueaveis */
    /* 2 karts por personagem no inicio (padrao + tematico); o 3o
     * destrava com trofeus, como no jogo original. */
    out->karts_unlocked = 0;
    for (int c = 0; c < 12; c++)
        out->karts_unlocked |= (3ull << (c * 3));
    memset(out->tt_char, 0xFF, sizeof(out->tt_char));
    memset(out->tt_kart, 0xFF, sizeof(out->tt_kart));
    out->options[0] = 8;  /* music */
    out->options[1] = 8;  /* effects */
    out->options[2] = 0;  /* minimap normal */
    out->options[3] = 1;  /* rumble on */
    out->options[4] = 0xA5; /* sound already migrado/ligado (see below) */
    out->last_mode = 0;   /* Grand Prix */
    out->last_cc = MKDS_CC_50;
    out->last_char = 0;   /* Mario */
    out->last_kart = 0;   /* Standard MR */
}


/* ---------- desbloqueios derivados / saneamento (frente 25) ----------
 * Regras do original (decompilacao gp_records_killer.c
 * SetSecretMessageFlags* + Mario Wiki/GameFAQs; mesmas de
 * f6_unlocked_cups/f6_mirror_unlocked/f6_unlocked_secret_chars/
 * f6_kart_appear_level em fase6.c, duplicadas aqui p/ o save nao
 * depender do link do fase6.c -- menu_host_test linka so menu+save):
 *  copa (por cilindrada!): Star=ouro Mushroom+Flower, Special=
 *    ouro Star, Leaf=ouro Shell+Banana, Lightning=ouro Leaf;
 *    Mushroom/Flower/Shell/Banana sempre abertas;
 *  Daisy=ouro Lightning 50, Dry Bones=ouro Special 50 (ordem do
 *    menu: 8 Daisy, 9 Dry Bones), Waluigi=ouro Lightning 100,
 *    R.O.B.=ouro Special OU Lightning no Mirror;
 *  Mirror=ouro Special+Lightning 150;
 *  karts nivel 2 (3o proprio)=ouro Special 100, nivel 3 (7 por
 *    personagem)=ouro Special OU Lightning 150, nivel 4 (todos)=
 *    ouro Special+Lightning Mirror.
 * Ouro na copa final implica ouro nas anteriores da classe (a copa
 * so abre com eles), entao a condicao curta e' equivalente em jogo
 * legitimo. Nunca re-tranca: bit gravado fica, derivado entra por
 * OR -- flag do original tambem persiste. */
void save_recompute_unlocks(MkdsSave *out)
{
    if (!out) return;
    for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
        for (int cup = 0; cup < 8; cup++) {
            if (out->trophy[cc][cup] > 3) out->trophy[cc][cup] = 3;
            if (out->stars[cc][cup] > 3) out->stars[cc][cup] = 3;
        }
    for (int i = 0; i < 63; i++)
        if (out->mission_rank[i] > 6) out->mission_rank[i] = 6;
    for (int i = 0; i < 32; i++) {
        if (out->tt_char[i] > 11) out->tt_char[i] = 0xFF;
        if (out->tt_kart[i] > 35) out->tt_kart[i] = 0xFF;
        if (!out->best_total_ms[i]) {
            out->tt_char[i] = 0xFF;
            out->tt_kart[i] = 0xFF;
        }
    }
    if (out->last_mode > 4) out->last_mode = 0;
    if (out->last_cc >= MKDS_CC_COUNT) out->last_cc = MKDS_CC_50;
    if (out->last_char > 11) out->last_char = 0;
    if (out->last_kart > 35) out->last_kart = 0;

    const u8 base_cups = (u8)((1u << 0) | (1u << 1) | (1u << 4) |
                              (1u << 5));
    u8 legacy = 0;
    for (int cc = 0; cc < MKDS_CC_COUNT; cc++) {
        const u8 *t = out->trophy[cc];
        u8 mask = base_cups;
        if (t[0] == 3 && t[1] == 3) mask |= 1u << 2; /* Star */
        if (t[2] == 3) mask |= 1u << 3;              /* Special */
        if (t[4] == 3 && t[5] == 3) mask |= 1u << 6; /* Leaf */
        if (t[6] == 3) mask |= 1u << 7;              /* Lightning */
        out->cups_unlocked_by_cc[cc] |= mask;
        legacy |= out->cups_unlocked_by_cc[cc];
    }
    out->cups_unlocked = legacy;

    out->chars_unlocked = (u16)((out->chars_unlocked & 0x0FFF) |
                                0x00FF);
    if (out->trophy[MKDS_CC_50][7] == 3)
        out->chars_unlocked |= 1u << 8;   /* Daisy */
    if (out->trophy[MKDS_CC_50][3] == 3)
        out->chars_unlocked |= 1u << 9;   /* Dry Bones */
    if (out->trophy[MKDS_CC_100][7] == 3)
        out->chars_unlocked |= 1u << 10;  /* Waluigi */
    if (out->trophy[MKDS_CC_MIRROR][3] == 3 ||
        out->trophy[MKDS_CC_MIRROR][7] == 3)
        out->chars_unlocked |= 1u << 11;  /* R.O.B. */

    out->cc_unlocked = (u8)((out->cc_unlocked & 0x0F) |
                            (1u << MKDS_CC_50) | (1u << MKDS_CC_100) |
                            (1u << MKDS_CC_150));
    if (out->trophy[MKDS_CC_150][3] == 3 &&
        out->trophy[MKDS_CC_150][7] == 3)
        out->cc_unlocked |= 1u << MKDS_CC_MIRROR;

    int level = 1;
    if (out->trophy[MKDS_CC_100][3] == 3) level = 2;
    if (out->trophy[MKDS_CC_150][3] == 3 ||
        out->trophy[MKDS_CC_150][7] == 3) level = 3;
    if (out->trophy[MKDS_CC_MIRROR][3] == 3 &&
        out->trophy[MKDS_CC_MIRROR][7] == 3) level = 4;
    if (out->kart_appear_level > level &&
        out->kart_appear_level <= 4)
        level = out->kart_appear_level;
    out->kart_appear_level = (u8)level;

    out->karts_unlocked &= ((1ull << 36) - 1ull);
    for (int c = 0; c < 12; c++) {
        out->karts_unlocked |= (3ull << (c * 3)); /* Standard+signature */
        if (level >= 2)
            out->karts_unlocked |= (1ull << (c * 3 + 2)); /* 3o own */
    }
    /* Pedido do ADRIANO: tudo liberado na build definitiva --
     * todos os personagens, copas/pistas, Mirror e karts. */
    out->cups_unlocked = 0xFF;
    for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
        out->cups_unlocked_by_cc[cc] = 0xFF;
    out->cc_unlocked = 0x0F;
    out->chars_unlocked = 0x0FFF;
    out->kart_appear_level = 4;
    out->karts_unlocked = (1ull << 36) - 1ull;
}

/* ---------- serializacao v2 ----------
 * Offsets fixos (nao mudar sem subir a versao):
 *   0 magic, 4 version, 8 tamanho total, 12 cups, 13 cc,
 *   14 chars(u16), 16 karts(u64), 24 trophy[32], 56 stars[32],
 *   88 mission_rank[63], 151 pad, 152 best_lap[32]u32,
 *   280 best_total[32]u32, 408 tt_char[32], 440 tt_kart[32],
 *   472 emblem[512], 984 options[8], 992 last[4],
 *   996 cups_by_cc[4], 1000 kart_appear_level, 1001 marca 0xC5
 *   (frente 25; save sem marca = folga zerada de build antiga),
 *   1002..1019 folga, 1020 checksum. */
u32 save_serialized_size(void) { return MKDS_SAVE_V2_SIZE; }

int save_serialize(const MkdsSave *in, u8 *buf, u32 cap)
{
    if (!in || !buf || cap < MKDS_SAVE_V2_SIZE)
        return -1;
    memset(buf, 0, MKDS_SAVE_V2_SIZE);
    put_u32(buf + 0, MKDS_SAVE_MAGIC);
    put_u32(buf + 4, MKDS_SAVE_VERSION);
    put_u32(buf + 8, MKDS_SAVE_V2_SIZE);
    {   /* legada = OR of the classes (build old); base always */
        u8 legacy = 0;
        for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
            legacy |= (u8)(in->cups_unlocked_by_cc[cc] | 0x33);
        buf[12] = legacy;
    }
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
    for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
        buf[996 + cc] = (u8)(in->cups_unlocked_by_cc[cc] | 0x33);
    buf[1000] = in->kart_appear_level >= 1 &&
                in->kart_appear_level <= 4
                    ? in->kart_appear_level : 1;
    buf[1001] = 0xC5; /* front 25: folga 996..1000 valid */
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
    /* Som ligado (2026-12-22, relato do ADRIANO: jogo mudo):
     * save de build intermediaria gravava options[0]=0 (e
     * options[1]=0) e o clamp antigo so corrigia >10 -- a
     * musica ficava em volume 0 p/ sempre, mesmo com o audsrv
     * funcionando. Migracao unica: options[4] era folga (0 nos
     * saves antigos); sem a marca 0xA5, volume 0 vira 8 (ligado)
     * e a marca e' gravada no proximo save. Com a marca, 0 e'
     * escolha do jogador na tela de Opcoes e e' respeitado --
     * da p/ mutar de proposito, nao fica mudo por acidente. */
    if (out->options[4] != 0xA5) {
        if (out->options[0] == 0) out->options[0] = 8;
        if (out->options[1] == 0) out->options[1] = 8;
        out->options[4] = 0xA5;
    }
    if (out->options[0] > 10) out->options[0] = 8;
    if (out->options[1] > 10) out->options[1] = 8;
    if (out->options[2] > 2) out->options[2] = 0;
    if (out->options[3] > 1) out->options[3] = 1;
    out->last_mode = buf[992]; out->last_cc = buf[993];
    out->last_char = buf[994]; out->last_kart = buf[995];
    if (buf[1001] == 0xC5) {
        for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
            out->cups_unlocked_by_cc[cc] = buf[996 + cc];
        out->kart_appear_level = buf[1000];
    } else {
        /* Save de build antiga: mascara unica (buf[12]) nao diz a
         * cilindrada -- ignora a folga e deriva por classe dos
         * trofeus no recompute (ouro nunca rebaixa, entao a
         * derivacao recupera exatamente o que foi desbloqueado;
         * antes, terminar copa em outra classe SOBRESCREVIA a
         * mascara e re-trancava copa ja aberta). */
        for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
            out->cups_unlocked_by_cc[cc] = 0;
        out->kart_appear_level = 1;
    }
    save_recompute_unlocks(out);
    out->checksum = get_u32(buf + total - 4);
    return 0;
}

/* v1: offsets do layout gravado by the build old (see top). */
static int deserialize_v1(MkdsSave *out, const u8 *buf, u32 size)
{
    if (size < MKDS_SAVE_V1_SIZE)
        return -1;
    if (get_u32(buf + MKDS_SAVE_V1_SIZE - 4) !=
        checksum_bytes(buf, MKDS_SAVE_V1_SIZE - 4))
        return -3;
    save_defaults(out); /* fields novos ganham defaults */
    out->cups_unlocked = buf[8];
    /* stars[32] do v1 era "per track" sem cc: vira estrelas da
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
            out->tt_char[i] = 0; /* autor unknown no v1 */
    }
    memcpy(out->emblem, buf + 300, 512);
    /* v1 nao tinha matriz de trofeus nem classe na mascara:
     * preserva o progresso aplicando a mascara legada a todas as
     * classes (mais permissivo que o original, nunca re-tranca
     * o que o jogador ja tinha na era v1). */
    for (int cc = 0; cc < MKDS_CC_COUNT; cc++)
        out->cups_unlocked_by_cc[cc] |= out->cups_unlocked;
    save_recompute_unlocks(out);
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
    return -4; /* version futura/desconhecida: not use */
}

/* ---------- Memory Card (only no EE) ---------- */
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

/* Tries mc0 e after mc1. Returns a port with card formatado, or -1. */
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

/* Impls rodam in the thread of MC; result in g_mc_result. */
static int save_mc_load_impl(void)
{
    int port = find_card();
    if (port < 0)
        return -1;
    int cmd, ret;
    mcOpen(port, 0, SAVE_FILE, O_RDONLY);
    mcSync(0, &cmd, &ret);
    if (ret < 0)
        return -2; /* still not exists save: normal in the 1a time */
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
    mcMkDir(port, 0, SAVE_DIR); /* error if already exists: ignorar */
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

/* ---- wrapper with timeout (thread + cap of 3 s) ---- */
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
/* 0 = finished (g_mc_result vale); -5 = timeout/sem thread. */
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
    th.initial_priority = 80; /* below do game, as o audio */
    int tid = CreateThread(&th);
    if (tid < 0 || StartThread(tid, NULL) < 0) {
        g_mc_broken = 1;
        return -5;
    }
    for (int waited = 0; waited < 3000 && !g_mc_done; waited += 10)
        DelayThread(10 * 1000);
    if (!g_mc_done) {
        g_mc_broken = 1; /* not disputar libmc with a abandonada */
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
