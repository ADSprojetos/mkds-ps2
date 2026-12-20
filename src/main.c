/* MKDS-PS2 fase 4 - jogo offline com menus/modos (sem assets no ELF).
 * Fluxo: titulo -> menu principal -> modo (GP/TT/VS/Battle/Mission)
 * -> cilindrada -> personagem -> kart -> copa/pista -> intro flyover
 * -> corrida -> resultados/podio -> proxima pista (GP) ou menu.
 * Assets externos gerados da ROM europeia do usuario:
 * tracks/t00-t31 (corrida), tracks/b00-b05 (batalha), karts/k00-k26,
 * audio/aNNN.mk2a por pista; track.mk2m/kart.mk2m/race.mk2r/
 * audio.mk2a continuam valendo (assets antigos = Figure-8/Mario).
 * HUD single screen 4:3 CRT (referencia Figure-8 do Rhuan + video
 * MKDSrust): item box topo-esquerda, LAP laranja topo-direita,
 * posicao grande colorida embaixo-esquerda, TIME branco acima do
 * minimapa (so contorno+cabecinhas, sem fundo, aspecto preservado)
 * embaixo-direita. Sem online/WFC, sem touchscreen/microfone. */
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <sbv_patches.h>
#include <libpad.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <gsFontM.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <math.h>

#include "mkds_ps2.h"
#include "mesh.h"
#include "scene.h"
#include "race.h"
#include "audio.h"
#include "menu.h"
#include "modes.h"
#include "items.h"
#include "fase6.h"
#include "mkds_font.h"

#define TRACK_BUF_SIZE (1280 * 1024)
#define KART_BUF_SIZE  (128 * 1024)
/* Fase 14: mk2r com trailer FX14 chega a 158.872 B (t12); com
 * 128 KB o assets_load_file devolvia -2 (GRANDE) e a pista nao
 * abria. 256 KB cobre com folga (c00.mk2r idem). */
#define RACE_BUF_SIZE  (256 * 1024)
#define AUDIO_BUF_SIZE (2200 * 1024)
#define MANIFEST_SIZE  (512 * 1024)
#define KART_SCALE 3.2f

static void load_iop_modules(void)
{
    /* Fase 14 frente F: retorno de cada modulo no log. Se um
     * travar, a tela ja esta azul (main sobe o GS antes daqui);
     * se um falhar, pad/save falham depois nomeados por etapa. */
    printf("MKDS-PS2 boot: SIO2MAN ret=%d\n",
           SifLoadModule("rom0:SIO2MAN", 0, NULL));
    printf("MKDS-PS2 boot: PADMAN ret=%d\n",
           SifLoadModule("rom0:PADMAN", 0, NULL));
    printf("MKDS-PS2 boot: MCMAN ret=%d\n",
           SifLoadModule("rom0:MCMAN", 0, NULL));
    printf("MKDS-PS2 boot: MCSERV ret=%d\n",
           SifLoadModule("rom0:MCSERV", 0, NULL));
}

static GSGLOBAL *init_gs(void)
{
    GSGLOBAL *gs = gsKit_init_global();
    gs->Mode = GS_MODE_NTSC;
    gs->Interlace = GS_INTERLACED;
    gs->Field = GS_FIELD;
    gs->Width = MKDS_SCREEN_W;
    gs->Height = MKDS_SCREEN_H;
    gs->Aspect = GS_ASPECT_4_3;
    gs->PSM = GS_PSM_CT32;
    gs->PSMZ = GS_PSMZ_16;
    gs->DoubleBuffering = GS_SETTING_ON;
    gs->ZBuffering = GS_SETTING_ON;
    gs->PrimAlphaEnable = GS_SETTING_ON;
    gs->Dithering = GS_SETTING_OFF;
    gs->Os_AllocSize = 2 * 1024 * 1024;
    dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC,
                D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
    dmaKit_chan_init(DMA_CHANNEL_GIF);
    gsKit_init_screen(gs);
    /* Equacao normal de alpha (correcao do "fantasma", fase 2.1). */
    gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
    gsKit_set_clamp(gs, GS_CMODE_REPEAT);
    return gs;
}

static void boot_present_n(GSGLOBAL *gs, GSFONTM *font,
                           const char *etapa, int flips)
{
    for (int i = 0; i < flips; i++) {
        /* Clear no azul escuro do xadrez original (66,90,140):
         * hud_draw_boot cobre a tela com o fundo xadrez/back_s. */
        gsKit_clear(gs, GS_SETREG_RGBAQ(66, 90, 140, 0x80, 0x00));
        hud_draw_boot(gs, font, etapa);
        gsKit_queue_exec(gs);
        gsKit_sync_flip(gs);
    }
}

static void boot_present(GSGLOBAL *gs, GSFONTM *font, const char *etapa)
{
    boot_present_n(gs, font, etapa, 2);
}

/* Fase 14 frente F: primeira imagem possivel, sem fonte/UI.
 * hud_draw_boot carrega font.mk2f (~479 KB) + ui/menu.mk2u
 * (~388 KB) preguiçosamente DENTRO do desenho, antes do flip:
 * sem este clear+flip previo, esse tempo inteiro e' tela preta
 * sem diagnostico. Azul chapado na foto = travou antes da
 * fonte/UI (modulos IOP ou a propria carga fonte/menu). */
static void boot_blue(GSGLOBAL *gs)
{
    for (int i = 0; i < 2; i++) {
        gsKit_clear(gs, GS_SETREG_RGBAQ(66, 90, 140, 0x80, 0x00));
        gsKit_queue_exec(gs);
        gsKit_sync_flip(gs);
    }
}

/* ---------- estado global da integracao ---------- */
static GSGLOBAL *g_gs;
static GSFONTM *g_font;
static void *track_buf, *race_buf, *audio_buf, *manifest_buf;
static void *kart_bufs[RACE_KARTS];
static Scene track_scene, kart_scenes[RACE_KARTS];
static int kart_scene_ok[RACE_KARTS];
/* Fase 6 etapa A: piloto animado P_* do jogador + contagem original. */
#define DRIVER_BUF_SIZE (256 * 1024)
#define COUNTDOWN_BUF_SIZE (64 * 1024)
static Scene driver_scene, countdown_scene;
static void *driver_buf, *countdown_buf;
static int driver_ok = 0, countdown_ok = 0;
/* Fase 15F: caixa de item original (box+question do MainRace.carc,
 * ja convertido p/ missoes como model_itembox.mk2m). */
static Scene itembox_scene;
static void *itembox_buf;
static int itembox_ok = 0;
static float drive_offset = 0.0f;   /* frame da pose de direcao (drive) */
static int driver_anim_frame = 0;   /* spin/win/lose */
static int driver_prev_state = 0;   /* 0 drive, 1 spin, 2 win, 3 lose */
/* personagem do menu -> indice no conversor (drivers/dNN) */
static const int char_driver_index[12] =
    { 0, 7, 4, 6, 2, 1, 5, 3, 9, 8, 10, 11 };
static RaceData rd;
static Race race;
static MkdsSave save;
static MenuState menu;
static int have_assets = 0;      /* track+kart+race basicos achados */
static int audio_started = 0, audio_beeped = 0, want_music = 0;
static char cur_audio_name[64] = "";
/* Fase 6B: vozes dos 8 corredores (audio/voiceNN.mk2a por set). */
#define VOICE_BUF_SIZE (96 * 1024)
static void *voice_bufs[8];
static int cur_voice_sets[8], cur_voice_count = 0;
/* Fase 14 frente F (boot travando, fase 13): o boot NAO pre-
 * carrega mais a corrida inteira (~3,3 MB: pista+karts+piloto+
 * audio 1,5 MB+vozes) antes do titulo -- so confere existencia
 * (assets_exists) e o audio do menu entra ja com o titulo na
 * tela (audio_boot_pending, resolvido no loop). Durante cargas
 * longas (corrida/cerimonia), o callback de progresso do
 * assets.c redesenha a tela de carga a cada arquivo: tela
 * parada sem nome de etapa/arquivo nao existe mais. */
static int audio_boot_pending = 0;
/* Fase 15E: musica de titulo/menu (antes NAO existia: o boot
 * carregava o audio da pista 0, tocava so um bip sfx_go no menu
 * e a musica so entrava na corrida -- "a musica ainda e' um
 * problema" no titulo). Original (gSoundRowTable +
 * GetSceneSoundRowIndex, sound_row.c da decompilacao): titulo
 * SEQ0, menus de selecao linha 0x32=SEQ1, opcoes/emblema linha
 * 0x30=SEQ4, recordes linha 0x2f=SEQ6. Fase 16 frente A exporta
 * a004/a006; assets antigos sem eles caem p/ a001 nessas telas
 * (comportamento fase 15, nunca mudo onde antes tocava) e sem
 * a000/a001 caem no anterior (pista 0 residente + bip) com diag
 * nomeando o arquivo ausente. */
static int menu_music_missing[4]; /* a000/a001/a004/a006 ausentes */
/* Fase 16 frente A: flyover da intro (RACE_KIND_START_GP/BATTLE,
 * linhas 1..6 da gSoundRowTable: SEQ9 padrao, SEQ8 cross/mario/
 * old_luigi_gc/pinball, SEQ10 stadium, SEQ13 batalha, SEQ14
 * chefe de missao). O MK2A do flyover (so musica, sem loop)
 * fica residente durante a intro; o da pista e' pre-lido do
 * disco p/ track_audio_buf ainda na tela de carga e so sobe p/
 * a SPU2 no fim da intro (sem leitura de disco na largada),
 * junto das vozes. Assets antigos sem o a00N do flyover: pista
 * residente desde a carga, exatamente como na fase 15. */
static void *track_audio_buf;
static int track_audio_bytes;
static char pending_track_audio[64] = "";
static int pending_voice_sets[8], pending_voice_count = 0;
static int flyover_active = 0;    /* residente e' flyover, pista pendente */
static int flyover_missing_seq[16]; /* SEQ de flyover ausente (cache) */
/* Volta final: jingle SEQ62 embutido (sfx_final_lap) + musica da
 * pista reiniciada a 117% (tempo 0x12c do original). Timer em
 * frames do jingle (3,21 s = 193 frames a 60 Hz); 0 = sem jingle.
 * Sem a amostra (assets antigos) nada muda: musica segue. */
#define FINAL_LAP_JINGLE_FRAMES 193
static int final_lap_timer = 0, final_lap_done = 0;
static int final_lap_fast = 0; /* jingle tocou: pista a 117% */
static char menu_diag_buf[160];
static int g_loading_screen = 0; /* 1 = callback pode redesenhar */
static char g_loading_label[64] = "carregando...";
/* Fase 15D: throttle do progresso. Antes era 1 flip (redesenho
 * + espera de vsync, ate 16,7 ms) POR ARQUIVO: ~21 flips so na
 * carga da corrida = piso de ~0,35 s de espera pura, fora o
 * redesenho da tela de carga, no PS2 real. Agora redesenha a
 * cada 4 arquivos ou 384 KB (o que vier primeiro): ~5 flips na
 * corrida, progresso ainda visivel e nomeado. */
static int g_prog_files_shown = 0;
static u32 g_prog_bytes_shown = 0;
static void boot_progress_cb(const char *name, int file_bytes,
                             u32 session_bytes, int session_files,
                             void *ctx)
{
    (void)ctx; (void)file_bytes;
    if (!g_loading_screen || !g_gs || !g_font) return;
    if (session_files - g_prog_files_shown < 4 &&
        session_bytes - g_prog_bytes_shown < 384u * 1024u)
        return;
    g_prog_files_shown = session_files;
    g_prog_bytes_shown = session_bytes;
    char etapa[160];
    snprintf(etapa, sizeof(etapa), "%s %s (%d arq., %u KB)",
             g_loading_label, name, session_files,
             (unsigned)(session_bytes / 1024));
    boot_present_n(g_gs, g_font, etapa, 1);
}
static void loading_screen_begin(const char *label)
{
    snprintf(g_loading_label, sizeof(g_loading_label), "%s", label);
    assets_progress_reset();
    g_prog_files_shown = 0;
    g_prog_bytes_shown = 0;
    g_loading_screen = 1;
    boot_present(g_gs, g_font, label);
}
static void loading_screen_end(void) { g_loading_screen = 0; }

/* Personagem do menu (0..11) -> primeiro kart no conversor.
 * Conversor: Mario a/b/c, depois b/c por personagem nesta ordem:
 * DK, Toad, Bowser, Peach, Wario, Yoshi, Luigi, Dry Bones, Daisy,
 * Waluigi, R.O.B., Shy Guy. Menu: Mario, Luigi, Peach, Yoshi, Toad,
 * DK, Wario, Bowser, Daisy, Dry Bones, Waluigi, R.O.B. */
static const int char_kart_base[12] =
    { 0, 15, 9, 13, 5, 3, 11, 7, 19, 17, 21, 23 };
static int kart_file_index(int character, int slot)
{
    if (character == 0) return slot;            /* a, b, c */
    if (slot == 0) return char_kart_base[character];     /* padrao ~ b */
    return char_kart_base[character] + (slot - 1);       /* b, c */
}

static void vram_reset(void)
{
    /* Troca de pista/kart: libera a VRAM de texturas e re-sobe a
     * fonte (o alocador do gsKit e' bump, sem free individual). */
    gsKit_vram_clear(g_gs);
    gsKit_fontm_upload(g_gs, g_font);
    menu_ui_invalidate();
    hud_ui_invalidate();
    font_invalidate();
    g_font->Spacing = 0.58f;
    g_font->Align = GSKIT_FALIGN_LEFT;
}

/* Nome do audio da pista no manifest (track.NNN.audio=audio/aNNN.mk2a
 * ou track.NNN de batalha = 32+arena). NULL se nao achar. */
static int manifest_audio_for(int manifest_idx, char *out, int cap)
{
    if (!manifest_buf) return 0;
    char key[40];
    snprintf(key, sizeof(key), "track.%03d.audio=", manifest_idx);
    const char *p = strstr((const char *)manifest_buf, key);
    if (!p) return 0;
    p += strlen(key);
    int n = 0;
    while (p[n] && p[n] != '\n' && p[n] != '\r' && n < cap - 1) n++;
    memcpy(out, p, n); out[n] = 0;
    return n > 0;
}

/* Arquivo de musica desejado na tela de menu atual (NULL =
 * silencio, ex.: resultados, onde a musica ja parou no fim da
 * corrida). idx: 0=titulo a000/SEQ0, 1=menus a001/SEQ1,
 * 2=opcoes/emblema a004/SEQ4, 3=recordes a006/SEQ6. Assets
 * antigos sem a004/a006: volta p/ a001 (fase 15) em vez de
 * ficar mudo ou preso tentando o arquivo ausente. */
static const char *menu_music_file(int *idx)
{
    if (menu.screen == MENU_ST_TITLE) {
        if (idx) *idx = 0;
        return "audio/a000.mk2a";
    }
    if (menu.screen == MENU_ST_RESULTS) return NULL;
    if (menu.screen == MENU_ST_OPTIONS ||
        menu.screen == MENU_ST_EMBLEM) {
        if (!menu_music_missing[2]) {
            if (idx) *idx = 2;
            return "audio/a004.mk2a";
        }
    } else if (menu.screen == MENU_ST_RECORDS) {
        if (!menu_music_missing[3]) {
            if (idx) *idx = 3;
            return "audio/a006.mk2a";
        }
    }
    if (idx) *idx = 1;
    return "audio/a001.mk2a";
}

/* Chamar todo frame em ST_MENU (depois de audio_poll_frame):
 * troca o MK2A residente quando a tela pede outra musica
 * (titulo->menu, corrida->titulo) e da play quando pronto.
 * Nao disputa com load_race_assets (so roda no menu) nem com
 * um init/reload em andamento (status CARREGANDO espera). */
static void menu_music_update(void)
{
    audio_set_music_volume_pct(save.options[0] * 10);
    /* Fase 18: falha de audio nao e terminal na sessao -- apos
     * 10 s, limpa o nome residente e redispara (antes um soluco
     * de RPC deixava o jogo mudo ate trocar de tela/pista). */
    static int audio_retry_cooldown = 0;
    if (audio_status() == AUDIO_FALHOU) {
        if (--audio_retry_cooldown <= 0) {
            cur_audio_name[0] = 0;
            audio_retry_cooldown = 600;
        }
    } else audio_retry_cooldown = 600;
    int idx = 0;
    const char *want = menu_music_file(&idx);
    if (!want || !audio_buf) return;
    if (strcmp(want, cur_audio_name) != 0) {
        if (menu_music_missing[idx]) return;
        if (audio_status() == AUDIO_CARREGANDO) return;
        int ab = assets_load_file(want, audio_buf, AUDIO_BUF_SIZE);
        if (ab <= 0) {
            menu_music_missing[idx] = 1;
            printf("MKDS-PS2 audio: %s ausente (assets antigos)%s\n",
                   want, idx >= 2 ? ", usando a001 (fase 15)"
                                  : ", sem musica de menu");
            return;
        }
        snprintf(cur_audio_name, sizeof(cur_audio_name), "%s", want);
        cur_voice_count = 0; /* vozes da corrida sairam da SPU2 */
        if (audio_started) audio_reload_async(audio_buf, ab);
        else {
            audio_started = 1;
            audio_init_async(audio_buf, ab);
        }
        return;
    }
    if (audio_ready() && !audio_music_playing() && !audio_music_bad())
        audio_music_start();
}

/* Diagnostico p/ titulo/menu: sempre nomeia rota/estado (fase
 * 15E). Assets antigos: nomeia o arquivo de musica ausente em
 * vez do "ok pronto" que escondia o silencio do menu. */
static const char *menu_audio_diag(void)
{
    if (audio_boot_pending)
        return "audio: carregando som do menu...";
    int idx = 0;
    const char *want = menu_music_file(&idx);
    if (want && menu_music_missing[idx] && audio_ready()) {
        snprintf(menu_diag_buf, sizeof(menu_diag_buf),
                 "audio: rota %d pronto, sem %s - regenere os assets",
                 audio_route_used(), want);
        return menu_diag_buf;
    }
    return audio_diag_text();
}

/* SEQ do flyover (intro) por pista: linhas 1..6 da
 * gSoundRowTable (GetSceneSoundRowIndex, RACE_KIND_START_GP/
 * START_BATTLE). course_id = COURSE_ID original (mk2r):
 * cross 20, mario 25, old_luigi_gc 14 e pinball 33 -> SEQ8;
 * stadium 34 -> SEQ10; batalha -> SEQ13; chefe de missao
 * (coluna 9 da tabela de missoes) -> SEQ14; resto -> SEQ9. */
static int flyover_seq_for(int kind, int course_id, int mission_boss)
{
    if (mission_boss) return 14;
    if (kind == 1) return 13;
    if (kind == 2) return 14;
    if (course_id == 34) return 10;
    if (course_id == 20 || course_id == 25 || course_id == 14 ||
        course_id == 33)
        return 8;
    return 9;
}

static int pending_voice_bytes[8];

/* Fim da intro: troca o flyover residente pelo MK2A da pista
 * (ja pre-lido p/ track_audio_buf na carga) + vozes pendentes.
 * Sem flyover ativo (assets antigos) nao faz nada: a pista ja
 * esta residente como na fase 15. */
static void swap_flyover_to_track_audio(void)
{
    if (!flyover_active) return;
    flyover_active = 0;
    snprintf(cur_audio_name, sizeof(cur_audio_name), "%s",
             pending_track_audio);
    if (audio_started)
        audio_reload_async(track_audio_buf, track_audio_bytes);
    else {
        audio_started = 1;
        audio_init_async(track_audio_buf, track_audio_bytes);
    }
    cur_voice_count = 0;
    for (int i = 0; i < pending_voice_count; i++) {
        if (pending_voice_bytes[i] > 0)
            audio_load_extra_async(voice_bufs[i],
                                   pending_voice_bytes[i]);
        cur_voice_sets[cur_voice_count++] = pending_voice_sets[i];
    }
    pending_voice_count = 0;
    want_music = 1;
}

/* Carrega pista+race+8 karts+audio da pista. kind: 0 corrida
 * (track 0..31), 1 batalha (arena 0..5), 2 palco de chefe
 * MR_stage (track 0..2, tracks/m0N, fase 10). chars[8] =
 * personagens, player_kart_slot = slot do kart do jogador.
 * mission_boss: missao da coluna de chefe (flyover SEQ14).
 * Retorna 1 se ok. */
static int load_race_assets(int kind, int track, const int chars[8],
                            int player_kart_slot, int mission_boss)
{
    char name[64];
    audio_boot_pending = 0; /* a corrida resolve o audio */
    if (!track_buf || !race_buf || !kart_bufs[0]) return 0;
    loading_screen_begin("carregando pista e karts...");
    scene_free(&track_scene);
    scene_free(&driver_scene);
    scene_free(&countdown_scene);
    scene_free(&itembox_scene);
    driver_ok = 0; countdown_ok = 0; itembox_ok = 0;
    for (int i = 0; i < RACE_KARTS; i++) {
        scene_free(&kart_scenes[i]);
        kart_scene_ok[i] = 0;
    }
    race_data_free(&rd);
    vram_reset();

    snprintf(name, sizeof(name), "tracks/%c%02d.mk2m",
             kind == 2 ? 'm' : kind ? 'b' : 't', track);
    int tb = assets_load_file(name, track_buf, TRACK_BUF_SIZE);
    if (tb <= 0 && kind == 0 && track == 0)
        tb = assets_load_file("track.mk2m", track_buf, TRACK_BUF_SIZE);
    snprintf(name, sizeof(name), "tracks/%c%02d.mk2r",
             kind == 2 ? 'm' : kind ? 'b' : 't', track);
    int rb = assets_load_file(name, race_buf, RACE_BUF_SIZE);
    if (rb <= 0 && kind == 0 && track == 0)
        rb = assets_load_file("race.mk2r", race_buf, RACE_BUF_SIZE);
    if (tb <= 0 || rb <= 0) { loading_screen_end(); return 0; }
    if (scene_load(&track_scene, track_buf, tb) != 0) {
        loading_screen_end(); return 0;
    }
    scene_upload_textures(&track_scene, g_gs, track_buf);
    if (race_data_load(&rd, race_buf, rb) != 0) {
        loading_screen_end(); return 0;
    }

    for (int i = 0; i < RACE_KARTS; i++) {
        int slot = (i == 0) ? player_kart_slot : 1;
        int ki = kart_file_index(chars[i], slot);
        snprintf(name, sizeof(name), "karts/k%02d.mk2m", ki);
        int kb = kart_bufs[i]
            ? assets_load_file(name, kart_bufs[i], KART_BUF_SIZE) : -1;
        if (kb <= 0) kb = assets_load_file("kart.mk2m", kart_bufs[i],
                                           KART_BUF_SIZE);
        if (kb > 0 && scene_load(&kart_scenes[i], kart_bufs[i], kb) == 0) {
            scene_upload_textures(&kart_scenes[i], g_gs, kart_bufs[i]);
            kart_scene_ok[i] = 1;
        }
    }
    if (!kart_scene_ok[0]) { loading_screen_end(); return 0; }

    /* Piloto animado do jogador (drivers/dNN.mk2m) + contagem
     * original (countdown.mk2m). Assets antigos sem eles: fallback
     * p/ E_* estatico e numero em texto do HUD. */
    if (!driver_buf) driver_buf = memalign(64, DRIVER_BUF_SIZE);
    if (!countdown_buf) countdown_buf = memalign(64, COUNTDOWN_BUF_SIZE);
    if (driver_buf) {
        snprintf(name, sizeof(name), "drivers/d%02d.mk2m",
                 char_driver_index[chars[0] % 12]);
        int db = assets_load_file(name, driver_buf, DRIVER_BUF_SIZE);
        if (db > 0 && scene_load(&driver_scene, driver_buf, db) == 0) {
            scene_upload_textures(&driver_scene, g_gs, driver_buf);
            driver_ok = 1;
        }
    }
    if (countdown_buf) {
        int cb = assets_load_file("countdown.mk2m", countdown_buf,
                                  COUNTDOWN_BUF_SIZE);
        if (cb > 0 && scene_load(&countdown_scene, countdown_buf, cb) == 0) {
            scene_upload_textures(&countdown_scene, g_gs, countdown_buf);
            countdown_ok = 1;
        }
    }
    if (!itembox_buf) itembox_buf = memalign(64, 64 * 1024);
    if (itembox_buf) {
        int ib = assets_load_file("missions/model_itembox.mk2m",
                                  itembox_buf, 64 * 1024);
        if (ib > 0 && scene_load(&itembox_scene, itembox_buf, ib) == 0 &&
            itembox_scene.model_count >= 2) {
            scene_upload_textures(&itembox_scene, g_gs, itembox_buf);
            itembox_ok = 1;
        }
    }
    drive_offset = 0.0f;
    driver_anim_frame = 0;
    driver_prev_state = 0;

    /* Musica da pista (um MK2A por vez na SPU2) + vozes dos 8
     * corredores (sets dedup). Se so o elenco mudou, recarrega os
     * dois: o alocador SPU2 nao tem free individual. */
    char aname[64] = "audio.mk2a";
    /* manifest: t=0..31, b=32..37, x=38..44, m=45..48 (conversor) */
    manifest_audio_for(kind == 2 ? 45 + track :
                       kind ? 32 + track : track,
                       aname, sizeof(aname));
    int sets[8], n_sets = 0;
    for (int i = 0; i < RACE_KARTS; i++) {
        int set = audio_voice_set_for_menu_char(chars[i]);
        if (set < 0) continue;
        int dup = 0;
        for (int j = 0; j < n_sets; j++) if (sets[j] == set) dup = 1;
        if (!dup && n_sets < 8) sets[n_sets++] = set;
    }
    int same_sets = n_sets == cur_voice_count;
    if (same_sets)
        for (int i = 0; i < n_sets; i++)
            if (sets[i] != cur_voice_sets[i]) same_sets = 0;
    /* Fase 16: flyover residente na intro + pista pre-lida.
     * Qualquer falha (flyover ausente = assets antigos, pista
     * ausente, sem RAM p/ o 2o buffer) cai nos caminhos da
     * fase 15 abaixo, sem mudar o que ja tocava. */
    flyover_active = 0;
    pending_voice_count = 0;
    final_lap_timer = 0;
    final_lap_done = 0;
    final_lap_fast = 0;
    {
        int fseq = flyover_seq_for(kind, rd.course_id, mission_boss);
        char fname[64];
        snprintf(fname, sizeof(fname), "audio/a%03d.mk2a", fseq);
        int fb = -1;
        if (audio_buf && fseq < 16 && !flyover_missing_seq[fseq])
            fb = assets_load_file(fname, audio_buf, AUDIO_BUF_SIZE);
        if (fb <= 0 && fseq < 16 && !flyover_missing_seq[fseq]) {
            flyover_missing_seq[fseq] = 1;
            printf("MKDS-PS2 audio: %s ausente (assets antigos), "
                   "intro sem flyover como na fase 15\n", fname);
        }
        if (fb > 0) {
            if (!track_audio_buf)
                track_audio_buf = memalign(64, AUDIO_BUF_SIZE);
            int tb = track_audio_buf
                ? assets_load_file(aname, track_audio_buf,
                                   AUDIO_BUF_SIZE)
                : -1;
            if (tb > 0) {
                track_audio_bytes = tb;
                snprintf(pending_track_audio,
                         sizeof(pending_track_audio), "%s", aname);
                pending_voice_count = 0;
                for (int i = 0; i < n_sets; i++) {
                    if (!voice_bufs[i])
                        voice_bufs[i] = memalign(64, VOICE_BUF_SIZE);
                    pending_voice_sets[i] = sets[i];
                    pending_voice_bytes[i] = 0;
                    if (voice_bufs[i]) {
                        snprintf(name, sizeof(name),
                                 "audio/voice%02d.mk2a", sets[i]);
                        int vb = assets_load_file(
                            name, voice_bufs[i], VOICE_BUF_SIZE);
                        if (vb > 0) pending_voice_bytes[i] = vb;
                    }
                    pending_voice_count++;
                }
                flyover_active = 1;
                snprintf(cur_audio_name, sizeof(cur_audio_name),
                         "%s", fname);
                cur_voice_count = 0;
                want_music = 1;
                if (audio_started) audio_reload_async(audio_buf, fb);
                else {
                    audio_started = 1;
                    audio_init_async(audio_buf, fb);
                }
                loading_screen_end();
                return 1;
            }
        }
    }
    if (strcmp(aname, cur_audio_name) == 0 && audio_started &&
        cur_voice_count == 0 && n_sets > 0) {
        /* Fase 14 frente F: musica ja residente do boot/menu
         * (audio_boot_pending) e vozes ainda nao: sobe so as
         * vozes, sem reler/re-subir o MK2A da pista (1,5 MB). */
        want_music = 1;
        for (int i = 0; i < n_sets; i++) {
            if (!voice_bufs[i])
                voice_bufs[i] = memalign(64, VOICE_BUF_SIZE);
            if (!voice_bufs[i]) continue;
            snprintf(name, sizeof(name), "audio/voice%02d.mk2a",
                     sets[i]);
            int vb = assets_load_file(name, voice_bufs[i],
                                      VOICE_BUF_SIZE);
            if (vb > 0)
                audio_load_extra_async(voice_bufs[i], vb);
            cur_voice_sets[cur_voice_count++] = sets[i];
        }
    } else if (audio_buf &&
               (strcmp(aname, cur_audio_name) != 0 || !same_sets)) {
        int ab = assets_load_file(aname, audio_buf, AUDIO_BUF_SIZE);
        if (ab > 0) {
            snprintf(cur_audio_name, sizeof(cur_audio_name), "%s", aname);
            if (audio_started) audio_reload_async(audio_buf, ab);
            else {
                audio_started = 1;
                audio_init_async(audio_buf, ab);
            }
            want_music = 1;
            cur_voice_count = 0;
            for (int i = 0; i < n_sets; i++) {
                if (!voice_bufs[i])
                    voice_bufs[i] = memalign(64, VOICE_BUF_SIZE);
                if (!voice_bufs[i]) continue;
                snprintf(name, sizeof(name), "audio/voice%02d.mk2a",
                         sets[i]);
                int vb = assets_load_file(name, voice_bufs[i],
                                          VOICE_BUF_SIZE);
                if (vb > 0)
                    audio_load_extra_async(voice_bufs[i], vb);
                /* marca mesmo sem arquivo (assets antigos): nao
                 * recarregar a musica toda corrida a toa */
                cur_voice_sets[cur_voice_count++] = sets[i];
            }
        }
    }
    loading_screen_end();
    return 1;
}

/* Preview 3D do menu (personagem/kart): cena unica, troca ao mudar
 * a selecao. So desenha nas telas CHARACTER/KART. */
static Scene preview_scene;
static void *preview_buf;
static int preview_kart = -1, preview_ok = 0;
static int preview_failed = -1; /* ki que falhou: nao retentar */
static void preview_ensure(int character, int slot)
{
    int ki = kart_file_index(character, slot);
    if (!preview_buf) return;
    if (ki == preview_kart && preview_ok) return;
    /* Fase 15E: sem isto, kart ausente/corrompido recarregava do
     * disco + vram_reset TODO frame (tela congelada na escolha
     * do kart). Falhou uma vez, so tenta outro kart. */
    if (ki == preview_failed) return;
    scene_free(&preview_scene);
    preview_ok = 0;
    vram_reset();
    char name[64];
    snprintf(name, sizeof(name), "karts/k%02d.mk2m", ki);
    int kb = assets_load_file(name, preview_buf, KART_BUF_SIZE);
    if (kb <= 0) kb = assets_load_file("kart.mk2m", preview_buf,
                                       KART_BUF_SIZE);
    if (kb > 0 && scene_load(&preview_scene, preview_buf, kb) == 0) {
        scene_upload_textures(&preview_scene, g_gs, preview_buf);
        preview_ok = 1;
        preview_kart = ki;
        preview_failed = -1;
    } else {
        preview_failed = ki;
        printf("MKDS-PS2: preview do kart %d falhou (kb=%d)\n",
               ki, kb);
    }
}
static void preview_draw(int frame)
{
    if (!preview_ok) return;
    MeshStats stats; memset(&stats, 0, sizeof(stats));
    scene_draw_preview(&preview_scene, g_gs, frame * 0.02f,
                       MENU_PREVIEW_X, MENU_PREVIEW_Y,
                       MENU_PREVIEW_W, MENU_PREVIEW_H,
                       KART_SCALE, &stats);
}

/* Fase 7: cerimonia na cena Award original (tracks/c00.mk2m) +
 * trofeu 3D da copa (award/T_<copa>_<a|b|c>.mk2m). Cup order do
 * menu: Mushroom, Flower, Star, Special, Shell, Banana, Leaf,
 * Lightning -> kino, flow, star, spec, kono, bana, kora, thun
 * (nomes conferidos no Result.carc da ROM). */
static Scene award_scene, trophy_scene;
static void *trophy_buf;
static int award_scene_ok = 0, trophy_ok = 0;
static F6AwardCam award_cam;
static int award_cam_ok = 0;
static float award_center[3];
/* Fase 9 frente C: karts dirigindo na cerimonia (scene.h). O
 * c00.mk2r (EPOI/values/KCL do Award) vai num RaceData proprio
 * p/ nao apagar o rd da corrida; sem ele, podio estatico antigo. */
static int award_order[3]; /* definido com inicializador adiante */
static RaceData award_rd;
static void *award_race_buf;
static SceneAwardPath award_path;
static SceneAwardKart award_karts[3];
static float award_base[3], award_accel[3], award_end_accel[3];
static float award_end_ratio[3];
static float award_radius[3];
static float *award_walls;      /* tris surface=2 do c00 (9 flt/tri) */
static int award_wall_count = 0;
static int award_drive_ok = 0;
/* Fase 10 frente B: piloto animado dos 3 primeiros (antes so o
 * jogador tinha P_*; bots usavam o E_* estatico do bundle do
 * kart). Um Scene/buffer por posicao do podio; o do jogador
 * reusa driver_scene. chars[] e definido adiante. */
static int chars[8];
static Scene award_driver_scenes[3];
static void *award_driver_bufs[3];
static int award_driver_ok[3];
static void award_load(int cup, int trophy)
{
    static const char *cup_code[8] = {
        "kino", "flow", "star", "spec", "kono", "bana", "kora", "thun"
    };
    loading_screen_begin("carregando cerimonia...");
    award_scene_ok = 0; trophy_ok = 0; award_cam_ok = 0;
    award_drive_ok = 0;
    race_data_free(&award_rd);
    if (!award_race_buf) award_race_buf = memalign(64, RACE_BUF_SIZE);
    if (award_race_buf) {
        int rb = assets_load_file("tracks/c00.mk2r", award_race_buf,
                                  RACE_BUF_SIZE);
        if (rb > 0 && race_data_load(&award_rd, award_race_buf,
                                     rb) == 0 &&
            award_rd.epoi_count == SCENE_AWARD_POINTS &&
            award_rd.epoi_values) {
            static float pos[SCENE_AWARD_POINTS * 3];
            static float rad[SCENE_AWARD_POINTS];
            for (int i = 0; i < SCENE_AWARD_POINTS; i++) {
                pos[i * 3] = FXF(award_rd.epoi[i].pos[0]);
                pos[i * 3 + 1] = FXF(award_rd.epoi[i].pos[1]);
                pos[i * 3 + 2] = FXF(award_rd.epoi[i].pos[2]);
                rad[i] = FXF(award_rd.epoi[i].radius);
            }
            if (scene_award_path_init(&award_path, pos, rad,
                                      award_rd.epoi_values,
                                      award_rd.epoi_count) == 0) {
                for (int i = 0; i < 3; i++) {
                    int ki = award_order[i];
                    int prow = (ki >= 0 && ki < RACE_KARTS)
                             ? race.karts[ki].param_row : -1;
                    award_base[i] = 0.4688f;
                    award_accel[i] = 15.0f / 4096.0f;
                    award_end_accel[i] = 6.0f / 4096.0f;
                    award_end_ratio[i] = 0.70f;
                    award_radius[i] = 0.50f;
                    if (rd.params && prow >= 0 &&
                        prow < rd.param_count) {
                        award_base[i] =
                            FXF(rd.params[prow].base_speed);
                        award_accel[i] = FXF(rd.params[prow].accel);
                        award_end_accel[i] =
                            FXF(rd.params[prow].end_accel);
                        award_end_ratio[i] =
                            FXF(rd.params[prow].end_ratio);
                        award_radius[i] =
                            FXF(rd.params[prow].radius);
                    }
                    scene_award_kart_init(&award_karts[i], i,
                                          award_base[i]);
                }
                /* Fase 10: paredes KCL do Award p/ colisao dos
                 * karts da cerimonia (scene_award_collide_walls). */
                award_wall_count = 0;
                for (int i = 0; i < award_rd.tri_count; i++)
                    if (award_rd.tris[i].surface == 2)
                        award_wall_count++;
                free(award_walls);
                award_walls = award_wall_count > 0
                    ? malloc(award_wall_count * 9 * sizeof(float))
                    : NULL;
                if (award_walls) {
                    int wi = 0;
                    for (int i = 0; i < award_rd.tri_count; i++) {
                        if (award_rd.tris[i].surface != 2) continue;
                        for (int v = 0; v < 9; v++)
                            award_walls[wi++] =
                                FXF(award_rd.tris[i].v[v]);
                    }
                } else award_wall_count = 0;
                award_drive_ok = 1;
            }
        }
    }
    {
        static u8 cam_buf[8192];
        int cb = assets_load_file("award/award_cam.mk2c", cam_buf,
                                  sizeof(cam_buf));
        if (cb > 0 && f6_award_cam_load(&award_cam, cam_buf,
                                        (u32)cb) == 0)
            award_cam_ok = 1;
    }
    scene_free(&award_scene);
    scene_free(&trophy_scene);
    vram_reset();
    int tb = assets_load_file("tracks/c00.mk2m", track_buf,
                              TRACK_BUF_SIZE);
    if (tb > 0 && scene_load(&award_scene, track_buf, tb) == 0) {
        scene_upload_textures(&award_scene, g_gs, track_buf);
        award_scene_ok = 1;
        for (int i = 0; i < 3; i++)
            award_center[i] = (award_scene.bounds_min[i] +
                               award_scene.bounds_max[i]) * 0.5f;
    }
    /* T_kono*.mk2m passa de 128 KB (131.680 B): 192 KB. */
    if (!trophy_buf) trophy_buf = memalign(64, 192 * 1024);
    if (trophy_buf && cup >= 0 && cup < 8 && trophy >= 1) {
        char name[64];
        snprintf(name, sizeof(name), "award/T_%s_%c.mk2m",
                 cup_code[cup], trophy == 3 ? 'a'
                 : trophy == 2 ? 'b' : 'c');
        int nb = assets_load_file(name, trophy_buf, 192 * 1024);
        if (nb > 0 && scene_load(&trophy_scene, trophy_buf, nb) == 0) {
            scene_upload_textures(&trophy_scene, g_gs, trophy_buf);
            trophy_ok = 1;
        }
    }
    /* karts do podio: re-sobe texturas apos o vram_reset */
    for (int i = 0; i < RACE_KARTS; i++)
        if (kart_scene_ok[i])
            scene_upload_textures(&kart_scenes[i], g_gs, kart_bufs[i]);
    /* Pilotos animados dos 3 primeiros (fase 10: antes so o
     * jogador tinha P_* na cerimonia e os bots ficavam com o
     * E_* estatico). Carrega drivers/dNN do personagem de cada
     * posicao (chars[award_order[i]]); sem asset, fallback p/
     * E_* estatico daquela posicao. Texturas sobem apos o
     * vram_reset acima, junto dos karts. */
    for (int i = 0; i < 3; i++) {
        int ki = award_order[i];
        award_driver_ok[i] = 0;
        scene_free(&award_driver_scenes[i]);
        if (ki == 0) {
            if (driver_ok && driver_buf) {
                scene_upload_textures(&driver_scene, g_gs,
                                      driver_buf);
                award_driver_ok[i] = 1;
            }
            continue;
        }
        if (ki < 0 || ki >= RACE_KARTS) continue;
        if (!award_driver_bufs[i])
            award_driver_bufs[i] = memalign(64, DRIVER_BUF_SIZE);
        if (!award_driver_bufs[i]) continue;
        char dname[64];
        snprintf(dname, sizeof(dname), "drivers/d%02d.mk2m",
                 char_driver_index[((chars[ki] % 12) + 12) % 12]);
        int db = assets_load_file(dname, award_driver_bufs[i],
                                  DRIVER_BUF_SIZE);
        if (db > 0 &&
            scene_load(&award_driver_scenes[i],
                       award_driver_bufs[i], db) == 0) {
            scene_upload_textures(&award_driver_scenes[i], g_gs,
                                  award_driver_bufs[i]);
            award_driver_ok[i] = 1;
        }
    }
    loading_screen_end();
}

/* ---------- fluxo de corrida/modos ---------- */
typedef enum { ST_MENU, ST_INTRO, ST_RACE, ST_AWARD, ST_CREDITS } AppState;
static AppState app = ST_MENU;
static MenuRaceConfig cfg;
static GpState gp;
static TtState tt;
static BattleState battle;
static MissionState mission;
static F6VsState vs;
static int vs_active = 0;
static F6MissionWorld mission_world;
static int mission_world_ok = 0;
static u8 mission_obj_buf[16 * 1024];
/* Fase 7: modelos 3D dos objetos/chefes de missao (missions/
 * model_*.mk2m da ROM). Kind -> arquivo conferido na decompilacao
 * (map_object_kind_update_list.h): 501 donketu, 502 king ice,
 * 503 kuriking, 504 bomb king, 507 iwante, 508 hanachan;
 * 509 king_teresa e inferencia documentada; 511/512 sao sombras/
 * seguidores sem modelo proprio desenhado. */
#define MISSION_MODEL_SLOTS 17
#define MISSION_MODEL_BUF (256 * 1024) /* fase 11: todas as NSBCA
 * dos chefes em s16 (maior: bomb_king ~221 KiB) */
static Scene mission_scenes[MISSION_MODEL_SLOTS];
static void *mission_bufs[MISSION_MODEL_SLOTS];
static int mission_scene_kind[MISSION_MODEL_SLOTS];
static const struct { int kind; const char *file; } mission_model_map[] = {
    {104, "missions/model_coin.mk2m"},
    {110, "missions/model_MissionGate.mk2m"},
    {345, "missions/model_StopSign.mk2m"},
    {501, "missions/model_boss_donketu.mk2m"},
    {502, "missions/model_king_ice_donketu.mk2m"},
    {503, "missions/model_kuriking.mk2m"},
    {504, "missions/model_bomb_king.mk2m"},
    {507, "missions/model_iwante_l.mk2m"},
    {508, "missions/model_hanachan.mk2m"},
    {509, "missions/model_king_teresa.mk2m"},
    {11, "missions/model_itembox.mk2m"},
    {600, "missions/model_hanachan_1.mk2m"},
    {601, "missions/model_hanachan_2.mk2m"},
    {602, "missions/model_hanachan_3.mk2m"},
    {603, "missions/model_hanachan_4.mk2m"},
    {604, "missions/model_sh_iwante.mk2m"},
    {605, "missions/model_sh_circle.mk2m"},
};
static F6BossState boss;
static int boss_ok = 0;
/* Fase 11: animacao do chefe por estado -- conversor assa todas
 * as NSBCA com nome original (s16), scene_find_boss_anim escolhe
 * pelo script; fase reinicia quando (script,anim) muda. Asset
 * antigo (1 animacao 'anim') cai no fallback. */
static int boss_prev_script = -1;
static int boss_prev_anim = -1;
static int boss_anim_frame = 0;
/* Fase 10 frente C: sons proprios dos chefes (sfx_boss_<id>,
 * audio_sdat.py). Script anterior p/ sons de transicao,
 * cooldown p/ HIT_KART (repete enquanto encosta) e estado do
 * loop while-requested no canal ORBIT (unico livre; se o
 * jogador esta com item em orbita, o loop do chefe espera --
 * dois nomes no mesmo canal reiniciariam a cada frame). */
static int boss_snd_prev_script = -1;
static int boss_snd_cooldown = 0;
static int boss_snd_loop_on = 0;
static void mission_models_load(void)
{
    for (int s = 0; s < MISSION_MODEL_SLOTS; s++) {
        scene_free(&mission_scenes[s]);
        mission_scene_kind[s] = 0;
    }
    if (!mission_world_ok) return;
    int slot = 0;
    for (unsigned m = 0; m < sizeof(mission_model_map) /
             sizeof(mission_model_map[0]) && slot < MISSION_MODEL_SLOTS;
         m++) {
        int present = 0;
        for (int i = 0; i < mission_world.count; i++)
            if (mission_world.objs[i].kind ==
                mission_model_map[m].kind) present = 1;
        /* fase 9: segmentos/sombras acompanham o chefe */
        if (mission_model_map[m].kind >= 600 &&
            mission_model_map[m].kind <= 603)
            for (int i = 0; i < mission_world.count; i++)
                if (mission_world.objs[i].kind == 508) present = 1;
        if (mission_model_map[m].kind == 604 ||
            mission_model_map[m].kind == 605)
            for (int i = 0; i < mission_world.count; i++)
                if (mission_world.objs[i].kind == 507 ||
                    mission_world.objs[i].kind == 504 ||
                    mission_world.objs[i].kind == 503) present = 1;
        if (!present) continue;
        if (!mission_bufs[slot])
            mission_bufs[slot] = memalign(64, MISSION_MODEL_BUF);
        if (!mission_bufs[slot]) continue;
        int nb = assets_load_file(mission_model_map[m].file,
                                  mission_bufs[slot],
                                  MISSION_MODEL_BUF);
        if (nb > 0 && scene_load(&mission_scenes[slot],
                                 mission_bufs[slot], nb) == 0) {
            scene_upload_textures(&mission_scenes[slot], g_gs,
                                  mission_bufs[slot]);
            mission_scene_kind[slot] = mission_model_map[m].kind;
            slot++;
        }
    }
}
static u8 staff_ghost_buf[4096];
static int award_frame = 0, award_trophy = 0, award_pending_credits = 0;
static int award_order[3] = {0, 1, 2};
static char credits_buf[32 * 1024];
static int credits_lines = 0, credits_frame = 0;
static int gp_active = 0;
static int race_track = 0, race_kind = 0;
static int intro_frame = 0;
static int finish_wait = 0;
static int prev_countdown = 180;
static float prev_lx = 0.0f;
static int mission_drifts = 0, mission_items = 0, prev_drifting = 0;
static u8 ghost_buf[64 * 1024];
static GhostWriter ghost_w;
static GhostReader ghost_r;
static int ghost_track = -1, ghost_len = 0;
static float map_pts[RACE_MAX_EPOI * 2];
static float map_aspect = 0.55f;
/* Fase 15F: MapObj ESTATICOS (billboard view-rotated + escala do
 * OBJI), kind -> modelo NSBMD exato. Tabela conferida na
 * decompilacao: gMapObjectKindRows (view_frustum.c) +
 * empty_kind_data.c (Create<Kind> carrega "<modelo>.nsbmd" e
 * Draw<Kind> usa SetViewRotatedMatrixPos + mScale). Kinds
 * "second" reusam o modelo do kind base. Animados/especiais
 * (TownMonte 343, chandelier 320, picture 337/338, RainStar
 * 340, carros, chefes...) NAO entram aqui: tem draw proprio ou
 * ficam p/ frente propria -- desenhar estatico errado e' pior
 * que nao desenhar. 101/201 = caixa de item (draw proprio). */
static const struct { int kind; const char *model; } static_mapobj[] = {
    {301, "BeachTree1"}, {302, "BeachTree1"}, {304, "opa_tree1"},
    {305, "OlgPipe1"},   {306, "OlgMush1"},   {307, "of6yoshi1"},
    {309, "NsCannon1"},  {310, "mini_dokan"}, {312, "GardenTree1"},
    {314, "CrossTree1"}, {318, "Bank_Tree1"}, {319, "GardenTree1"},
    {321, "TownTree1"},  {322, "MarioTree3"}, {323, "Snow_Tree1"},
    {325, "TownTree1"},  {326, "Snow_Tree1"}, {327, "DeTree1"},
    {328, "DeTree1"},    {329, "BankEgg1"},   {331, "KinoHouse1"},
    {332, "KinoHouse2"}, {333, "KinoMount1"}, {334, "KinoMount2"},
    {335, "olaTree1c"},  {336, "osaTree1c"},  {339, "om6Tree1"},
    {341, "Of6Tree1"},   {342, "Of6Tree1"},
};
#define STATIC_MAPOBJ_KINDS \
    (int)(sizeof(static_mapobj) / sizeof(static_mapobj[0]))
static float mapobj_pos[RACE_MAX_OBJI * 3];
static float mapobj_scale[RACE_MAX_OBJI * 3];
static int mapobj_start[128], mapobj_count[128];
/* Fase 16 frente B: instancias dos MapObj animados/especiais
 * (tabela scene_mapobj_anim_kinds), montadas uma vez por corrida
 * em build_map_and_trees e desenhadas junto dos estaticos. */
static SceneMapObjInstance anim_inst[RACE_MAX_OBJI];
static int anim_start[128], anim_count[128];
/* Fase 15F: camera chase com estado (olho suavizado). Antes o
 * olho era funcao instantanea do yaw do kart: qualquer correcao
 * de direcao/drift girava a camera junto no mesmo frame
 * ("camera girando errado ao pilotar"). Original
 * (UpdateChaseCameraPos): olho += movimento do kart, depois
 * olho += 0x11f/4096 (~0,07) do delta ate o alvo
 * (kart - forward*dist + altura); lookAt = kart + altura,
 * Y suavizado a 0xccd/4096 (~0,8). Distancia/altura aqui
 * mantem o enquadramento atual (11/5 na nossa escala visual;
 * DS: 58/34 mundo = 3,625/2,125 modelo com kart 3,2x menor). */
static float cam_eye[3], cam_prev_kart[3], cam_look_y;
static int cam_state_ok = 0;
static MeshFogForce fog_force_state; /* fase 7: forcamento fog */
/* Fase 7: voz espacial do kart i (falloff/pan da decompilacao). */
static void voice_at_kart(int i, int offset)
{
    RaceKart *p = &race.karts[0];
    float fwd, side;
    audio_listener_fwd_side(FXF(p->yaw),
        FXF(race.karts[i].pos[0] - p->pos[0]),
        FXF(race.karts[i].pos[2] - p->pos[2]), &fwd, &side);
    audio_voice_at(chars[i], offset, fwd, side, 100, i == 0);
}

/* Sombra blob do kart (fase 15F): o original desenha um modelo
 * de sombra por kart (kart_shadow NSBMD, alpha 13/31 =
 * SHADOW_MODEL_ALPHA) que o conversor nao exporta; sem sombra o
 * kart parecia flutuar ("sombra errado"). Elipse escura no chao
 * (ground_y), tamanho do footprint visual, alpha 13/31, encolhe
 * e some com a altura. Projetada a mao (fan de 10 tris). */
static void draw_blob_shadow(const MeshCamera *cam, float px, float pz,
                             float gy, float h, float yaw,
                             float rad_x, float rad_z)
{
    if (h < 0.0f) h = 0.0f;
    if (h > 6.0f) return;
    float shrink = 1.0f - h * 0.08f;
    int alpha = (int)(54.0f * (1.0f - h / 6.0f));
    if (alpha < 4) return;
    float fx = -sinf(yaw), fz = -cosf(yaw);   /* frente */
    float rx = cosf(yaw), rz = -sinf(yaw);    /* direita */
    float focal = (cam->height * 0.5f) /
        tanf(cam->fov_y_deg * 0.5f * 3.14159265f / 180.0f);
    float sx[11], sy[11];
    int iz[11];
    for (int i = 0; i < 11; i++) {
        float a = (i % 10) * 0.6283185f;
        float lx = cosf(a) * rad_x * shrink;
        float lz = sinf(a) * rad_z * shrink;
        float wx = px + rx * lx + fx * lz;
        float wz = pz + rz * lx + fz * lz;
        float wy = gy + 0.06f;
        float dx = wx - cam->pos[0], dy = wy - cam->pos[1];
        float dz = wz - cam->pos[2];
        float cz = dx * cam->fwd[0] + dy * cam->fwd[1] +
                   dz * cam->fwd[2];
        if (cz < 1.5f) return;
        float cx = dx * cam->right[0] + dy * cam->right[1] +
                   dz * cam->right[2];
        float cy = dx * cam->up[0] + dy * cam->up[1] +
                   dz * cam->up[2];
        sx[i] = cam->width * 0.5f + focal * cx / cz;
        sy[i] = cam->height * 0.5f - focal * cy / cz;
        iz[i] = (int)(65000.0f / cz);
        if (iz[i] < 1) iz[i] = 1;
        if (iz[i] > 64900) iz[i] = 64900;
    }
    /* centro = media dos extremos projetados (aprox. suficiente) */
    float ccx = 0, ccy = 0;
    int ciz = 0;
    for (int i = 0; i < 10; i++) {
        ccx += sx[i]; ccy += sy[i]; ciz += iz[i];
    }
    ccx /= 10.0f; ccy /= 10.0f; ciz /= 10;
    u64 col = GS_SETREG_RGBAQ(0x00, 0x00, 0x00, alpha, 0);
    for (int i = 0; i < 10; i++)
        gsKit_prim_triangle_3d(g_gs, ccx, ccy, ciz,
                               sx[i], sy[i], iz[i],
                               sx[i + 1], sy[i + 1], iz[i + 1], col);
}


static void draw_kart_shadow(const MeshCamera *cam, const RaceKart *k)
{
    draw_blob_shadow(cam, FXF(k->pos[0]), FXF(k->pos[2]),
                     FXF(k->ground_y), FXF(k->pos[1]) - FXF(k->ground_y),
                     FXF(k->yaw), 1.55f, 2.35f);
}

/* Fase 18: sombras blob dos MapObj (mesmo caminho/alpha da do
 * kart, sem VRAM nova). Raio do extent de colisao (modelo),
 * clamp; exclui caixa/plataforma/agua/sol e shape 0 sem extent.
 * Cull 180 + teto de 48 blobs/frame protegem EE/DMA (cada blob
 * = 10 primitivas GIF). Chao via KCL sob o objeto. */
static void draw_mapobj_shadows(const MeshCamera *cam)
{
    int drawn = 0;
    for (int i = 0; i < race.mapobj_count && drawn < 48; i++) {
        const RaceMapObj *mo = &race.mapobj[i];
        if (!mo->visible || mo->alpha <= 0) continue;
        int kind = mo->kind;
        if (kind == 101 || kind == 201 || kind == 13 ||
            kind == 429 || kind == 344 ||
            (kind >= 202 && kind <= 209)) continue;
        float px = mo->pos[0] / 65536.0f;
        float pz = mo->pos[2] / 65536.0f;
        float py = mo->pos[1] / 65536.0f;
        float dx = px - cam->pos[0], dz = pz - cam->pos[2];
        if (dx * dx + dz * dz > 180.0f * 180.0f) continue;
        float rx = mo->extent[0] / 65536.0f;
        float rz = mo->extent[2] ? mo->extent[2] / 65536.0f : rx;
        if (rx < 0.3f && rz < 0.3f) continue;
        if (rx < 0.3f) rx = 0.3f;
        if (rz < 0.3f) rz = 0.3f;
        if (rx > 6.0f) rx = 6.0f;
        if (rz > 6.0f) rz = 6.0f;
        fx32 gy; int surf;
        if (!race_ground(&rd, mo->pos[0] >> 4, mo->pos[2] >> 4,
                         (mo->pos[1] >> 4) + FX(20.0f), &gy, &surf))
            continue;
        float gyf = FXF(gy);
        float h = py - gyf;
        if (h < 0.0f) h = 0.0f;
        float yaw = mo->rot_deg[1] * 3.14159265f / 180.0f;
        draw_blob_shadow(cam, px, pz, gyf, h, yaw, rx, rz);
        drawn++;
    }
}

/* Fase 17 frente MapObj: desenho a partir do estado
 * (race.mapobj + pools). Monta instancias SCENE_MAPOBJ_STATE por
 * frame, com partes (pneus, topo do sman, cover/poo/hole, pakkun
 * body/mouth/head, wanwan+corrente/poste, pecas do sanbo,
 * elementos do fireball2) e pools (basabasa/teresa/cuspe/
 * NsKiller2/fireball do sol). Sem sombras de MapObj (limite
 * documentado). Posicao do estado e fx12 mundo; modelo = /65536. */
static SceneMapObjInstance state_inst[768];
static int state_kind_of[768];

static void state_push(int kind, float x, float y, float z,
                       float rx, float ry, float rz,
                       float sx, float sy, float sz,
                       int part, int alpha, int billboard, int *n)
{
    if (*n >= 768) return;
    SceneMapObjInstance *in = &state_inst[*n];
    memset(in, 0, sizeof *in);
    in->pos[0] = x; in->pos[1] = y; in->pos[2] = z;
    in->rot_deg[0] = rx; in->rot_deg[1] = ry; in->rot_deg[2] = rz;
    in->scale[0] = sx; in->scale[1] = sy; in->scale[2] = sz;
    in->part = part;
    in->alpha = alpha;
    in->billboard = billboard;
    in->group_index = -1;
    state_kind_of[*n] = kind;
    (*n)++;
}
static void state_push_mo(const RaceMapObj *mo, int part, int *n)
{
    state_push(mo->kind, mo->pos[0] / 65536.0f,
               mo->pos[1] / 65536.0f, mo->pos[2] / 65536.0f,
               mo->rot_deg[0], mo->rot_deg[1], mo->rot_deg[2],
               mo->scale[0], mo->scale[1], mo->scale[2],
               part, mo->alpha, 0, n);
}
static int build_state_instances(void)
{
    int n = 0;
    for (int i = 0; i < race.mapobj_count; i++) {
        const RaceMapObj *mo = &race.mapobj[i];
        if (!mo->active || !mo->visible) continue;
        if (!race_mapobj_kind_draws_from_state(mo->kind) &&
            mo->kind != 408 && mo->kind != 420 && mo->kind != 424 &&
            mo->kind != 425 && mo->kind != 429 && mo->kind != 436 &&
            mo->kind != 437 && mo->kind != 203 && mo->kind != 204 &&
            mo->kind != 205 && mo->kind != 206 && mo->kind != 207 &&
            mo->kind != 208 && mo->kind != 209 && mo->kind != 303 &&
            mo->kind != 103)
            continue;
        float x = mo->pos[0] / 65536.0f;
        float y = mo->pos[1] / 65536.0f;
        float z = mo->pos[2] / 65536.0f;
        switch (mo->kind) {
        case 405: case 410: case 412: {
            state_push_mo(mo, 0, &n);
            /* 4 pneus (offsets VehicleKindInfo, fx12 mundo) */
            float tx, ty, tz;
            if (mo->kind == 405) { tx = 0xd999; ty = 0x4b33; tz = 0x14000; }
            else if (mo->kind == 410) { tx = 0xc4cc; ty = 0x4333; tz = 0xb000; }
            else { tx = 0x16333; ty = 0x7800; tz = 0x1f000; }
            tx = tx / 65536.0f * mo->scale[0];
            ty = ty / 65536.0f * mo->scale[1];
            tz = tz / 65536.0f * mo->scale[2];
            float yaw = mo->rot_deg[1] * 0.01745329252f;
            float sy = sinf(yaw), cy = cosf(yaw);
            for (int w = 0; w < 4; w++) {
                float lx = (w & 1) ? tx : -tx;
                float lz = (w & 2) ? tz : -tz;
                state_push(mo->kind,
                           x + lx * cy - lz * sy, y + ty,
                           z - lx * sy - lz * cy,
                           0.0f, mo->rot_deg[1], 0.0f,
                           mo->scale[0], mo->scale[1], mo->scale[2],
                           1, mo->alpha, 0, &n);
            }
            break;
        }
        case 406: {
            state_push_mo(mo, 0, &n);
            /* poste + corrente ate o centro */
            float cx = mo->aux_pos[0] / 65536.0f;
            float cy2 = mo->aux_pos[1] / 65536.0f;
            float cz = mo->aux_pos[2] / 65536.0f;
            state_push(mo->kind, cx, cy2, cz, 0.0f,
                       mo->rot_deg[1], 0.0f, mo->scale[0],
                       mo->scale[1], mo->scale[2], 2, 31, 0, &n);
            for (int s = 1; s < 6; s++) {
                float t = s / 6.0f;
                state_push(mo->kind, cx + (x - cx) * t,
                           cy2 + (y - cy2) * t + 0.5f,
                           cz + (z - cz) * t, 0.0f,
                           mo->rot_deg[1], 0.0f, mo->scale[0],
                           mo->scale[1], mo->scale[2], 1, 31, 1, &n);
            }
            break;
        }
        case 413: /* sman bottom + top */
            state_push(mo->kind, x, y, z, 0.0f, mo->rot_deg[1],
                       0.0f, mo->scale[0], mo->scale[1],
                       mo->scale[2], 0, mo->alpha, 1, &n);
            state_push(mo->kind, x, y + mo->aux_f[1], z, 0.0f,
                       mo->rot_deg[1], mo->rot_deg[2],
                       mo->scale[0], mo->scale[1], mo->scale[2],
                       1, mo->alpha, 1, &n);
            break;
        case 423: { /* cover + poo + hole */
            float cover_h = mo->aux[0] / 65536.0f;
            state_push(mo->kind, x, y, z, 0.0f, mo->rot_deg[1],
                       0.0f, mo->scale[0], mo->scale[1],
                       mo->scale[2], 2, mo->alpha, 0, &n);
            state_push(mo->kind, x, y + cover_h, z, 0.0f,
                       mo->rot_deg[1], 0.0f, mo->scale[0],
                       mo->scale[1], mo->scale[2], 0, mo->alpha,
                       0, &n);
            float poo_h = cover_h - 0xf000 / 65536.0f;
            if (poo_h > 0.0f)
                state_push(mo->kind, x, y + poo_h, z, 0.0f,
                           mo->rot_deg[1], 0.0f, mo->scale[0],
                           mo->scale[1], mo->scale[2], 1,
                           mo->alpha, 1, &n);
            break;
        }
        case 426: /* pakkun body/mouth/head */
            state_push(mo->kind, x, y, z, mo->rot_deg[0],
                       mo->aux_f[1], 0.0f, mo->scale[0],
                       mo->scale[1], mo->scale[2], 0, mo->alpha,
                       0, &n);
            state_push(mo->kind, x, y + 1.2f * mo->scale[1], z,
                       mo->rot_deg[0], mo->aux_f[1], 0.0f,
                       mo->scale[0] * mo->aux_f[0],
                       mo->scale[1] * mo->aux_f[0],
                       mo->scale[2] * mo->aux_f[0], 1, mo->alpha,
                       0, &n);
            state_push(mo->kind, x, y + 2.0f * mo->scale[1], z,
                       mo->rot_deg[0], mo->aux_f[1], 0.0f,
                       mo->scale[0] * mo->aux_f[0],
                       mo->scale[1] * mo->aux_f[0],
                       mo->scale[2] * mo->aux_f[0], 2, mo->alpha,
                       0, &n);
            break;
        case 428: /* crab + maos */
            state_push_mo(mo, 0, &n);
            state_push(mo->kind, x, y + 0.3f, z, 0.0f,
                       mo->rot_deg[1], 0.0f, mo->scale[0],
                       mo->scale[1], mo->scale[2], 1, mo->alpha,
                       1, &n);
            break;
        case 431: { /* fireball2: elementos dos aneis */
            float yaw = mo->rot_deg[1] * 0.01745329252f;
            float sy = sinf(yaw), cy = cosf(yaw);
            int rows = mo->aux[0] > 0 ? mo->aux[0] : 1;
            int elems = mo->aux[3] > 0 ? mo->aux[3] : 1;
            float radius = mo->aux[1] / 16.0f;
            for (int row = 0; row < rows; row++) {
                for (int e = 0; e < elems; e++) {
                    float r = radius * (e + 1) / elems;
                    float ang = (mo->aux[4] +
                                 row * 65536 / rows + mo->aux[5]) *
                                (6.2831853f / 65536.0f);
                    float lx = sinf(ang) * r;
                    float ly = cosf(ang) * r;
                    state_push(mo->kind, x + lx * cy, y + ly,
                               z - lx * sy, 0.0f, mo->rot_deg[1],
                               0.0f, mo->scale[0], mo->scale[1],
                               mo->scale[2], 0, mo->alpha, 1, &n);
                }
            }
            break;
        }
        case 434: { /* sanbo: 3 corpos + cabeca */
            int pieces = mo->aux[1];
            if (pieces < 0) pieces = 0;
            if (pieces > 4) pieces = 4;
            float wob = sinf(mo->aux[3] * (6.2831853f / 65536.0f));
            for (int p = 0; p < pieces; p++) {
                float sc = mo->scale[0];
                if (mo->state == 3 && p == pieces - 1)
                    sc *= mo->aux_f[0] > 0.05f ? mo->aux_f[0] : 0.05f;
                state_push(mo->kind,
                           x + wob * 0.1f * p,
                           y + 0.625f + p * 1.25f, z, 0.0f,
                           mo->rot_deg[1], wob * 5.0f, sc, sc, sc,
                           p == 3 ? 1 : 0, mo->alpha, 1, &n);
            }
            break;
        }
        case 105: case 107:
            /* Battle: modes.c decide dono/visibilidade; aqui so o
             * desenho estatico do estado quando visivel. */
            state_push_mo(mo, 0, &n);
            break;
        default:
            state_push_mo(mo, 0, &n);
            break;
        }
    }
    /* pools */
    const struct { const RaceMapObjPool *pool; int count; } pools[5] = {
        {race.pool_basabasa, RACE_MAPOBJ_POOL_BASABASA},
        {race.pool_teresa, RACE_MAPOBJ_POOL_TERESA},
        {race.pool_spit, RACE_MAPOBJ_POOL_SPIT},
        {race.pool_nskiller, RACE_MAPOBJ_POOL_NSKILLER},
        {race.pool_sunfire, RACE_MAPOBJ_POOL_SUNFIRE},
    };
    for (int p = 0; p < 5; p++) {
        for (int i = 0; i < pools[p].count; i++) {
            const RaceMapObjPool *po = &pools[p].pool[i];
            if (!po->active || po->alpha <= 0) continue;
            state_push(po->kind, po->pos[0] / 65536.0f,
                       po->pos[1] / 65536.0f,
                       po->pos[2] / 65536.0f,
                       po->rot_deg[0], po->rot_deg[1],
                       po->rot_deg[2], po->scale[0], po->scale[1],
                       po->scale[2], 0, po->alpha, 0, &n);
        }
    }
    return n;
}
static void draw_state_mapobjs(const MeshCamera *cam,
                               MeshStats *stats)
{
    int n = build_state_instances();
    /* agrupa por kind (lista curta; selecao simples) */
    for (int i = 0; i < n; i++) {
        int kind = state_kind_of[i];
        int seen = 0;
        for (int j = 0; j < i; j++)
            if (state_kind_of[j] == kind) { seen = 1; break; }
        if (seen) continue;
        /* junta instancias do kind no inicio de um buffer local */
        static SceneMapObjInstance buf[256];
        int m = 0;
        for (int j = i; j < n && m < 256; j++)
            if (state_kind_of[j] == kind) buf[m++] = state_inst[j];
        scene_draw_mapobj_kind(&track_scene, g_gs, cam, stats, kind,
                               buf, m, (int)race.mapobj_frame);
    }
}

static void build_map_and_trees(void)
{
    float minx = FXF(rd.bounds_min[0]), maxx = FXF(rd.bounds_max[0]);
    float minz = FXF(rd.bounds_min[2]), maxz = FXF(rd.bounds_max[2]);
    if (maxx - minx < 1.0f) maxx = minx + 1.0f;
    if (maxz - minz < 1.0f) maxz = minz + 1.0f;
    map_aspect = (maxx - minx) / (maxz - minz);
    for (int i = 0; i < rd.epoi_count; i++) {
        map_pts[i*2] = (FXF(rd.epoi[i].pos[0]) - minx) / (maxx - minx);
        map_pts[i*2+1] = (FXF(rd.epoi[i].pos[2]) - minz) / (maxz - minz);
    }
    /* Listas por kind estatico, posicao + escala XYZ originais
     * do OBJI (escala X em obji.scale, Y/Z no OBJIX quando o
     * asset tem; sem OBJIX, uniforme). Fase 15F: antes so id
     * 101 ia p/ a lista de "arvores" -- 101 e' a caixa de item,
     * por isso as placas verdes atravessavam a pista e as
     * arvores de verdade (314 etc.) nunca apareciam. */
    int out = 0;
    for (int ki = 0; ki < STATIC_MAPOBJ_KINDS && ki < 128; ki++) {
        mapobj_start[ki] = out;
        mapobj_count[ki] = 0;
        for (int i = 0; i < rd.obji_count && out < RACE_MAX_OBJI; i++) {
            if (rd.obji[i].id != static_mapobj[ki].kind) continue;
            for (int j = 0; j < 3; j++)
                mapobj_pos[out * 3 + j] = FXF(rd.obji[i].pos[j]);
            float sx = FXF(rd.obji[i].scale);
            float sy = sx, sz = sx;
            if (rd.obji_x) {
                sy = FXF(rd.obji_x[i].scale_y);
                sz = FXF(rd.obji_x[i].scale_z);
            }
            if (sx <= 0.0f) sx = 1.0f;
            if (sy <= 0.0f) sy = sx;
            if (sz <= 0.0f) sz = sx;
            mapobj_scale[out * 3] = sx;
            mapobj_scale[out * 3 + 1] = sy;
            mapobj_scale[out * 3 + 2] = sz;
            out++;
            mapobj_count[ki]++;
        }
    }
    /* Fase 16 frente B: listas dos kinds animados/especiais.
     * Fase 17: kinds com estado (race.mapobj) saem daqui e sao
     * desenhados por draw_state_mapobjs (bound/burner em grupo
     * inclusive, agora que o path existe). */
    out = 0;
    for (int ki = 0; ki < scene_mapobj_anim_kind_count && ki < 128;
         ki++) {
        int kind = scene_mapobj_anim_kinds[ki].kind;
        anim_start[ki] = out;
        anim_count[ki] = 0;
        if (race_mapobj_kind_draws_from_state(kind)) continue;
        for (int i = 0; i < rd.obji_count && out < RACE_MAX_OBJI;
             i++) {
            if (rd.obji[i].id != kind) continue;
            int grp = rd.obji_x ? rd.obji_x[i].group_index : -1;
            SceneMapObjInstance *in = &anim_inst[out];
            for (int j = 0; j < 3; j++)
                in->pos[j] = FXF(rd.obji[i].pos[j]);
            float sx = FXF(rd.obji[i].scale);
            if (sx <= 0.0f) sx = 1.0f;
            in->scale[0] = sx;
            in->scale[1] = rd.obji_x ? FXF(rd.obji_x[i].scale_y) : sx;
            in->scale[2] = rd.obji_x ? FXF(rd.obji_x[i].scale_z) : sx;
            if (in->scale[1] <= 0.0f) in->scale[1] = sx;
            if (in->scale[2] <= 0.0f) in->scale[2] = sx;
            in->rot_deg[0] = rd.obji_x ? FXF(rd.obji_x[i].rot_x_deg) : 0;
            in->rot_deg[1] = FXF(rd.obji[i].yaw_deg);
            in->rot_deg[2] = rd.obji_x ? FXF(rd.obji_x[i].rot_z_deg) : 0;
            in->group_index = grp;
            for (int s = 0; s < 8; s++)
                in->settings[s] =
                    rd.obji_x ? rd.obji_x[i].settings[s] : 0;
            out++;
            anim_count[ki]++;
        }
    }
}

static ModeCc cfg_mode_cc(void)
{
    if (cfg.mirror) return MODE_CC_MIRROR;
    if (cfg.cc_value == 50) return MODE_CC_50;
    if (cfg.cc_value == 100) return MODE_CC_100;
    return MODE_CC_150;
}

/* Monta a corrida atual (cfg + pista) e vai p/ a intro. */
static int start_race(int kind, int track)
{
    race_kind = kind; race_track = track;
    chars[0] = cfg.character;
    int next = 0;
    for (int i = 1; i < 8; i++) {
        do { next = (next + 1) % 12; } while (next == cfg.character);
        chars[i] = next;
    }
    /* Chefe de missao (coluna 9): flyover SEQ14 no original. */
    int mission_boss = 0;
    if (cfg.mode == MENU_MODE_MISSION) {
        MissionDef mdef;
        if (mission_def(cfg.cup + 1, cfg.track, &mdef) == 0)
            mission_boss = mdef.is_boss;
    }
    if (!load_race_assets(kind, track, chars, cfg.kart % 3,
                          mission_boss)) {
        /* Fase 16 frente D: erro NOMEADO e esperando o jogador.
         * Antes era boot_present (2 flips) e o menu redesenhava
         * por cima: selecionar outra pista parecia "nao fazer
         * nada" ("so a Figure-8 funciona"). */
        const char *msg = assets_last_missing();
        if (!msg[0])
            msg = "assets desta pista nao achados - gere de novo";
        MkdsPad ep;
        do {
            pad_input_poll(&ep);
            boot_present_n(g_gs, g_font, msg, 1);
        } while (!(ep.pressed & (PAD_CROSS | PAD_START)));
        return 0;
    }
    /* Mirror geometrico (fase 6 etapa A): espelha colisao/waypoints/
     * checkpoints/objetos/spawn em X; desenho da pista com diag(-1,1,1),
     * minimapa espelhado via rd, direcao normal (sem inverter steer). */
    if (cfg.mirror) race_data_mirror_x(&rd);
    mesh_fog_force_init(&fog_force_state, rd.course_id);
    build_map_and_trees();
    cam_state_ok = 0; /* chase recomeca atras do kart (fase 15F) */
    hud_ui_preupload(g_gs); /* icones da caixa de item: roleta sem lag */
    /* fase 6: IA por modo (GP: dificuldade pela cilindrada;
     * VS: regra da serie; Battle/Mission: Normal) */
    race.ai_is_gp = cfg.mode == MENU_MODE_GRAND_PRIX;
    race.ai_difficulty = cfg.mode == MENU_MODE_GRAND_PRIX
        ? (cfg.cc_value == 50 ? F6_AI_EASY
           : cfg.cc_value == 100 ? F6_AI_NORMAL : F6_AI_HARD)
        : cfg.mode == MENU_MODE_VS && vs_active
            ? (vs.rules.cpu == F6_VS_CPU_EASY ? F6_AI_EASY
               : vs.rules.cpu == F6_VS_CPU_HARD ? F6_AI_HARD
                                                : F6_AI_NORMAL)
            : F6_AI_NORMAL;
    if (gp_active)
        memcpy(race.gp_points, gp.points, sizeof(race.gp_points));
    race_start(&race, &rd);
    if (cfg.mode == MENU_MODE_VS && vs_active) {
        race.active_karts = f6_vs_bot_count(&vs) + 1;
        race.cc = vs.rules.cc;
    }
    race.item_table = cfg.mode == MENU_MODE_VS ? ITEM_TABLE_VS
        : cfg.mode == MENU_MODE_BATTLE
            ? (cfg.battle_kind ? ITEM_TABLE_SHINE : ITEM_TABLE_BALLOON)
            : ITEM_TABLE_GP;
    race.cc = cfg.cc_value;
    race.param_row = 0;
    /* fase 8 frente C: identidade fisica real do jogador
     * (cfg.kart global 0..35 = character*3+slot) e dos bots
     * (personagem sequencial, slot padrao). */
    race_set_kart_identity(&race, 0, cfg.kart, cfg.character);
    for (int i = 1; i < RACE_KARTS; i++)
        race_set_kart_identity(&race, i, chars[i] * 3, chars[i]);
    if (cfg.mode == MENU_MODE_TIME_TRIAL) {
        race.active_karts = 1;
        race.items_enabled = 0;
        /* Baby Park = 5 voltas (course_id 9), como no original */
        race.laps = rd.course_id == 9 ? 5 : 3;
        tt_init(&tt, track, race.laps);
        /* TT original: spawn KTPS (nao grid) + 3 cogumelos */
        race_place_kart_at_spawn(&race, 0);
        race_set_time_trial_mushrooms(&race, 0, 3);
        ghost_writer_init(&ghost_w, ghost_buf, sizeof(ghost_buf), track);
        if (ghost_track != track || ghost_len <= 0) {
            /* ghost salvo no Memory Card (fase 5) */
            char fn[40];
            static u8 mc_buf[64 * 1024 + 64];
            if (ghost_mc_filename(track, fn, sizeof(fn)) == 0) {
                int n = ghost_mc_load_file(fn, mc_buf, sizeof(mc_buf));
                const u8 *blob; u32 blob_len;
                if (n > 0 && ghost_mc_unpack(mc_buf, (u32)n, NULL, NULL,
                                             NULL, NULL, NULL,
                                             &blob, &blob_len) == 0 &&
                    blob_len <= sizeof(ghost_buf)) {
                    memcpy(ghost_buf, blob, blob_len);
                    ghost_len = (int)blob_len;
                    ghost_track = track;
                }
            }
        }
        if (ghost_track == track && ghost_len > 0)
            ghost_reader_init(&ghost_r, ghost_buf, ghost_len);
        /* fase 6: staff ghost da pista (asset externo), se o
         * melhor tempo do jogador desbloqueia (< staff time) */
        race.staff_ghost = NULL; race.staff_ghost_kart = -1;
        if (rd.course_id > 0) {
            u8 times[160];
            int tn = assets_load_file("ghosts/staff_ghost_time.bin",
                                      times, sizeof(times));
            int staff_ms = 0;
            if (tn >= rd.course_id * 4)
                memcpy(&staff_ms, times + (rd.course_id - 1) * 4, 4);
            if (f6_staff_ghost_unlocked(
                    (int)save.best_total_ms[track], staff_ms)) {
                for (int gi = 0; gi < 32; gi++) {
                    char gn[40];
                    snprintf(gn, sizeof(gn), "ghosts/ghost_%03d.bin", gi);
                    int gn_bytes = assets_load_file(
                        gn, staff_ghost_buf, sizeof(staff_ghost_buf));
                    F6StaffGhostInfo info;
                    if (gn_bytes > 0 &&
                        f6_staff_ghost_parse(staff_ghost_buf,
                                             (u32)gn_bytes, &info) == 0 &&
                        info.course_id == rd.course_id) {
                        if (race_staff_ghost_attach(
                                &race, staff_ghost_buf,
                                (u32)gn_bytes, 1) == 0)
                            race.active_karts = 2;
                        break;
                    }
                }
            }
        }
    } else if (cfg.mode == MENU_MODE_BATTLE) {
        race.laps = 99;
        battle_init(&battle,
                    cfg.battle_kind ? BATTLE_SHINE : BATTLE_BALLOON,
                    8, 180 * 60);
    } else if (cfg.mode == MENU_MODE_MISSION) {
        mission_init(&mission, cfg.cup + 1, cfg.track);
        mission_drifts = 0; mission_items = 0;
        /* fase 6: objetos da missao (missions/mrNN.mk2o) */
        mission_world_ok = 0;
        {
            char mn[40];
            snprintf(mn, sizeof(mn), "missions/mr%02d.mk2o",
                     mission.def.mr_id);
            int mb = assets_load_file(mn, mission_obj_buf,
                                      sizeof(mission_obj_buf));
            if (mb > 0 && f6_mission_world_load(&mission_world,
                                                mission_obj_buf,
                                                (u32)mb) == 0)
                mission_world_ok = 1;
        }
        mission_models_load(); /* fase 7: modelos 3D no mundo */
        /* Fase 10: palco MR_stage -- spawn KTPS da missao
         * (MK2O v3; o course_map do palco nao tem KTPS e o
         * spawn muda por missao). Sem trailer (asset antigo),
         * vale o spawn do mk2r. 1 kart so, como no original
         * (sem EPOI p/ bots no palco). */
        if (mission.def.course_kind == 3) {
            if (mission_world_ok && mission_world.spawn_valid) {
                for (int j = 0; j < 3; j++)
                    rd.spawn[j] = mission_world.spawn[j];
                rd.spawn_yaw_deg = mission_world.spawn_yaw_deg;
            }
            race.active_karts = 1;
            race_place_kart_at_spawn(&race, 0);
        }
        boss_ok = 0;
        if (mission.def.is_boss && mission_world_ok) {
            for (int i = 0; i < mission_world.count; i++) {
                F6MissionObject *o = &mission_world.objs[i];
                if (o->kind == mission.def.boss_kind) {
                    f6_boss_init(&boss, o->kind, o->pos, o->yaw_deg);
                    boss_prev_script = -1; boss_prev_anim = -1;
                    boss_anim_frame = 0;
                    boss_snd_prev_script = -1;
                    boss_snd_cooldown = 0; boss_snd_loop_on = 0;
                    /* fase 9: PATH/POIT do grupo do chefe (MK2O v2) */
                    if (o->group >= 0 &&
                        o->group < mission_world.groups) {
                        int st = mission_world.group_start[o->group];
                        int ct = mission_world.group_count[o->group];
                        if (st >= 0 && ct > 0 &&
                            st + ct <= mission_world.points_count)
                            f6_boss_set_path(&boss,
                                &mission_world.points[st], ct);
                    }
                    boss_ok = 1;
                    break;
                }
            }
        }
        if (mission.def.rival_character >= 0)
            race.active_karts = 2;
    }
    prev_countdown = race.countdown;
    finish_wait = 0;
    intro_frame = 0;
    app = ST_INTRO;
    return 1;
}

static void finish_order(int order[8])
{
    int idx[8] = {0,1,2,3,4,5,6,7};
    for (int i = 0; i < 8; i++)
        for (int j = i + 1; j < 8; j++) {
            RaceKart *a = &race.karts[idx[i]], *b = &race.karts[idx[j]];
            int swap = 0;
            if (a->finished && b->finished)
                swap = b->finish_frame < a->finish_frame;
            else if (b->finished && !a->finished) swap = 1;
            else if (!a->finished && !b->finished)
                swap = b->position < a->position;
            if (swap) { int t = idx[i]; idx[i] = idx[j]; idx[j] = t; }
        }
    memcpy(order, idx, sizeof(idx));
}

/* Corrida terminou: registra modo/save e mostra resultados. */
static void race_finished(void)
{
    int order[8];
    finish_order(order);
    MenuResultEntry entries[8];
    int player_idx = 0, trophy = 0;
    audio_music_stop();
    audio_engine(0, 0);
    audio_sfx_loop(AUDIO_CH_STAR, "sfx_star_music", 0, 0);
    audio_sfx_loop(AUDIO_CH_BLOOPER, "sfx_blooper_loop", 0, 0);
    audio_sfx_loop(AUDIO_CH_SHELL, "sfx_shell_green", 0, 0);
    audio_sfx_loop(AUDIO_CH_ORBIT, "sfx_orbit1", 0, 0);
    if (cfg.mode == MENU_MODE_BATTLE)
        audio_voice(chars[0], order[0] == 0 ? 12 : 13, 100);

    if (cfg.mode == MENU_MODE_GRAND_PRIX && gp_active) {
        int engine = cfg.cc_value == 50 ? 0 : cfg.cc_value == 100 ? 1 : 2;
        gp_record_race_score(&gp, order, race_gp_score(&race, engine));
        int standings[8];
        gp_standings(&gp, standings);
        for (int i = 0; i < 8; i++) {
            entries[i].character = chars[standings[i]];
            entries[i].points = gp.points[standings[i]];
            entries[i].total_ms = 0;
            if (standings[i] == 0) player_idx = i;
        }
        if (gp.done) {
            trophy = gp_trophy(&gp, 0);
            int cc = cfg.cc;
            if (trophy > save.trophy[cc][cfg.cup])
                save.trophy[cc][cfg.cup] = trophy;
            int stars = gp_stars(&gp, 0);
            if (stars > save.stars[cc][cfg.cup])
                save.stars[cc][cfg.cup] = stars;
            /* desbloqueios exatos (fase 6) da matriz de trofeus */
            {
                u8 gold[4][8], trop[4][8];
                for (int a = 0; a < 4; a++)
                    for (int b = 0; b < 8; b++) {
                        gold[a][b] = save.trophy[a][b] == 3;
                        trop[a][b] = save.trophy[a][b] >= 1;
                    }
                save.cups_unlocked =
                    (u8)f6_unlocked_cups(gold, cc);
                if (f6_mirror_unlocked(gold))
                    save.cc_unlocked |= 1 << MKDS_CC_MIRROR;
                /* fase6: 8 Dry Bones, 9 Daisy, 10 Waluigi, 11 ROB;
                 * menu: 8 Daisy, 9 Dry Bones, 10, 11 */
                u32 secret = f6_unlocked_secret_chars(gold);
                if (secret & (1u << 8)) save.chars_unlocked |= 1 << 9;
                if (secret & (1u << 9)) save.chars_unlocked |= 1 << 8;
                if (secret & (1u << 10)) save.chars_unlocked |= 1 << 10;
                if (secret & (1u << 11)) save.chars_unlocked |= 1 << 11;
                if (f6_kart_appear_level(gold) >= 2)
                    save.karts_unlocked |= 0x1249249249ULL;
                award_pending_credits = f6_staff_roll_kind(
                    gold, trop, cc, cfg.cup, player_idx + 1);
            }
            save_mc_store(&save);
            gp_active = 0;
            if (trophy >= 1) {
                /* cerimonia 3D (fase 6) antes dos resultados */
                award_order[0] = standings[0];
                award_order[1] = standings[1];
                award_order[2] = standings[2];
                award_trophy = trophy;
                award_frame = 0;
                award_load(cfg.cup, trophy); /* fase 7: cena Award */
                menu_show_results(&menu, entries, 8, player_idx, trophy);
                app = ST_AWARD;
                preview_kart = -1;
                return;
            }
        }
        menu_show_results(&menu, entries, 8, player_idx, trophy);
    } else if (cfg.mode == MENU_MODE_TIME_TRIAL) {
        u32 total = race.player_finish_frame;
        ghost_len = ghost_writer_finish(&ghost_w, total);
        ghost_track = race_track;
        {   /* grava no Memory Card se melhorou (formato modes.h) */
            char fn[40];
            static u8 mc_buf[64 * 1024 + 64];
            if (ghost_mc_filename(race_track, fn, sizeof(fn)) == 0) {
                int n = ghost_mc_pack(mc_buf, sizeof(mc_buf), ghost_buf,
                                      (u32)ghost_len, cfg.character,
                                      cfg.kart, tt.best_lap_frames);
                if (n > 0) ghost_mc_store_file(fn, mc_buf, (u32)n);
            }
        }
        u32 lap_ms = tt.best_lap_frames * 1000 / 60;
        u32 tot_ms = total * 1000 / 60;
        /* Fase 13: novo recorde ANTES de gravar (primeira vez
         * conta, como o slot vazio original; o original marca
         * recorde se entra no top 5, aqui o save so guarda o
         * melhor tempo - adaptacao documentada no menu.h). */
        int tt_new_lap = !save.best_lap_ms[race_track] ||
                         lap_ms < save.best_lap_ms[race_track];
        int tt_new_total = !save.best_total_ms[race_track] ||
                           tot_ms < save.best_total_ms[race_track];
        if (tt_new_lap)
            save.best_lap_ms[race_track] = lap_ms;
        if (tt_new_total) {
            save.best_total_ms[race_track] = tot_ms;
            save.tt_char[race_track] = cfg.character;
            save.tt_kart[race_track] = cfg.kart;
        }
        save_mc_store(&save);
        entries[0].character = cfg.character;
        entries[0].points = 0;
        entries[0].total_ms = tot_ms;
        menu_show_tt_result(&menu, entries, 1, 0,
                            tt_new_total, tt_new_lap, lap_ms);
    } else if (cfg.mode == MENU_MODE_BATTLE) {
        for (int i = 0; i < 8; i++) {
            entries[i].character = chars[i];
            entries[i].points = battle.balloons[i] * 10 + battle.reserve[i];
            entries[i].total_ms = 0;
        }
        /* ordena por pontos desc (simples) */
        for (int i = 0; i < 8; i++)
            for (int j = i + 1; j < 8; j++)
                if (entries[j].points > entries[i].points) {
                    MenuResultEntry t = entries[i];
                    entries[i] = entries[j]; entries[j] = t;
                }
        for (int i = 0; i < 8; i++)
            if (entries[i].character == cfg.character) player_idx = i;
        menu_show_results(&menu, entries, 8, player_idx, 0);
    } else if (cfg.mode == MENU_MODE_MISSION) {
        mission.elapsed_frames = race.frame;
        mission_finish_race(&mission, race.karts[0].position);
        int stars = mission.stars;
        int idx = cfg.cup * 9 + cfg.track;
        /* Fase 13: nota anterior p/ o piscar de novo recorde
         * (ler antes de atualizar o slot). */
        int prev_grade =
            menu_mission_grade_from_save(save.mission_rank[idx]);
        /* slot guarda grade-1 (1..6); 6 = estrela */
        if (mission.grade - 1 > save.mission_rank[idx])
            save.mission_rank[idx] = (u8)(mission.grade - 1);
        save_mc_store(&save);
        entries[0].character = cfg.character;
        entries[0].points = stars;
        entries[0].total_ms = race.player_finish_frame * 1000 / 60;
        menu_show_mission_result_ex(&menu, entries, 1, 0,
                                    mission.grade, mission.score,
                                    prev_grade);
    } else { /* VS: serie completa fase 6 */
        if (vs_active) f6_vs_record_race(&vs, order);
        for (int i = 0; i < 8; i++) {
            entries[i].character = chars[order[i]];
            entries[i].points = vs_active ? vs.points[order[i]]
                                          : gp_points_for_position(i + 1);
            entries[i].total_ms = race.karts[order[i]].finished
                ? race.karts[order[i]].finish_frame * 1000 / 60 : 0;
            if (order[i] == 0) player_idx = i;
        }
        menu_show_results(&menu, entries, 8, player_idx, 0);
    }
    app = ST_MENU;
    preview_kart = -1; /* VRAM foi resetada p/ a corrida */
}

int main(int argc, char *argv[])
{
    /* Fase 14 frente F (fase 13: "trava ao abrir o jogo"): cada
     * etapa bloqueante do boot e' nomeada na tela ANTES de
     * esperar, e nada pesado carrega antes do titulo. Ordem:
     * Sif/SBV -> GS+azul (1a imagem) -> modulos IOP -> fonte/UI
     * (carga preguicosa no 1o hud_draw_boot) -> controle ->
     * save (timeout no save_mc.c) -> BDM/USB (so mass:) ->
     * manifest -> existencia dos assets -> titulo. A corrida e
     * o audio (~3,3 MB) so carregam depois, com progresso. */
    SifInitRpc(0);
    /* Patch SBV: sem ele, IRX embutido (audio/BDM) trava no PCSX2
     * (causa raiz das fases 3.5/3.6, corrigida na 3.7). */
    int sbv_lmb = sbv_patch_enable_lmb();
    int sbv_prefix = sbv_patch_disable_prefix_check();
    audio_note_sbv(sbv_lmb, sbv_prefix);
    const char *argv0 = argc > 0 ? argv[0] : NULL;
    assets_init(argv0);
    assets_set_progress_cb(boot_progress_cb, NULL);

    g_gs = init_gs();
    boot_blue(g_gs); /* azul = antes de fonte/UI/modulos IOP */
    load_iop_modules();
    g_font = gsKit_init_fontm();
    gsKit_fontm_upload(g_gs, g_font);
    g_font->Spacing = 0.58f;
    g_font->Align = GSKIT_FALIGN_LEFT;
    /* 1o hud_draw_boot: carrega font.mk2f + ui/menu.mk2u. */
    boot_present(g_gs, g_font, "iniciando controle...");
    pad_input_init();

    boot_present(g_gs, g_font, "lendo save do Memory Card...");
    save_defaults(&save);
    save_mc_init();
    (void)save_mc_load(&save); /* timeout interno: nunca trava */
    menu_init(&menu, &save);

    track_buf = memalign(64, TRACK_BUF_SIZE);
    race_buf = memalign(64, RACE_BUF_SIZE);
    audio_buf = memalign(64, AUDIO_BUF_SIZE);
    manifest_buf = memalign(64, MANIFEST_SIZE);
    preview_buf = memalign(64, KART_BUF_SIZE);
    for (int i = 0; i < RACE_KARTS; i++)
        kart_bufs[i] = memalign(64, KART_BUF_SIZE);
    /* BDM antes de qualquer leitura: antes o manifest era
     * sondado em mass: sem driver (miss garantido no PS2 real)
     * e so depois a pilha USB subia. Em host/ISO nao faz nada. */
    if (argv0 && strncmp(argv0, "mass", 4) == 0)
        boot_present(g_gs, g_font, "montando USB (BDM)...");
    assets_mass_init();
    boot_present(g_gs, g_font, "lendo manifest.txt...");
    if (manifest_buf) {
        int mb = assets_load_file("manifest.txt", manifest_buf,
                                  MANIFEST_SIZE - 1);
        if (mb > 0) ((char *)manifest_buf)[mb] = 0;
        else ((char *)manifest_buf)[0] = 0;
    }
    /* Deteccao p/ tela de erro SEM pre-carregar a corrida:
     * existencia da pista 0 + race + kart (nomes novos ou
     * antigos). Arquivo corrompido aparece nomeado ao largar
     * (start_race), nao como trava no boot. */
    boot_present(g_gs, g_font, "verificando assets...");
    cfg.character = 0; cfg.kart = 0; cfg.cc_value = 150;
    cfg.mode = MENU_MODE_GRAND_PRIX;
    have_assets =
        (assets_exists("tracks/t00.mk2m") ||
         assets_exists("track.mk2m")) &&
        (assets_exists("tracks/t00.mk2r") ||
         assets_exists("race.mk2r")) &&
        (assets_exists("karts/k00.mk2m") ||
         assets_exists("kart.mk2m"));
    /* Fase 16 frente D: se so a raiz veio (Figure-8 abre, o
     * resto nao), avisa ja no boot nomeando a subpasta que
     * falta, em vez de falhar mudo na 2a pista. */
    if (have_assets && !assets_exists("tracks/t01.mk2m"))
        boot_present_n(g_gs, g_font, assets_last_missing(), 180);
    preview_kart = -1;
    /* Audio do menu depois do titulo na tela (loop, ~0,25 s):
     * as rotas do audsrv resolvem no menu com diag visivel,
     * como o audio.c pede desde a fase 5. */
    audio_boot_pending = have_assets && audio_buf != NULL;
    printf("MKDS-PS2 boot: assets=%d argv0=%s\n", have_assets,
           argv0 ? argv0 : "(sem argv0)");

    MkdsRaceState st;
    memset(&st, 0, sizeof(st));
    st.lap = 1; st.position = 8; st.laps_total = 3;
    int loop_frame = 0;

    for (;;) {
        MkdsPad pad;
        pad_input_poll(&pad);
        if (audio_boot_pending && app == ST_MENU &&
            loop_frame >= 15) {
            /* Titulo ja na tela: le o MK2A do tema do titulo
             * (a000/SEQ_0, fase 15E) e dispara o init assincrono
             * (rotas/watchdog no audio.c, diag visivel no titulo).
             * Assets antigos sem a000: fallback pista 0 residente
             * (comportamento anterior, bip de prova + Figure-8 sem
             * reload), com o diag nomeando o arquivo ausente. */
            audio_boot_pending = 0;
            int ab = assets_load_file("audio/a000.mk2a", audio_buf,
                                      AUDIO_BUF_SIZE);
            if (ab > 0) {
                snprintf(cur_audio_name, sizeof(cur_audio_name),
                         "audio/a000.mk2a");
                audio_started = 1;
                audio_init_async(audio_buf, ab);
            } else {
                menu_music_missing[0] = 1;
                char aname[64] = "audio.mk2a";
                manifest_audio_for(0, aname, sizeof(aname));
                ab = assets_load_file(aname, audio_buf,
                                      AUDIO_BUF_SIZE);
                if (ab > 0) {
                    snprintf(cur_audio_name, sizeof(cur_audio_name),
                             "%s", aname);
                    audio_started = 1;
                    audio_init_async(audio_buf, ab);
                }
            }
        }
        audio_poll_frame();
        if (app == ST_MENU && have_assets) menu_music_update();
        if (!audio_beeped && audio_ready()) {
            /* Bip de prova so sem musica de menu (assets antigos);
             * com a000/a001, quem prova e' a propria musica. */
            int midx = 0;
            const char *mwant = menu_music_file(&midx);
            if (mwant && menu_music_missing[midx]) {
                audio_beeped = 1;
                audio_sfx("sfx_go", 70);
            } else if (audio_music_playing()) {
                audio_beeped = 1;
            }
        }
        if (want_music && audio_ready() && app == ST_RACE) {
            audio_music_start();
            want_music = 0;
        }
        loop_frame++;
        gsKit_clear(g_gs, GS_SETREG_RGBAQ(0x5E, 0xB4, 0xE8, 0x80, 0x00));

        if (!have_assets) {
            scene_draw_placeholder(g_gs, &st);
            hud_draw_no_assets(g_gs, g_font, assets_report(), 0, 0, 0);
            gsKit_queue_exec(g_gs);
            gsKit_sync_flip(g_gs);
            continue;
        }


        if (app == ST_AWARD) {
            /* Cerimonia Award (fase 9 frente C): os 3 primeiros
             * DIRIGEM pelo curso Award seguindo os EPOI (IA
             * original, scene_award_kart_step), camera CAME
             * seguindo a posicao real de cada kart. Sem o
             * c00.mk2r (assets antigos), fallback p/ o podio
             * estatico das fases 7/8. */
            award_frame++;
            float award_pos[3][3];
            if (award_drive_ok) {
                for (int i = 0; i < 3; i++) {
                    scene_award_kart_step(&award_path,
                        &award_karts[i], (u32)award_frame,
                        award_base[i], award_accel[i],
                        award_end_accel[i], award_end_ratio[i]);
                    /* Y do chao KCL do Award (a sim. so faz XZ) */
                    fx32 gy; int surf;
                    float ground_y = award_karts[i].pos[1];
                    if (race_ground(&award_rd,
                                    FX(award_karts[i].pos[0]),
                                    FX(award_karts[i].pos[2]),
                                    FX(award_karts[i].pos[1] + 6.0f),
                                    &gy, &surf))
                        ground_y = FXF(gy);
                    /* Fase 10: colisao com as paredes KCL do
                     * Award (antes o kart atravessava a parede:
                     * centro a 0,11-0,31 unid. dela, raio 0,5). */
                    scene_award_collide_walls(&award_karts[i],
                        award_walls, award_wall_count, ground_y,
                        award_radius[i]);
                    award_pos[i][0] = award_karts[i].pos[0];
                    award_pos[i][1] = ground_y +
                                      award_karts[i].hop_y;
                    award_pos[i][2] = award_karts[i].pos[2];
                }
            }
            MeshCamera cam;
            memset(&cam, 0, sizeof(cam));
            cam.fov_y_deg = 58.0f; cam.near_z = 1.0f;
            cam.far_z = 1600.0f;
            cam.width = MKDS_SCREEN_W; cam.height = MKDS_SCREEN_H;
            RaceKart *p0 = &race.karts[award_order[0]];
            float center[3] = { FXF(p0->pos[0]), FXF(p0->pos[1]),
                                FXF(p0->pos[2]) };
            if (award_drive_ok) {
                center[0] = award_pos[0][0];
                center[1] = award_pos[0][1];
                center[2] = award_pos[0][2];
            } else if (award_scene_ok) {
                center[0] = award_center[0];
                center[1] = award_scene.bounds_min[1];
                center[2] = award_center[2];
            }
            float ang = award_frame * 0.008f;
            mesh_camera_behind(&cam, center, ang, 22.0f, 7.0f,
                               6.0f, 1.5f);
            if (award_cam_ok && award_scene_ok) {
                /* fase 8: cadeia CAME original do curso Award;
                 * fase 9: look_at segue o kart real da posicao
                 * que o entry pede (antes: centro da cena). */
                s32 kp[3][3];
                for (int i = 0; i < 3; i++) {
                    if (award_drive_ok) {
                        kp[i][0] = FX(award_pos[i][0]);
                        kp[i][1] = FX(award_pos[i][1] + 1.0f);
                        kp[i][2] = FX(award_pos[i][2]);
                    } else {
                        kp[i][0] = FX(center[0]);
                        kp[i][1] = FX(center[1] + 2.0f);
                        kp[i][2] = FX(center[2]);
                    }
                }
                F6AwardCamFrame fr;
                if (f6_award_cam_at(&award_cam, (u32)award_frame,
                                    kp, &fr) == 0) {
                    float eye[3] = { FXF(fr.pos[0]), FXF(fr.pos[1]),
                                     FXF(fr.pos[2]) };
                    float look[3] = { FXF(fr.look_at[0]),
                                      FXF(fr.look_at[1]),
                                      FXF(fr.look_at[2]) };
                    { const float up[3]={0,1,0}; mesh_camera_look_at(&cam, eye, look, up); }
                }
            }
            MeshStats stats; memset(&stats, 0, sizeof(stats));
            MeshMat34 ident; mesh_mat_identity(&ident);
            scene_draw(award_scene_ok ? &award_scene : &track_scene,
                       g_gs, &ident, &cam, &stats);
            if (trophy_ok) {
                /* Trofeu 3D sobre o vencedor dirigindo (no
                 * original ele e overlay da tela de resultado,
                 * trophy.c; aqui mantem o modelo da fase 7
                 * visivel junto do 1o colocado). */
                float tpos[3] = { center[0], center[1] + 4.5f,
                                  center[2] };
                MeshMat34 tm;
                mesh_mat_yaw_pos(&tm, award_frame * 0.02f, tpos);
                scene_draw(&trophy_scene, g_gs, &tm, &cam, &stats);
            }
            static const float podium_x[3] = {0.0f, -4.5f, 4.5f};
            static const float podium_h[3] = {2.2f, 1.4f, 0.9f};
            for (int i = 0; i < 3; i++) {
                int ki = award_order[i];
                if (!kart_scene_ok[ki]) continue;
                float pos[3];
                float yaw;
                if (award_drive_ok) {
                    pos[0] = award_pos[i][0];
                    pos[1] = award_pos[i][1];
                    pos[2] = award_pos[i][2];
                    yaw = award_karts[i].yaw;
                } else {
                    pos[0] = center[0] + podium_x[i];
                    pos[1] = center[1] + podium_h[i] +
                        FXF(f6_award_kart_y_offset(ki)) * 0.05f;
                    pos[2] = center[2];
                    yaw = 3.14159f;
                }
                MeshMat34 model;
                mesh_mat_yaw_pos(&model, yaw, pos);
                for (int r = 0; r < 3; r++)
                    for (int cc2 = 0; cc2 < 3; cc2++)
                        model.m[r][cc2] *= KART_SCALE;
                float dx = pos[0] - cam.pos[0];
                float dz = pos[2] - cam.pos[2];
                float dist = sqrtf(dx * dx + dz * dz);
                int use_driver = award_drive_ok &&
                                 award_driver_ok[i];
                scene_draw_kart_ex(&kart_scenes[ki], g_gs, &model,
                                   &cam, &stats, dist, use_driver);
                if (use_driver) {
                    /* Piloto animado (fase 10: os 3 primeiros).
                     * Animacao do EPOI values[2] via
                     * gPointLinkAnimationIndices {0,2,3,1}:
                     * 0 drive, 1 spin, 2 win (ALTERNATE),
                     * 3 lose (LOST) -- character_animation.c.
                     * No c00 real so 0/2 aparecem (values[2]
                     * 0/1), mas o mapa completo fica ligado. */
                    Scene *dsc = ki == 0 ? &driver_scene
                                         : &award_driver_scenes[i];
                    static const char *anim_names[4] = {
                        "drive", "spin", "win", "lose"
                    };
                    int anim = award_karts[i].anim & 3;
                    int ai = scene_find_node_anim(dsc,
                                                  anim_names[anim]);
                    int frame = 0;
                    if (ai >= 0) {
                        int frames = dsc->node_anims[ai].frames;
                        if (frames > 0)
                            frame = anim == 0
                                  ? (frames - 1) / 2
                                  : award_frame % frames;
                    }
                    int face = scene_find_mat_anim(dsc, "face");
                    if (face >= 0)
                        scene_set_mat_anim(dsc, face,
                            (anim >= 2 ||
                             (award_frame % 200) < 6) ? 1 : 0);
                    scene_draw_node_anim(dsc, g_gs, 0, ai,
                                         frame, &model, &cam,
                                         &stats);
                }
            }
            {
                char line[96];
                int phase = f6_award_phase((u32)award_frame);
                snprintf(line, sizeof(line), "%s - %s",
                         menu_cup_names[cfg.cup],
                         award_trophy == 3 ? "OURO" :
                         award_trophy == 2 ? "PRATA" : "BRONZE");
                gsKit_fontm_print_scaled(g_gs, g_font, 180, 60, 10,
                    0.9f, GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
                    line);
                snprintf(line, sizeof(line), "grade %s  %d estrelas",
                         f6_grade_name(gp_grade(&gp)), gp_stars(&gp, 0));
                gsKit_fontm_print_scaled(g_gs, g_font, 200, 380, 10,
                    0.7f, GS_SETREG_RGBAQ(0xFF, 0xE0, 0x40, 0x80, 0),
                    line);
                (void)phase;
            }
            if (award_frame >= F6_AWARD_TOTAL_FRAMES ||
                (pad.pressed & (PAD_CROSS | PAD_START))) {
                if (award_pending_credits) {
                    int n = assets_load_file("credits.txt", credits_buf,
                                             sizeof(credits_buf) - 1);
                    credits_lines = 0; credits_frame = 0;
                    if (n > 0) {
                        credits_buf[n] = 0;
                        for (int i = 0; i < n; i++)
                            if (credits_buf[i] == '\n') credits_lines++;
                        app = ST_CREDITS;
                    } else {
                        app = ST_MENU;
                    }
                    award_pending_credits = 0;
                } else {
                    app = ST_MENU;
                }
            }
            gsKit_queue_exec(g_gs);
            gsKit_sync_flip(g_gs);
            continue;
        }

        if (app == ST_CREDITS) {
            /* Staff roll (fase 6): creditos do asset gerado da ROM,
             * rolando 1 linha a cada 90 frames. */
            credits_frame++;
            int first = f6_credits_line((u32)credits_frame,
                                        credits_lines);
            gsKit_fontm_print_scaled(g_gs, g_font, 220, 40, 10, 0.9f,
                GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
                "STAFF CREDITS");
            if (first >= 0) {
                const char *p = credits_buf;
                for (int i = 0; i < first && *p; i++)
                    while (*p && *p++ != '\n') ;
                for (int row = 0; row < 12 && *p; row++) {
                    char line[80];
                    int n = 0;
                    while (p[n] && p[n] != '\n' && n < 79) n++;
                    memcpy(line, p, n); line[n] = 0;
                    gsKit_fontm_print_scaled(g_gs, g_font, 120,
                        90 + row * 26, 10, 0.6f,
                        GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
                        line);
                    p += n + (p[n] == '\n' ? 1 : 0);
                }
            }
            if (first < 0 || (pad.pressed & (PAD_CROSS | PAD_START)))
                app = ST_MENU;
            gsKit_queue_exec(g_gs);
            gsKit_sync_flip(g_gs);
            continue;
        }

        if (app == ST_MENU) {
            MenuAction a = menu_update_ex(&menu, pad.pressed, pad.buttons,
                                          pad.lx, pad.ly);
            if (a == MENU_ACTION_SAVE) save_mc_store(&save);
            if (a == MENU_ACTION_DENIED) audio_sfx("sfx_collision", 50);
            if (a == MENU_ACTION_START_RACE) {
                cfg = menu.config;
                save.last_mode = cfg.mode; save.last_cc = cfg.cc;
                save.last_char = cfg.character; save.last_kart = cfg.kart;
                if (cfg.mode == MENU_MODE_GRAND_PRIX) {
                    gp_init(&gp, cfg.cup, cfg_mode_cc());
                    gp_active = 1;
                    start_race(0, gp_current_track(&gp));
                } else if (cfg.mode == MENU_MODE_BATTLE) {
                    start_race(1, cfg.track);
                } else if (cfg.mode == MENU_MODE_MISSION) {
                    MissionDef def;
                    int track = 0;
                    if (mission_def(cfg.cup + 1, cfg.track, &def) == 0)
                        track = def.track_id % 32;
                    /* Fase 10: palco de chefe MR_stage
                     * (course_kind=3 -> tracks/m0N; antes caia
                     * na Figure-8). course_kind 1 (arena de
                     * batalha) e 2 (extra) seguem no fallback
                     * antigo -- fora do escopo desta frente. */
                    if (mission_def(cfg.cup + 1, cfg.track,
                                    &def) == 0 &&
                        def.course_kind == 3)
                        start_race(2, def.course_index % 4);
                    else
                        start_race(0, track);
                } else if (cfg.mode == MENU_MODE_VS) {
                    F6VsRules rules;
                    memset(&rules, 0, sizeof(rules));
                    /* fase 7: regras escolhidas na tela do menu */
                    rules.cc = cfg.cc_value; rules.mirror = cfg.mirror;
                    rules.cpu = cfg.vs_cpu;
                    rules.track_list = cfg.vs_track_list;
                    rules.rule = cfg.vs_rule;
                    rules.rule_count = cfg.vs_rule_count;
                    rules.teams = cfg.vs_teams;
                    rules.start_track = cfg.track;
                    rules.player_team = cfg.vs_player_team;
                    vs_active = f6_vs_init(&vs, &rules, 0x4D4B4453u) == 0;
                    start_race(0, vs_active ? vs.current_track
                                            : cfg.track);
                } else {
                    start_race(0, cfg.track);
                }
            } else if (menu.screen == MENU_ST_RESULTS &&
                       (pad.pressed & (PAD_CROSS | PAD_START))) {
                if (gp_active && !gp.done) {
                    start_race(0, gp_current_track(&gp));
                } else if (vs_active && !vs.done &&
                           cfg.mode == MENU_MODE_VS) {
                    start_race(0, vs.current_track);
                } else {
                    menu_reset_to_title(&menu);
                }
            }
            if (app == ST_MENU) {
                /* Fase 15E (trava ao escolher kart -> copa): os
                 * bundles UI das telas anteriores ficavam
                 * residentes e o alocador bump de VRAM estourava
                 * ao somar copa/preview/fonte (upload p/ VRAM
                 * invalida = GS travado no PCSX2). Trocar de tela
                 * reseta a VRAM: cada tela sobe so o que desenha
                 * (bg/botoes/fonte, ~100-400 KB dos ~1,3 MB livres).
                 * Preview recarrega na tela de personagem/kart. */
                static int last_menu_screen = -1;
                if ((int)menu.screen != last_menu_screen) {
                    last_menu_screen = (int)menu.screen;
                    vram_reset();
                    preview_kart = -1;
                    preview_ok = 0;
                }
                if (menu.screen == MENU_ST_CHARACTER ||
                    menu.screen == MENU_ST_KART) {
                    /* Preview segue o cursor na tela de
                     * personagem (antes mostrava sempre o
                     * personagem ja confirmado). */
                    int ch = menu.screen == MENU_ST_CHARACTER
                        ? menu.cursor : menu.config.character;
                    int slot = menu.screen == MENU_ST_KART
                        ? (menu.cursor % 3)
                        : (menu.config.kart / 3 == ch
                               ? menu.config.kart % 3 : 0);
                    preview_ensure(ch, slot);
                    /* Fundo xadrez atras do modelo (antes o
                     * recorte do preview mostrava a cor de clear:
                     * caixa azul solida, video fase 15). O
                     * menu_draw preserva este retangulo. */
                    menu_draw_loading_bg(g_gs);
                    preview_draw(loop_frame);
                }
                /* Diag sempre visivel no titulo/menu principal
                 * (rota/estado/vol); nas outras telas so quando
                 * algo esta errado (fase 15E). */
                const char *mdiag = menu_audio_diag();
                if (menu.screen != MENU_ST_TITLE &&
                    menu.screen != MENU_ST_MAIN &&
                    audio_ready() && !audio_music_bad() &&
                    (audio_music_playing() ||
                     menu.screen == MENU_ST_RESULTS))
                    mdiag = NULL;
                menu_draw(g_gs, g_font, &menu, mdiag);
            }
            gsKit_queue_exec(g_gs);
            gsKit_sync_flip(g_gs);
            continue;
        }

        /* INTRO flyover (sem HUD, nome da pista embaixo-esquerda) e
         * CORRIDA compartilham o desenho 3D. */
        RaceKart *p = &race.karts[0];
        float kart_pos[3] = { FXF(p->pos[0]), FXF(p->pos[1]),
                              FXF(p->pos[2]) };
        float kart_yaw = FXF(p->yaw);
        MeshCamera cam;
        memset(&cam, 0, sizeof(cam));
        /* FOV vertical original: half-fov 0x157c (~30,2 graus) */
        cam.fov_y_deg = 60.4f; cam.near_z = 1.0f; cam.far_z = 1600.0f;
        cam.width = MKDS_SCREEN_W; cam.height = MKDS_SCREEN_H;

        if (app == ST_INTRO) {
            intro_frame++;
            float t = intro_frame / 180.0f;
            float ang = kart_yaw + 2.6f - t * 2.2f;
            float cx = kart_pos[0] - sinf(ang) * 26.0f;
            float cz = kart_pos[2] - cosf(ang) * 26.0f;
            float eye[3] = { cx, kart_pos[1] + 9.0f - t * 4.0f, cz };
            mesh_camera_behind(&cam, kart_pos, ang, 26.0f,
                               9.0f - t * 4.0f, 8.0f, 1.5f);
            cam.pos[0] = eye[0]; cam.pos[2] = eye[2];
            /* Flyover (fase 16): toca assim que o MK2A da intro
             * sobe; a intro do port tem 180 frames (3 s), menos
             * que os ~10,6/4,2 s da SEQ original, entao o corte
             * e' a troca p/ a pista no fim da intro/skip. */
            if (flyover_active && audio_ready() &&
                !audio_music_playing() && !audio_music_bad())
                audio_music_start();
            /* Fase 17: antecipa a troca flyover->pista p/ o frame
             * 120 da intro (era so no fim/skip). O upload pista
             * (~1,2-1,5 MB) + vozes (~0,3-0,5 MB) p/ a SPU2 via
             * RPC com o IOP comeca 60 frames (1 s) antes da
             * contagem: musica/bips tem 2 s ate o bip de 120 e
             * 4 s ate o GO, contra 1 s/3 s -- no hardware lento
             * o upload nao atrasa mais a largada. Seguro porque:
             * (a) swap zera flyover_active (sem troca dupla; o
             * skip/fim abaixo so troca se ainda ativo); (b)
             * want_music so da play com app==ST_RACE (gate no
             * topo do loop), entao a musica da pista nao entra
             * durante a intro -- quem corta e' o flyover, que ja
             * era cortado aos 180 frames dos ~10,6/4,2 s da SEQ;
             * (c) so antecipa com o flyover ja residente
             * (audio_ready): se ele ainda esta subindo, nada muda
             * e a troca fica p/ o fim da intro como na fase 16,
             * sem disputar o upload em andamento. */
            if (flyover_active && intro_frame >= 120 &&
                audio_ready())
                swap_flyover_to_track_audio();
            if (intro_frame >= 180 ||
                (pad.pressed & (PAD_CROSS | PAD_START))) {
                app = ST_RACE;
                /* Fase 5: minimapa sempre visivel ao largar. A opcao
                 * salva "oculto" fazia ele "sumir depois da largada"
                 * (video fase 4); SELECT alterna durante a corrida. */
                st.minimap_mode = (save.options[2] % 3 == 2)
                    ? 0 : save.options[2] % 3;
                if (flyover_active) {
                    /* Sobe pista+vozes (pre-lidos); want_music
                     * da play quando o upload terminar, durante
                     * a contagem -- igual ao reload menu->pista
                     * da fase 15, so que sem leitura de disco. */
                    swap_flyover_to_track_audio();
                } else if (audio_ready()) audio_music_start();
                else want_music = 1;
            }
        } else {
            /* Chase suavizado (fase 15F, ver cam_eye acima):
             * alvo atras do kart sem atravessar parede/chao
             * (race_camera_eye, fase 5), olho persegue o alvo
             * com o easing original; lookAt no kart (nao 8
             * unid. a frente: aquilo jogava o kart p/ baixo e
             * amplificava o giro). Teleporte/respawn: snap. */
            float goal[3];
            race_camera_eye(&rd, kart_pos, kart_yaw,
                            11.0f, 5.0f, goal);
            if (!cam_state_ok) {
                for (int j = 0; j < 3; j++) {
                    cam_eye[j] = goal[j];
                    cam_prev_kart[j] = kart_pos[j];
                }
                cam_look_y = kart_pos[1] + 2.0f;
                cam_state_ok = 1;
            }
            float mvx = kart_pos[0] - cam_prev_kart[0];
            float mvz = kart_pos[2] - cam_prev_kart[2];
            if (mvx * mvx + mvz * mvz > 100.0f) {
                for (int j = 0; j < 3; j++) cam_eye[j] = goal[j];
                cam_look_y = kart_pos[1] + 2.0f;
            } else {
                cam_eye[0] += mvx;
                cam_eye[2] += mvz;
                cam_eye[0] += (goal[0] - cam_eye[0]) * 0.07f;
                cam_eye[2] += (goal[2] - cam_eye[2]) * 0.07f;
                cam_eye[1] += (goal[1] - cam_eye[1]) * 0.35f;
            }
            for (int j = 0; j < 3; j++) cam_prev_kart[j] = kart_pos[j];
            cam_look_y += (kart_pos[1] + 2.0f - cam_look_y) * 0.8f;
            {
                float tgt[3] = { kart_pos[0], cam_look_y, kart_pos[2] };
                const float up[3] = { 0.0f, 1.0f, 0.0f };
                mesh_camera_look_at(&cam, cam_eye, tgt, up);
            }
            if (pad.pressed & PAD_SELECT)
                st.minimap_mode = (st.minimap_mode + 1) % 3;
            if (pad.pressed & PAD_START) { /* pausa simples: menu */
                audio_music_stop(); audio_engine(0, 0);
                gp_active = 0;
                menu_reset_to_title(&menu);
                app = ST_MENU;
                preview_kart = -1;
                gsKit_queue_exec(g_gs);
                gsKit_sync_flip(g_gs);
                continue;
            }
            RaceInput2 in;
            memset(&in, 0, sizeof(in));
            in.steer = (fx32)(-pad.lx * 4096.0f);
            /* Mirror geometrico: mundo espelhado, direcao normal. */
            if (pad.lx < -0.5f && prev_lx >= -0.5f) in.steer_pressed = 1;
            if (pad.lx > 0.5f && prev_lx <= 0.5f) in.steer_pressed = -1;
            prev_lx = pad.lx;
            in.accel = (pad.buttons & PAD_CROSS) != 0;
            in.brake = (pad.buttons & PAD_SQUARE) != 0;
            in.drift = (pad.buttons & (PAD_R1 | PAD_R2)) != 0;
            in.item_use = (pad.pressed & (PAD_L1 | PAD_CIRCLE)) != 0;
            /* fase 11: tilt no ar (cima/baixo DS) no DualShock 2 */
            in.tilt = (pad.ly < -0.5f || (pad.buttons & PAD_UP)) ? 1
                    : (pad.ly > 0.5f || (pad.buttons & PAD_DOWN)) ? -1
                    : 0;
            int prev_lap = p->lap;
            /* snapshot p/ atribuir som/voz de item (quem usou o que) */
            int prev_held[RACE_KARTS], prev_held_n[RACE_KARTS];
            for (int i = 0; i < RACE_KARTS; i++) {
                prev_held[i] = race.items.karts[i].held;
                prev_held_n[i] = race.items.karts[i].held_count;
            }
            int prev_star = race.items.karts[0].star_timer;
            int prev_finished = race.player_finished;
            race_step(&race, &in);
            mesh_fade_fog_tick(); /* fase 8: flash do trovao */

            /* eventos de audio */
            if (p->events & RACE_EV_HOP) audio_sfx("sfx_hop", 70);
            if (p->events & RACE_EV_DRIFT_READY)
                audio_sfx("sfx_drift_ready", 80);
            if (p->events & RACE_EV_BOOST) audio_sfx("sfx_boost", 90);
            if (p->events & RACE_EV_COLLISION)
                audio_sfx("sfx_collision", 80);
            if (p->events & RACE_EV_ITEM) mission_items++;
            if (race.item_events & ITEM_EV_ROULETTE_START)
                audio_sfx_item_roulette(0);
            if (race.item_events & ITEM_EV_ROULETTE_STOP_TRIPLE)
                audio_sfx_item_roulette(2);
            else if (race.item_events & ITEM_EV_ROULETTE_STOP)
                audio_sfx_item_roulette(1);
            /* Fase 6B: SFX de todos os itens + vozes nos eventos
             * certos (ids SSAR conferidos; ver ENGENHARIA-REVERSA). */
            {
                int ev = race.item_events;
                if (ev & ITEM_EV_USED) {
                    for (int i = 0; i < race.active_karts; i++) {
                        if (prev_held[i] == ITEM_NONE) continue;
                        if ((int)race.items.karts[i].held == prev_held[i] &&
                            race.items.karts[i].held_count ==
                                prev_held_n[i])
                            continue;
                        voice_at_kart(i, 7);
                        if (prev_held[i] != ITEM_BULLET_BILL &&
                            prev_held[i] != ITEM_STAR)
                            audio_sfx(item_sfx_name(
                                          (ItemId)prev_held[i]),
                                      i == 0 ? 95 : 60);
                    }
                }
                if (ev & ITEM_EV_EXPLOSION)
                    audio_sfx("sfx_explosion", 95);
                if (ev & ITEM_EV_LIGHTNING) {
                    mesh_fade_fog_start();
                    audio_sfx("sfx_thunder", 100);
                    audio_sfx("sfx_shrink", 80);
                }
                if (ev & ITEM_EV_BLOOPER)
                    audio_sfx("sfx_blooper_hit", 90);
                if (ev & ITEM_EV_STEAL) {
                    audio_sfx("sfx_boo_got", 90);
                    if (race.items.last_steal_from >= 0)
                        voice_at_kart(race.items.last_steal_from, 0);
                }
                if (ev & ITEM_EV_SHIELD_BLOCK)
                    audio_sfx("sfx_shield", 85);
                if (ev & ITEM_EV_HIT) {
                    audio_sfx("sfx_hit", 90);
                    for (int h = 0; h < race.items.hit_count; h++) {
                        int v = race.items.hit_victim[h];
                        int a = race.items.hit_attacker[h];
                        if (v >= 0 && v < RACE_KARTS)
                            voice_at_kart(v, 1);
                        if (a >= 0 && a < RACE_KARTS && a != v)
                            voice_at_kart(a, 8);
                    }
                }
                /* loops: estrela (muta a musica, igual original),
                 * tinta do blooper, casco/espinhoso viajando, orbita.
                 * Durante o jingle da volta final (fase 16) a
                 * estrela espera, como no original (StartKartStarSeq
                 * fica pendente com mLastLapSeqState tocando): nem
                 * muta o jingle ao comecar, nem reinicia a musica
                 * ao acabar -- quem resolve e' o fim do jingle. */
                int star = race.items.karts[0].star_timer > 0;
                if (star && !prev_star && final_lap_timer == 0) {
                    audio_music_stop();
                    audio_sfx_loop(AUDIO_CH_STAR, "sfx_star_music",
                                   1, 90);
                } else if (!star && prev_star) {
                    audio_sfx_loop(AUDIO_CH_STAR, "sfx_star_music",
                                   0, 0);
                    audio_sfx("sfx_effect_end", 80);
                    if (final_lap_timer == 0)
                        audio_music_start_pitch(
                            final_lap_fast ? 117 : 100);
                }
                audio_sfx_loop(AUDIO_CH_BLOOPER, "sfx_blooper_loop",
                               race.items.karts[0].ink_timer > 0, 60);
                const char *shell_loop = NULL;
                for (int i = 0; i < ITEM_MAX_OBJECTS; i++) {
                    int k = race.items.objects[i].kind;
                    if (k == OBJ_SPINY_SHELL) shell_loop = "sfx_spiny";
                    else if (k == OBJ_RED_SHELL && !shell_loop)
                        shell_loop = "sfx_shell_red";
                    else if (k == OBJ_GREEN_SHELL && !shell_loop)
                        shell_loop = "sfx_shell_green";
                }
                audio_sfx_loop(AUDIO_CH_SHELL,
                               shell_loop ? shell_loop
                                          : "sfx_shell_green",
                               shell_loop != NULL, 45);
                int orbit = race.items.karts[0].held_count;
                if (orbit > 1 && orbit <= 3) {
                    char nm[16];
                    snprintf(nm, sizeof(nm), "sfx_orbit%d", orbit);
                    audio_sfx_loop(AUDIO_CH_ORBIT, nm, 1, 50);
                } else {
                    audio_sfx_loop(AUDIO_CH_ORBIT, "sfx_orbit1", 0, 0);
                }
                if ((p->events & RACE_EV_COLLISION) &&
                    (race.frame % 120) == 0)
                    audio_voice(chars[0], 0, 80);
                if (!prev_finished && race.player_finished &&
                    cfg.mode != MENU_MODE_BATTLE)
                    audio_voice(chars[0],
                                p->position == 1 ? 9
                                : p->position <= 4 ? 10 : 11, 100);
            }
            /* Volta final (fase 16): ao entrar na ultima volta o
             * original para a musica da pista, toca o jingle
             * SEQ62 e reinicia a pista com tempo 0x12c/0x100
             * (AdvanceSceneSoundLap/UpdateRaceSounds). Assets
             * antigos sem sfx_final_lap: audio_final_lap_start
             * retorna 0 sem parar nada e a musica segue (fase 15).
             * Battle (laps=99) nao tem volta final, igual original. */
            if (!final_lap_done && prev_lap < race.laps &&
                p->lap >= race.laps && race.laps >= 2 &&
                race.laps <= 9 && cfg.mode != MENU_MODE_BATTLE &&
                !race.player_finished) {
                final_lap_done = 1;
                if (audio_final_lap_start()) {
                    final_lap_fast = 1;
                    final_lap_timer = FINAL_LAP_JINGLE_FRAMES;
                    if (race.items.karts[0].star_timer > 0)
                        audio_sfx_loop(AUDIO_CH_STAR,
                                       "sfx_star_music", 0, 0);
                }
            } else if (final_lap_timer > 0 &&
                       --final_lap_timer == 0) {
                if (race.items.karts[0].star_timer > 0) {
                    /* estrela ainda ativa: ela volta, musica nao */
                    audio_sfx_loop(AUDIO_CH_STAR, "sfx_star_music",
                                   1, 90);
                } else if (audio_ready()) {
                    audio_music_start_pitch(117);
                } else {
                    want_music = 1;
                }
            }
            if (race.countdown != prev_countdown) {
                if (race.countdown == 180 || race.countdown == 120 ||
                    race.countdown == 60)
                    audio_sfx("sfx_count", 90);
                if (race.countdown == 0) {
                    audio_sfx("sfx_go", 100);
                    if (in.accel) audio_voice(chars[0], 5, 100);
                }
                prev_countdown = race.countdown;
            }
            int eng_vol = 25 + (int)(FXF(p->speed) * 110.0f);
            if (eng_vol > 85) eng_vol = 85;
            audio_engine(race.countdown == 0, eng_vol);

            /* modos: eventos por frame */
            if (p->drifting && !prev_drifting) mission_drifts++;
            prev_drifting = p->drifting;
            if (cfg.mode == MENU_MODE_TIME_TRIAL) {
                if (p->lap != prev_lap)
                    tt_on_lap_crossed(&tt, race.frame);
                ghost_writer_push(&ghost_w, race.frame, p->pos, p->yaw);
            } else if (cfg.mode == MENU_MODE_BATTLE) {
                for (int h = 0; h < race.items.hit_count; h++)
                    battle_hit(&battle, race.items.hit_victim[h],
                               race.items.hit_attacker[h]);
                if (battle.kind == BATTLE_SHINE &&
                    battle.shine_holder < 0) {
                    for (int i = 0; i < race.active_karts; i++) {
                        float dx = FXF(race.karts[i].pos[0] - rd.spawn[0]);
                        float dz = FXF(race.karts[i].pos[2] - rd.spawn[2]);
                        if (dx * dx + dz * dz < 4.0f) {
                            battle_shine_pickup(&battle, i);
                            break;
                        }
                    }
                }
                battle_inflate_hold(&battle, 0,
                    (pad.buttons & (PAD_CIRCLE | PAD_L2)) != 0);
                int ev = battle_tick(&battle);
                if (ev & BATTLE_EV_OVER) race_finished();
            } else if (cfg.mode == MENU_MODE_MISSION) {
                /* fase 6: objetos no mundo + contadores de score */
                if (mission_world_ok) {
                    int prev_coins = mission_world.coins_got;
                    int mev = f6_mission_world_touch(
                        &mission_world, p->pos, FX(1.2f));
                    if (mev & F6_MEV_COIN) {
                        int got = mission_world.coins_got - prev_coins;
                        if (got < 1) got = 1;
                        if (mission.def.kind_orig == 1 ||
                            mission.def.kind_orig == 5)
                            mission_pending_count_up(&mission, got);
                        else
                            mission.count = mission_world.coins_got;
                    }
                    if (mev & F6_MEV_GATE)
                        mission.count = mission_world.gates_passed;
                    if (mev & F6_MEV_BOX)
                        mission.count = mission_world.boxes_got;
                    if ((mev & F6_MEV_BOSS) && !boss_ok)
                        mission_event(&mission, 1);
                    if (mev & F6_MEV_SIGN) mission.course_contacts++;
                }
                if (boss_ok) {
                    int boosted = p->boost_timer > 0 ||
                        race.items.karts[0].boost_timer > 0 ||
                        race.items.karts[0].star_timer > 0;
                    /* casco/bomba do jogador acertando perto do chefe */
                    int hit_item = 0;
                    if (race.shell_hit_kart > 0) hit_item = 1;
                    /* fase 9: alimenta roteiro do chefe */
                    f6_boss_set_mission_timer(&boss,
                        mission.timer ? mission.timer : 400);
                    f6_boss_set_balloons(&boss, battle.balloons[0]);
                    {
                        fx32 gy; int surf;
                        if (race_ground(&rd, boss.pos[0], boss.pos[2],
                                        boss.pos[1] + FX(20.0f),
                                        &gy, &surf)) {
                            /* Fase 10: agua do donketu/king ice
                             * ligada. No original nao e KCL: e o
                             * below-zero (IsNotRisingWithBelow-
                             * ZeroBit em UpdateDonketu: pos.y < 0
                             * mundo descendo conta o hit e entra
                             * no waterSink). water_y = 0 em
                             * unidades de modelo, has_water=1 so
                             * p/ 501/502. Palco MR_stage carrega
                             * desde a fase 10 frente C (chao a
                             * 37,5 modelo; agua em y=0). */
                            int has_water = boss.kind == 501 ||
                                            boss.kind == 502;
                            f6_boss_set_environment(&boss, gy, 0,
                                                    has_water);
                        }
                    }
                    int bev = f6_boss_update(&boss, p->pos, boosted,
                                             hit_item);
                    /* Fase 10 frente C: sons proprios dos
                     * chefes (sfx_boss_<id SSAR>, conversor),
                     * posicionais falloff 12 (InitSoundSource
                     * do bomb_king). Mapa evento/transicao ->
                     * id conferido nos *_king/hanachan/iwante/
                     * donketu/king_teresa.c da decompilacao.
                     * Aproximacoes: passo (callback de frame da
                     * animacao) toca na entrada do script, nao
                     * a cada passo; loops while-requested usam
                     * o canal ORBIT e esperam se o jogador tem
                     * item em orbita; 0x21b (camera iwante) e
                     * 0x253/0x252/0x24c (hanachan) convertidos
                     * sem gatilho proprio no roteiro atual. */
                    {
                        float dx = FXF(boss.pos[0] - p->pos[0]);
                        float dz = FXF(boss.pos[2] - p->pos[2]);
                        float fwd, side;
                        const char *one = NULL;   /* 1 tiro */
                        const char *loop_nm = NULL;
                        int trans = boss.script !=
                                    boss_snd_prev_script;
                        audio_listener_fwd_side(FXF(p->yaw), dx, dz,
                                                &fwd, &side);
                        if (boss_snd_cooldown > 0)
                            boss_snd_cooldown--;
                        /* startup (1o frame do chefe) */
                        if (boss_snd_prev_script < 0) {
                            if (boss.kind == 504) one = "sfx_boss_235";
                            else if (boss.kind == 503)
                                one = "sfx_boss_21e";
                            else if (boss.kind == 502)
                                one = "sfx_boss_240";
                            else if (boss.kind == 509)
                                one = "sfx_boss_22e";
                        }
                        /* eventos */
                        if (bev & F6_BEV_BOMB_EXPLODED)
                            audio_sfx_at("sfx_explosion", 12,
                                         fwd, side, 100);
                        if (bev & F6_BEV_THREW_BOMBS)
                            one = boss.kind == 503 ? "sfx_boss_222" :
                                  "sfx_boss_236";
                        if (bev & F6_BEV_SLAM) one = "sfx_boss_218";
                        if (bev & F6_BEV_STOLE_COINS)
                            one = "sfx_boss_22c";
                        if (bev & F6_BEV_RETURNED_COINS)
                            one = "sfx_boss_234";
                        if (bev & F6_BEV_IN_WATER)
                            one = "sfx_boss_242";
                        if ((bev & F6_BEV_HIT_COUNTED) &&
                            boss.kind == 507)
                            one = "sfx_boss_216";
                        if (bev & F6_BEV_DEFEATED)
                            one = boss.kind == 504 ? "sfx_boss_23d" :
                                  boss.kind == 507 ? "sfx_boss_217" :
                                  boss.kind == 503 ? "sfx_boss_225" :
                                  boss.kind == 508 ? "sfx_boss_250" :
                                  boss.kind == 509 ? "sfx_boss_22f" :
                                  "sfx_boss_212"; /* donketu/ice */
                        if ((bev & F6_BEV_HIT_KART) &&
                            boss_snd_cooldown == 0 &&
                            !(bev & F6_BEV_SLAM)) {
                            boss_snd_cooldown = 30;
                            if (!one)
                                one = boss.kind == 503 ?
                                          "sfx_boss_224" :
                                      boss.kind == 508 ?
                                          "sfx_boss_251" :
                                      boss.kind == 502 ?
                                          "sfx_boss_23f" :
                                      boss.kind == 501 ?
                                          "sfx_boss_213" :
                                      boss.kind == 504 ?
                                          "sfx_boss_23e" :
                                      boss.kind == 507 ?
                                          "sfx_boss_21a" :
                                          "sfx_boss_229";
                        }
                        /* transicoes de script */
                        if (trans && !one) {
                            switch (boss.kind) {
                            case 504:
                                one = boss.script ==
                                          F6_BSCRIPT_JUMP ?
                                          "sfx_boss_239" :
                                      boss.script ==
                                          F6_BSCRIPT_BOUNCE ?
                                          "sfx_boss_23b" :
                                      boss.script ==
                                          F6_BSCRIPT_THROW_STORED ?
                                          "sfx_boss_23c" :
                                      boss.script ==
                                          F6_BSCRIPT_WAIT ?
                                          "sfx_boss_238" :
                                      boss.script ==
                                          F6_BSCRIPT_WALK ?
                                          "sfx_boss_237" : NULL;
                                break;
                            case 503:
                                one = boss.script ==
                                          F6_BSCRIPT_JUMP ?
                                          "sfx_boss_226" :
                                      boss.script ==
                                          F6_BSCRIPT_WALK ||
                                      boss.script ==
                                          F6_BSCRIPT_FACE_KART ?
                                          "sfx_boss_223" : NULL;
                                break;
                            case 507:
                                one = boss.script ==
                                          F6_BSCRIPT_WALK ?
                                          "sfx_boss_215" : NULL;
                                break;
                            case 508:
                                one = boss.script ==
                                          F6_BSCRIPT_CHASE ?
                                          "sfx_boss_24b" :
                                      boss.script ==
                                          F6_BSCRIPT_WALK ?
                                          (boss.counter >= 2 ?
                                               "sfx_boss_24a" :
                                           boss.counter == 1 ?
                                               "sfx_boss_249" :
                                               "sfx_boss_248") :
                                          NULL;
                                break;
                            case 501: case 502:
                                one = boss.script ==
                                          F6_BSCRIPT_CHASE ?
                                          (boss.kind == 502 ?
                                               "sfx_boss_245" :
                                               "sfx_boss_214") :
                                      boss.script ==
                                          F6_BSCRIPT_WATER_SINK ?
                                          "sfx_boss_244" :
                                      boss.script ==
                                          F6_BSCRIPT_WATER_JUMP ?
                                          "sfx_boss_241" :
                                      boss.script ==
                                          F6_BSCRIPT_WATER_WALK ?
                                          "sfx_boss_242" :
                                      boss.script ==
                                          F6_BSCRIPT_REPEAT_JUMP ||
                                      boss.script ==
                                          F6_BSCRIPT_WALK ?
                                          "sfx_boss_20f" :
                                      boss.script ==
                                          F6_BSCRIPT_LAUNCHED &&
                                          boss.kind == 501 ?
                                          "sfx_boss_211" : NULL;
                                break;
                            case 509:
                                one = boss.script ==
                                          F6_BSCRIPT_FACE_KART ?
                                          "sfx_boss_229" :
                                      boss.script ==
                                          F6_BSCRIPT_HIDDEN ?
                                          "sfx_boss_22d" :
                                      boss.script ==
                                          F6_BSCRIPT_WALK ?
                                          "sfx_boss_22e" :
                                      boss.script ==
                                          F6_BSCRIPT_SHOW_COINS ?
                                          "sfx_boss_230" : NULL;
                                break;
                            }
                        }
                        /* hanachan: periodico 18f do original
                         * (mSoundStepCounter) andando */
                        if (!one && boss.kind == 508 &&
                            boss.script == F6_BSCRIPT_WALK &&
                            boss.frame % 18 == 0 && boss.counter > 0)
                            one = boss.counter >= 2 ?
                                      "sfx_boss_24f" : "sfx_boss_24e";
                        if (one)
                            audio_sfx_at(one, 12, fwd, side, 95);
                        /* loops while-requested */
                        if (boss.kind == 503 &&
                            boss.script == F6_BSCRIPT_GROW)
                            loop_nm = boss.counter >= 1 ?
                                          "sfx_boss_221" :
                                          "sfx_boss_220";
                        else if (boss.kind == 507 &&
                                 boss.script == F6_BSCRIPT_SLAM_MOVE)
                            loop_nm = "sfx_boss_21c";
                        else if (boss.kind == 507 &&
                                 boss.script == F6_BSCRIPT_SLAM_FALL)
                            loop_nm = "sfx_boss_21d";
                        else if (boss.kind == 507 &&
                                 boss.hand_phase == 5)
                            loop_nm = "sfx_boss_219"; /* sideways */
                        else if (boss.kind == 509 &&
                                 boss.script == F6_BSCRIPT_HIDDEN)
                            loop_nm = "sfx_boss_22a";
                        else if (boss.kind == 509 &&
                                 boss.script ==
                                     F6_BSCRIPT_SHOW_COINS)
                            loop_nm = "sfx_boss_22b";
                        else if ((boss.kind == 501 ||
                                  boss.kind == 502) &&
                                 (boss.script == F6_BSCRIPT_JUMP ||
                                  boss.script ==
                                      F6_BSCRIPT_LAUNCHED))
                            loop_nm = "sfx_boss_243";
                        if (loop_nm &&
                            race.items.karts[0].held_count <= 1) {
                            audio_sfx_loop_at(AUDIO_CH_ORBIT,
                                              loop_nm, 1, 12,
                                              fwd, side, 90);
                            boss_snd_loop_on = 1;
                        } else if (boss_snd_loop_on) {
                            audio_sfx_loop(AUDIO_CH_ORBIT,
                                           "sfx_orbit1", 0, 0);
                            boss_snd_loop_on = 0;
                        }
                        boss_snd_prev_script = boss.script;
                    }
                    if (bev & F6_BEV_HIT_COUNTED)
                        mission_event(&mission, 1);
                    if (bev & F6_BEV_STOLE_COINS)
                        mission_pending_boss_transfer(&mission, 10);
                    if (bev & F6_BEV_RETURNED_COINS)
                        mission_pending_count_up_from_boss(&mission, 10);
                    if (bev & F6_BEV_HIT_KART) {
                        float dx = FXF(p->pos[0] - boss.pos[0]);
                        float dz = FXF(p->pos[2] - boss.pos[2]);
                        float d = sqrtf(dx * dx + dz * dz);
                        if (d < 0.01f) { dx = 1.0f; d = 1.0f; }
                        p->pos[0] += FX(dx / d * 1.5f);
                        p->pos[2] += FX(dz / d * 1.5f);
                    }
                }
                for (int h = 0; h < race.items.hit_count; h++)
                    if (race.items.hit_victim[h] == 0) {
                        mission.item_hits_received++;
                        mission_pending_drop_on_kart_hit(&mission);
                    }
                if (p->events & RACE_EV_COLLISION)
                    mission.course_contacts++;
                mission.respawns = race.score_respawns;
                MissionDef def;
                if (mission_def(cfg.cup + 1, cfg.track, &def) == 0) {
                    if (def.objective == MISSION_DRIFT_COUNT)
                        mission.count = mission_drifts;
                    else if (def.objective == MISSION_COLLECT_ITEMS)
                        mission.count = mission_items;
                    else if (def.objective == MISSION_HIT_ENEMIES &&
                             race.shell_hit_kart > 0)
                        mission_event(&mission, 1);
                }
                mission_tick(&mission);
                if (mission.status == MISSION_SUCCESS ||
                    mission.status == MISSION_FAILED)
                    race_finished();
            }
            if (app == ST_RACE && race.player_finished) {
                if (++finish_wait > 240) race_finished();
            }
            if (app != ST_RACE) { /* race_finished trocou p/ menu */
                gsKit_queue_exec(g_gs);
                gsKit_sync_flip(g_gs);
                continue;
            }
        }

        MeshStats stats; memset(&stats, 0, sizeof(stats));
        MeshMat34 ident; mesh_mat_identity(&ident);
        if (rd.mirrored) ident.m[0][0] = -1.0f; /* Mirror geometrico */
        /* Ambiente DS (fase 6): luz 0 de cima, luz 1 = fwd-up da
         * camera (setup original), fog do STAG da pista. */
        MeshEnv env; memset(&env, 0, sizeof(env));
        {
            env.lights_on = 1;
            env.light_dir[0][1] = -1.0f;
            float lx = cam.fwd[0] - cam.up[0];
            float ly = cam.fwd[1] - cam.up[1];
            float lz = cam.fwd[2] - cam.up[2];
            float ll = sqrtf(lx*lx + ly*ly + lz*lz) + 1e-9f;
            env.light_dir[1][0] = lx / ll;
            env.light_dir[1][1] = ly / ll;
            env.light_dir[1][2] = lz / ll;
            for (int li = 0; li < 2; li++)
                env.light_color[li][0] = env.light_color[li][1] =
                    env.light_color[li][2] = 128;
            if (rd.fog_enabled) {
                env.fog_on = 1;
                env.fog_slope = rd.fog_slope;
                env.fog_offset = rd.fog_offset;
                u32 col = rd.fog_color_alpha & 0x7fff;
                env.fog_color[0] = (u8)((col & 31) * 128 / 31);
                env.fog_color[1] = (u8)(((col >> 5) & 31) * 128 / 31);
                env.fog_color[2] = (u8)(((col >> 10) & 31) * 128 / 31);
                env.fog_alpha = (u8)((rd.fog_color_alpha >> 15) & 31);
                for (int i = 0; i < 32; i++) {
                    int v;
                    if (rd.fog_mode == 1)
                        v = (i + 1) * (i + 1) / 8;
                    else if (rd.fog_mode == 2)
                        v = 128 - (32 - (i + 1)) * (32 - (i + 1)) / 8;
                    else
                        v = i * 4; /* mode0 GX (fase 7) */
                    if (v > 127) v = 127;
                    if (v < 0) v = 0;
                    env.fog_table[i] = (u8)v;
                }
            }
            env.fog_force = mesh_fog_force_course(&fog_force_state, 0);
            mesh_set_env(&env);
        }
        /* Animacoes de material da pista (NSBTA/NSBTP assadas). */
        for (int ai = 0; ai < track_scene.mat_anim_count; ai++) {
            int frames = track_scene.mat_anims[ai].frames;
            if (frames > 0)
                scene_set_mat_anim(&track_scene, ai,
                                   (int)(race.frame % (u32)frames));
        }
        scene_draw(&track_scene, g_gs, &ident, &cam, &stats);
        draw_mapobj_shadows(&cam); /* fase 18: antes dos modelos */
        env.fog_force = MESH_FOG_MATERIAL; mesh_set_env(&env);
        for (int ki = 0; ki < STATIC_MAPOBJ_KINDS && ki < 128; ki++)
            if (mapobj_count[ki] > 0)
                scene_draw_mapobj_exact(
                    &track_scene, g_gs, &cam, &stats,
                    static_mapobj[ki].model,
                    &mapobj_pos[mapobj_start[ki] * 3],
                    &mapobj_scale[mapobj_start[ki] * 3],
                    mapobj_count[ki]);
        /* Fase 16 frente B: MapObj animados/especiais. */
        for (int ki = 0; ki < scene_mapobj_anim_kind_count &&
                         ki < 128; ki++)
            if (anim_count[ki] > 0)
                scene_draw_mapobj_kind(
                    &track_scene, g_gs, &cam, &stats,
                    scene_mapobj_anim_kinds[ki].kind,
                    &anim_inst[anim_start[ki]], anim_count[ki],
                    (int)race.frame);
        /* Fase 17: MapObj moveis do estado + pools. */
        draw_state_mapobjs(&cam, &stats);
        env.fog_force = mesh_fog_force_current_kart();
        mesh_set_env(&env);
        for (int i = 0; i < race.active_karts; i++) {
            float dx = FXF(race.karts[i].pos[0]) - cam.pos[0];
            float dz = FXF(race.karts[i].pos[2]) - cam.pos[2];
            if (dx * dx + dz * dz < 300.0f * 300.0f)
                draw_kart_shadow(&cam, &race.karts[i]);
        }
        for (int i = 0; i < race.active_karts; i++) {
            if (!kart_scene_ok[i]) continue;
            RaceKart *k = &race.karts[i];
            float pos[3] = { FXF(k->pos[0]), FXF(k->pos[1]),
                             FXF(k->pos[2]) };
            if (i != 0) {
                float dx = pos[0] - cam.pos[0];
                float dz = pos[2] - cam.pos[2];
                if (dx * dx + dz * dz > 300.0f * 300.0f) continue;
            }
            MeshMat34 km;
            mesh_mat_yaw_pos(&km, FXF(k->yaw), pos);
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++) km.m[r][c] *= KART_SCALE;
            {
                float dx = pos[0] - cam.pos[0];
                float dz = pos[2] - cam.pos[2];
                float dist = sqrtf(dx * dx + dz * dz);
                int use_driver = i == 0 && driver_ok;
                scene_draw_kart_ex(&kart_scenes[i], g_gs, &km, &cam,
                                   &stats, dist, use_driver);
                if (use_driver) {
                    /* Piloto P_* animado (NSBCA): drive = varredura de
                     * direcao (frame do meio neutro, 1 f/frame virando,
                     * 2 no drift, volta ao centro ao soltar); spin ao
                     * girar por impacto; win/lose ao terminar (1o win,
                     * 2o-3o drive, 4o+ lose, como o original). */
                    RaceKart *pk = &race.karts[0];
                    int state = 0;
                    if (pk->spin_timer > 0) state = 1;
                    else if (race.player_finished)
                        state = pk->position == 1 ? 2
                              : pk->position >= 4 ? 3 : 0;
                    if (state != driver_prev_state) {
                        driver_anim_frame = 0;
                        driver_prev_state = state;
                    }
                    const char *aname = state == 1 ? "spin"
                                      : state == 2 ? "win"
                                      : state == 3 ? "lose" : "drive";
                    int ai = scene_find_node_anim(&driver_scene, aname);
                    int frame = 0;
                    if (ai >= 0) {
                        int frames = driver_scene.node_anims[ai].frames;
                        if (state == 0) {
                            float mid = (frames - 1) * 0.5f;
                            float rate = pk->drifting ? 2.0f : 1.0f;
                            if (pad.lx > 0.15f || pad.lx < -0.15f) {
                                /* frame maior = inclina p/ esquerda
                                 * (delta da cabeca -x): virar p/
                                 * esquerda aumenta o offset. */
                                drive_offset += (pad.lx > 0 ? -rate : rate);
                                if (drive_offset > mid) drive_offset = mid;
                                if (drive_offset < -mid) drive_offset = -mid;
                            } else if (drive_offset > 0.0f) {
                                drive_offset -= rate;
                                if (drive_offset < 0.0f) drive_offset = 0.0f;
                            } else if (drive_offset < 0.0f) {
                                drive_offset += rate;
                                if (drive_offset > 0.0f) drive_offset = 0.0f;
                            }
                            frame = (int)(mid + drive_offset + 0.5f);
                        } else {
                            frame = driver_anim_frame % frames;
                            driver_anim_frame++;
                        }
                    }
                    int face = scene_find_mat_anim(&driver_scene, "face");
                    if (face >= 0) {
                        /* piscar + expressao win/lose (aproximacao: o
                         * original troca a face por evento) */
                        int ff = (state >= 2 ||
                                  (race.frame % 200) < 6) ? 1 : 0;
                        scene_set_mat_anim(&driver_scene, face, ff);
                    }
                    scene_draw_node_anim(&driver_scene, g_gs, 0, ai, frame,
                                         &km, &cam, &stats);
                }
            }
        }
        /* Fase 7: objetos/chefes de missao desenhados com os
         * modelos originais (animacao NSBCA em loop quando ha). */
        if (cfg.mode == MENU_MODE_MISSION && mission_world_ok) {
            env.fog_force = MESH_FOG_FORCE_OFF; mesh_set_env(&env);
            for (int i = 0; i < mission_world.count; i++) {
                F6MissionObject *o = &mission_world.objs[i];
                if (o->taken) continue;
                int slot = -1;
                for (int s = 0; s < MISSION_MODEL_SLOTS; s++)
                    if (mission_scene_kind[s] == o->kind) slot = s;
                if (slot < 0) continue;
                float pos[3] = { FXF(o->pos[0]), FXF(o->pos[1]),
                                 FXF(o->pos[2]) };
                float yaw = FXF(o->yaw_deg) * 0.0174533f;
                if (boss_ok && o->kind == boss.kind) {
                    pos[0] = FXF(boss.pos[0]);
                    pos[1] = FXF(boss.pos[1]);
                    pos[2] = FXF(boss.pos[2]);
                    yaw = atan2f((float)boss.dir[0],
                                 (float)boss.dir[1]);
                }
                float dx = pos[0] - cam.pos[0];
                float dz = pos[2] - cam.pos[2];
                if (dx * dx + dz * dz > 320.0f * 320.0f) continue;
                if (o->kind == 104) /* moeda gira */
                    yaw += race.frame * 0.1f;
                MeshMat34 mm;
                mesh_mat_yaw_pos(&mm, yaw, pos);
                float sc = o->scale > 0 ? o->scale / 4096.0f : 1.0f;
                if (boss_ok && o->kind == boss.kind &&
                    boss.scale_fx > 0)
                    sc *= boss.scale_fx / 4096.0f;
                env.alpha_scale = 0.0f;
                if (boss_ok && o->kind == 509)
                    env.alpha_scale =
                        boss.alpha_fx / (31.0f * 4096.0f);
                mesh_set_env(&env);
                if (sc < 0.05f) sc = 0.05f;
                if (sc > 20.0f) sc = 20.0f;
                for (int r = 0; r < 3; r++)
                    for (int c = 0; c < 3; c++) mm.m[r][c] *= sc;
                int ai = (boss_ok && o->kind == boss.kind)
                    ? scene_find_boss_anim(&mission_scenes[slot],
                                           boss.kind, boss.script)
                    : scene_find_node_anim(&mission_scenes[slot],
                                           "anim");
                if (ai >= 0) {
                    int frames =
                        mission_scenes[slot].node_anims[ai].frames;
                    int aframe = frames > 0
                        ? (int)(race.frame % (u32)frames) : 0;
                    if (boss_ok && o->kind == boss.kind &&
                        frames > 0) {
                        if (boss.script != boss_prev_script ||
                            ai != boss_prev_anim) {
                            boss_prev_script = boss.script;
                            boss_prev_anim = ai;
                            boss_anim_frame = 0;
                        }
                        aframe = boss_anim_frame % frames;
                        boss_anim_frame++;
                    }
                    scene_draw_node_anim(&mission_scenes[slot], g_gs,
                        0, ai, aframe, &mm, &cam, &stats);
                } else {
                    scene_draw(&mission_scenes[slot], g_gs, &mm,
                               &cam, &stats);
                }
            }
        }
        /* Fase 9: segmentos da Hanachan, maos do Iwante e bombas
         * arremessadas pelos chefes (estado de f6_boss_update). */
        if (cfg.mode == MENU_MODE_MISSION && mission_world_ok &&
            boss_ok) {
            env.fog_force = MESH_FOG_FORCE_OFF;
            env.alpha_scale = 0.0f; mesh_set_env(&env);
            struct { int kind; float pos[3]; float yaw; } extra[18];
            int n_extra = 0;
            if (boss.kind == 508)
                for (int i = 0; i < 4; i++) {
                    extra[n_extra].kind = 600 + i;
                    for (int j = 0; j < 3; j++)
                        extra[n_extra].pos[j] =
                            FXF(boss.seg_pos[i][j]);
                    extra[n_extra].yaw = atan2f(
                        (float)boss.seg_dir[i][0],
                        (float)boss.seg_dir[i][1]);
                    n_extra++;
                }
            if (boss.kind == 507)
                for (int i = 0; i < 2; i++) {
                    extra[n_extra].kind = 507;
                    for (int j = 0; j < 3; j++)
                        extra[n_extra].pos[j] =
                            FXF(boss.hand_pos[i][j]);
                    extra[n_extra].yaw = atan2f(
                        (float)boss.hand_dir[i][0],
                        (float)boss.hand_dir[i][1]);
                    n_extra++;
                    extra[n_extra].kind = 604; /* sombra */
                    extra[n_extra].pos[0] = FXF(boss.hand_pos[i][0]);
                    extra[n_extra].pos[1] = FXF(boss.home[1]) + 0.1f;
                    extra[n_extra].pos[2] = FXF(boss.hand_pos[i][2]);
                    extra[n_extra].yaw = extra[n_extra - 1].yaw;
                    n_extra++;
                }
            for (int i = 0; i < F6_BOSS_MAX_BOMBS; i++) {
                if (!boss.bombs[i].active) continue;
                extra[n_extra].kind = 605;
                for (int j = 0; j < 3; j++)
                    extra[n_extra].pos[j] =
                        FXF(boss.bombs[i].pos[j]);
                extra[n_extra].yaw = race.frame * 0.2f;
                n_extra++;
            }
            for (int i = 0; i < n_extra; i++) {
                int slot = -1;
                for (int sl = 0; sl < MISSION_MODEL_SLOTS; sl++)
                    if (mission_scene_kind[sl] == extra[i].kind)
                        slot = sl;
                if (slot < 0) continue;
                float dx = extra[i].pos[0] - cam.pos[0];
                float dz = extra[i].pos[2] - cam.pos[2];
                if (dx * dx + dz * dz > 320.0f * 320.0f) continue;
                MeshMat34 mm;
                mesh_mat_yaw_pos(&mm, extra[i].yaw, extra[i].pos);
                int ai = (extra[i].kind >= 600 &&
                          extra[i].kind <= 601)
                    ? scene_find_boss_anim(&mission_scenes[slot],
                                           extra[i].kind,
                                           boss.script)
                    : scene_find_node_anim(
                          &mission_scenes[slot], "anim");
                if (ai >= 0) {
                    int frames =
                        mission_scenes[slot].node_anims[ai].frames;
                    scene_draw_node_anim(&mission_scenes[slot], g_gs,
                        0, ai, frames > 0
                            ? (int)(race.frame % (u32)frames) : 0,
                        &mm, &cam, &stats);
                } else
                    scene_draw(&mission_scenes[slot], g_gs, &mm,
                               &cam, &stats);
            }
        }
        /* Caixas de item originais (fase 15F): modelo box+question
         * do MainRace.carc nas posicoes OBJI 101/201 (rd.itembox),
         * Y +0,75 (InitItemBox: mPos.y += 0xc000 mundo), escala do
         * OBJI, box girando 300f/volta e question 130f/volta
         * (BOX/QUESTION_ROTATION_COUNT), alpha 26/31 e 20/31,
         * fade-in do respawn 128f (some ate 64, fade 64..128).
         * Antes: sprite plano nas posicoes IPOI (rota da IA) com
         * focal errado -- "caixas fora do lugar/sem enquadramento".
         * Sem o asset, sprite de fallback nas posicoes certas. */
        if (app == ST_RACE && race.items_enabled) {
            float box_yaw = race.frame * (6.2831853f / 300.0f);
            float q_yaw = race.frame * (6.2831853f / 130.0f);
            for (int i = 0; i < rd.itembox_count; i++) {
                int timer = i < RACE_MAX_IPOI ? race.ipoi_timer[i] : 0;
                if (timer > 64) continue; /* sumida (original) */
                float fade = timer > 0 ? (64 - timer) / 64.0f : 1.0f;
                float sc = FXF(rd.itembox[i].radius);
                if (sc <= 0.0f) sc = 1.0f;
                float wp[3] = { FXF(rd.itembox[i].pos[0]),
                                FXF(rd.itembox[i].pos[1]) + 0.75f * sc,
                                FXF(rd.itembox[i].pos[2]) };
                /* fase 17: posicao viva (201 anda por path; o
                 * estado ja inclui o +0xc000/+0x10000 do DS) */
                if (rd.itembox_obji) {
                    int oi = rd.itembox_obji[i];
                    if (oi >= 0 && oi < race.mapobj_count) {
                        wp[0] = race.mapobj[oi].pos[0] / 65536.0f;
                        wp[1] = race.mapobj[oi].pos[1] / 65536.0f;
                        wp[2] = race.mapobj[oi].pos[2] / 65536.0f;
                    }
                }
                float dx = wp[0] - cam.pos[0], dy = wp[1] - cam.pos[1];
                float dz = wp[2] - cam.pos[2];
                float cz = dx * cam.fwd[0] + dy * cam.fwd[1] +
                           dz * cam.fwd[2];
                if (cz < 2.0f || cz > 260.0f) continue;
                float cx = dx * cam.right[0] + dy * cam.right[1] +
                           dz * cam.right[2];
                if (cx > cz * 1.3f || cx < -cz * 1.3f) continue;
                if (itembox_ok) {
                    MeshMat34 mm;
                    MeshEnv benv; memset(&benv, 0, sizeof(benv));
                    /* box: yaw + inclinacao (matriz original gira
                     * nos dois eixos; aproximacao documentada) */
                    float cy = cosf(box_yaw), sy2 = sinf(box_yaw);
                    float cp = cosf(box_yaw * 0.5f);
                    float sp = sinf(box_yaw * 0.5f);
                    mm.m[0][0] = cy * sc;        mm.m[0][1] = 0.0f;
                    mm.m[0][2] = sy2 * sc;       mm.m[0][3] = wp[0];
                    mm.m[1][0] = sp * sy2 * sc;  mm.m[1][1] = cp * sc;
                    mm.m[1][2] = -sp * cy * sc;  mm.m[1][3] = wp[1];
                    mm.m[2][0] = -sy2 * cp * sc; mm.m[2][1] = sp * sc;
                    mm.m[2][2] = cy * cp * sc;   mm.m[2][3] = wp[2];
                    benv.alpha_scale = (26.0f / 31.0f) * fade;
                    mesh_set_env(&benv);
                    scene_draw_model(&itembox_scene, g_gs, 0, &mm,
                                     &cam, &stats);
                    mesh_mat_yaw_pos(&mm, q_yaw, wp);
                    for (int r = 0; r < 3; r++)
                        for (int c = 0; c < 3; c++)
                            mm.m[r][c] *= sc;
                    benv.alpha_scale = (20.0f / 31.0f) * fade;
                    mesh_set_env(&benv);
                    scene_draw_model(&itembox_scene, g_gs, 1, &mm,
                                     &cam, &stats);
                    mesh_set_env(NULL);
                } else {
                    float cyv = dx * cam.up[0] + dy * cam.up[1] +
                                dz * cam.up[2];
                    float focal = (cam.height * 0.5f) /
                        tanf(cam.fov_y_deg * 0.5f *
                             3.14159265f / 180.0f);
                    float sx = cam.width * 0.5f + focal * cx / cz;
                    float syv = cam.height * 0.5f - focal * cyv / cz;
                    float sz = focal * 0.47f * sc / cz;
                    if (sz < 2.0f) continue;
                    int iz = (int)(65000.0f / cz);
                    if (iz < 1) iz = 1;
                    if (iz > 65000) iz = 65000;
                    int a = (int)(0x80 * fade);
                    gsKit_prim_sprite(g_gs, sx - sz, syv - sz,
                                      sx + sz, syv + sz, iz,
                                      GS_SETREG_RGBAQ(0x30, 0xB8, 0xFF,
                                                      a, 0));
                }
            }
        }
        mesh_set_env(NULL);

        /* Contagem 3-2-1/GO original (count/start NSBMD+NSBCA+NSBMA+
         * NSBTP assados): ortografico DS (meia-altura 96) emulado com
         * camera perspectiva a 100 unid. Sequencia original: count em
         * -21..179 (padrao 180f, cor 60f em loop), start em 180.
         * race.countdown 180..1 = frames -0..179; GO = countdown 0
         * por 30 frames (start). Sem asset: numero em texto do HUD. */
        if (app == ST_RACE && countdown_ok &&
            (race.countdown > 0 || race.frame < 240)) {
            int seq = 180 - race.countdown; /* 0..180 */
            int go_frame = race.countdown == 0
                ? (int)race.frame - 180 : -1;
            if (race.countdown > 0 || (go_frame >= 0 && go_frame < 30)) {
                MeshCamera ccam; memset(&ccam, 0, sizeof(ccam));
                ccam.fov_y_deg = 87.6f;
                ccam.near_z = 90.0f; ccam.far_z = 110.0f;
                ccam.width = MKDS_SCREEN_W; ccam.height = MKDS_SCREEN_H;
                float eye[3] = {0, 0, 0}, tgt[3] = {0, 0, -1};
                float up[3] = {0, 1, 0};
                mesh_camera_look_at(&ccam, eye, tgt, up);
                MeshMat34 cm; mesh_mat_identity(&cm);
                cm.m[1][3] = 10.0f;  /* trans Y base do original */
                cm.m[2][3] = -100.0f;
                int model_idx = race.countdown > 0 ? 0 : 1;
                const char *nname = race.countdown > 0 ? "count" : "start";
                int ai = scene_find_node_anim(&countdown_scene, nname);
                int frame = race.countdown > 0 ? seq % 60 : go_frame;
                char cname[16];
                snprintf(cname, sizeof(cname), "%s_col", nname);
                int ci2 = scene_find_mat_anim(&countdown_scene, cname);
                if (ci2 >= 0) scene_set_mat_anim(&countdown_scene, ci2, frame);
                if (race.countdown > 0) {
                    int pi = scene_find_mat_anim(&countdown_scene,
                                                 "count_pat");
                    if (pi >= 0)
                        scene_set_mat_anim(&countdown_scene, pi, seq);
                }
                scene_draw_node_anim(&countdown_scene, g_gs, model_idx,
                                     ai, frame, &cm, &ccam, &stats);
            }
        }

        if (app == ST_INTRO) {
            const char *tname = race_kind
                ? menu_battle_names[race_track]
                : menu_track_names[race_track];
            gsKit_fontm_print_scaled(g_gs, g_font, 34, 392, 65300, 1.1f,
                GS_SETREG_RGBAQ(0x00,0x00,0x00,0x80,0), tname);
            gsKit_fontm_print_scaled(g_gs, g_font, 32, 390, 65301, 1.1f,
                GS_SETREG_RGBAQ(0xFF,0xFF,0xFF,0x80,0), tname);
        } else {
            st.frame = race.player_finished
                ? (int)race.player_finish_frame : (int)race.frame;
            st.laps_total = race.laps > 9 ? 0 : race.laps;
            st.lap = p->lap < 1 ? 1
                   : (p->lap > race.laps ? race.laps : p->lap);
            st.position = p->position;
            st.countdown = countdown_ok ? 0 : race.countdown;
            st.finished = race.player_finished;
            st.drifting = p->drifting;
            st.boosting = p->boost_timer > 0;
            st.item = p->item;
            st.item_id = p->item_id;
            st.roulette_running = p->roulette_running;
            st.roulette_upper = p->roulette_upper;
            st.roulette_lower = p->roulette_lower;
            st.roulette_scroll = p->roulette_scroll;
            st.map_pts = map_pts;
            st.map_pt_count = rd.epoi_count;
            st.map_aspect = map_aspect;
            float minx = FXF(rd.bounds_min[0]);
            float maxx = FXF(rd.bounds_max[0]);
            float minz = FXF(rd.bounds_min[2]);
            float maxz = FXF(rd.bounds_max[2]);
            for (int i = 0; i < RACE_KARTS; i++) {
                st.kart_x[i] = (FXF(race.karts[i].pos[0]) - minx) /
                               (maxx - minx);
                st.kart_y[i] = (FXF(race.karts[i].pos[2]) - minz) /
                               (maxz - minz);
            }
            st.extra[0] = 0;
            if (cfg.mode == MENU_MODE_BATTLE)
                battle_hud_text(&battle, 0, st.extra, sizeof(st.extra));
            else if (cfg.mode == MENU_MODE_MISSION)
                snprintf(st.extra, sizeof(st.extra), "MISSAO %d/%d",
                         mission.count, mission.def.target);
            else if (cfg.mode == MENU_MODE_GRAND_PRIX && gp_active)
                snprintf(st.extra, sizeof(st.extra), "%s  pista %d/4",
                         menu_cup_names[cfg.cup], gp.race_index + 1);
            /* diagnostico limpo na corrida: so erro final */
            snprintf(st.status, sizeof(st.status), "%s",
                     audio_diag_for_race());
            hud_draw(g_gs, g_font, &st);
        }
        gsKit_queue_exec(g_gs);
        gsKit_sync_flip(g_gs);
    }
    return 0;
}
