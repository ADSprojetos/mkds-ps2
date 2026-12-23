/* MKDS-PS2 fase 4 - jogo offline com menus/modos (sem assets no ELF).
 * Fluxo: titulo -> menu principal -> modo (GP/TT/VS/Battle/Mission)
 * -> cilindrada -> personagem -> kart -> copa/pista -> intro flyover
 * -> corrida -> resultados/podio -> proxima pista (GP) ou menu.
 * Assets externos gerados da ROM europeia do usuario:
 * tracks/t00-t31 (corrida), tracks/b00-b05 (batalha), karts/k00-k38,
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
#include <timer.h>

#include "mkds_ps2.h"
#include "mesh.h"
#include "scene.h"
#include "race.h"
#include "audio.h"
#include "menu.h"
#include "kart_map.h"
#include "minimap.h" /* front 15: two vistas no SELECT */
#include "modes.h"
#include "items.h"
#include "fase6.h"
#include "mkds_font.h"
#include "asset_stream.h"
#include "perf.h"
#include "mem_blocks.h"
#include "diag_overlay.h"
#include "pause_menu.h"
#include "pad_map.h" /* front 26: mapeamento of the race */
#include "drift_fx.h"
#include "lakitu.h" /* front 18 */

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
     * se um falhar, pad/save falham depois nomeados por etapa.
     * Fase 21: sem printf (RPC) -- so as cargas, tela azul antes. */
    SifLoadModule("rom0:SIO2MAN", 0, NULL);
    SifLoadModule("rom0:PADMAN", 0, NULL);
    SifLoadModule("rom0:MCMAN", 0, NULL);
    SifLoadModule("rom0:MCSERV", 0, NULL);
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
    /* Equacao normal of alpha (fix do "ghost", phase 2.1). */
    gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 1, 0, 1, 0), 0);
    gsKit_set_clamp(gs, GS_CMODE_REPEAT);
    return gs;
}

static GSGLOBAL *g_gs;
static GSFONTM *g_font;

/* ---- Frame pacing 30 FPS + diagnostico (fps30) ----
 * Logica fixa 60 Hz (race_step=1/60, timers em frames: race.h),
 * render a cada 2 VSyncs (~29,97 FPS NTSC). O loop principal
 * continua 1 iteracao = 1 tick de logica; no tick impar o
 * desenho e' pulado e present_frame(0) espera o VSync sem flip,
 * entao input/audio/streaming fatiado/debounce seguem a 60 Hz
 * em tempo real e a fisica nao muda. Tempos medidos com
 * GetTimerSystemTime (bus clock 147,456 MHz, timer.h do ps2sdk;
 * o CRT do ps2sdk inicializa o sistema de timer). */
static PerfStats g_perf;
static u64 g_tick_start_clocks, g_last_present_clocks;
static u64 g_draw_begin_clocks;
static unsigned g_prev_tick_work_us;

static unsigned clocks_to_us(u64 clocks)
{
    return (unsigned)(clocks * 1000u / 147456u);
}

/* Espera o proximo VSync sem flip (gsKit_vsync_wait). Nao
 * bloqueia DMA nem o IOP/audio (so o EE aguarda o feixe). */
static void wait_vsync_gs(void)
{
    /* API oficial do gsKit (gsCore.h): same mecanismo do
     * gsKit_sync_flip, without flip. */
    gsKit_vsync_wait();
}

/* Marca o start do drawing do tick (p/ separar upd x ren). */
static void perf_draw_begin(void)
{
    g_draw_begin_clocks = GetTimerSystemTime();
}

/* Fecha o tick: render=1 desenha (queue+flip sincronizado no
 * VSync) e registra o frame; render=0 so espera o VSync (o
 * clear enfileirado no topo do loop executa no proximo render,
 * junto do desenho). */
static void present_frame(int render)
{
    u64 now = GetTimerSystemTime();
    unsigned work_us = clocks_to_us(now - g_tick_start_clocks);
    if (!render) {
        g_prev_tick_work_us = work_us;
        wait_vsync_gs();
        return;
    }
    unsigned render_us = g_draw_begin_clocks
        ? clocks_to_us(now - g_draw_begin_clocks) : 0;
    unsigned update_us = g_prev_tick_work_us +
        (work_us > render_us ? work_us - render_us : 0);
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);
    u64 after = GetTimerSystemTime();
    unsigned frame_us = g_last_present_clocks
        ? clocks_to_us(after - g_last_present_clocks) : 0;
    g_last_present_clocks = after;
    perf_present(&g_perf, frame_us, update_us, render_us);
    g_prev_tick_work_us = 0;
    g_draw_begin_clocks = 0;
}

/* Line FPS/frame-time + VRAM p/ o diag (menu e race). */
static void perf_overlay_line(char *out, int cap)
{
    char perf[96];
    perf_diag_line(&g_perf, perf, sizeof(perf));
    snprintf(out, (size_t)cap, "%s vram%uK", perf,
             (unsigned)(g_gs->CurrentPointer / 1024u));
}

/* Frente 11 (2026-12-22, "remove those text screens"): todo
 * texto tecnico (overlay FPS/RAM/VRAM/CPU, linhas de diag do
 * titulo/menu/selecao/corrida, marcadores E<n>/R<n>, etapa e
 * detalhe dos loadings) fica atras de L3+R3, DESLIGADO por
 * padrao. HUD do jogo, textos de menu/resultados, spinner +
 * "LOADING" e telas de erro acionaveis ficam sempre.
 * O toggle e' atualizado no loop principal (menu/corrida);
 * durante loading bloqueante vale o estado ja escolhido. */
static DiagToggle g_diag; /* zero = off */
static int diag_on(void) { return diag_toggle_on(&g_diag); }
/* Erro que o jogador precisa ler (asset faltando): etapa/
 * detalhe do spinner aparecem mesmo com diagnostico desligado. */
static int g_spinner_force_text;

/* Overlay de diagnostico: FPS + RAM + VRAM + CPU em 2 linhas
 * pequenas no topo-centro. Custo ~zero quando ligado: strings
 * refeitas a cada 8 frames renderizados, 1 sprite + 2 textos
 * com a fonte ja residente, nenhum upload, nenhuma leitura. */
static void diag_overlay_draw(float y)
{
    if (!diag_on()) return;
    static char l1[64], l2[64];
    static unsigned last_presents;
    if (!l1[0] || g_perf.presents - last_presents >= 8) {
        AsStats s;
        as_stats(&s);
        DiagMetrics m;
        m.fps_x10 = perf_fps_avg_x10(&g_perf);
        m.ram_bytes = s.resident_bytes;
        m.vram_bytes = (unsigned)g_gs->CurrentPointer;
        m.update_us = g_perf.update_us_avg;
        m.render_us = g_perf.render_us_avg;
        m.frame_us = perf_frame_avg_us(&g_perf);
        diag_overlay_lines(&m, l1, sizeof(l1), l2, sizeof(l2));
        last_presents = g_perf.presents;
    }
    gsKit_prim_sprite(g_gs, 188, y, 452, y + 34, 65318,
                      GS_SETREG_RGBAQ(0x08, 0x08, 0x10, 0x60, 0));
    g_font->Align = GSKIT_FALIGN_CENTER;
    gsKit_fontm_print_scaled(g_gs, g_font, 320, y + 2, 65319,
                             0.42f,
                             GS_SETREG_RGBAQ(0xB8, 0xE8, 0xB8,
                                             0x80, 0), l1);
    gsKit_fontm_print_scaled(g_gs, g_font, 320, y + 17, 65319,
                             0.42f,
                             GS_SETREG_RGBAQ(0xA8, 0xD8, 0xFF,
                                             0x80, 0), l2);
    g_font->Align = GSKIT_FALIGN_LEFT;
}
/* Pausa da corrida (frente 11): START abre o menu de pausa e
 * congela logica/camera/audio de eventos; ver pause_menu.h.
 * Som na pausa: o audsrv nao tem pause por voz ADPCM --
 * audio_music_stop e' volume 0 (a voz segue tocando muda) e
 * audio_music_start recomeca a musica do inicio, entao mexer
 * na musica faria ela reiniciar ao retomar. Musica e loops de
 * item (estrela/blooper/casco/orbita) seguem tocando, como na
 * pausa do original; so motor e drift_ready calam, porque os
 * dois sao reemitidos a cada tick e voltam sozinhos ao
 * retomar (caminho ja provado, sem comando de audio novo). */
static PauseMenu g_pause; /* zero = closed */
static float g_pause_prev_ly; /* edge do analog no menu */

/* Painel de pausa sobre a corrida congelada (render segue
 * desenhando a cena parada; so a logica congela). */
static void pause_menu_draw(void)
{
    if (!g_pause.open) return;
    gsKit_prim_sprite(g_gs, 0, 0, MKDS_SCREEN_W, MKDS_SCREEN_H,
                      65330, GS_SETREG_RGBAQ(0x08, 0x08, 0x18,
                                             0x48, 0));
    gsKit_prim_sprite(g_gs, 190, 138, 450, 332, 65331,
                      GS_SETREG_RGBAQ(0x10, 0x28, 0x70, 0x78, 0));
    gsKit_prim_sprite(g_gs, 190, 138, 450, 142, 65332,
                      GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0));
    gsKit_prim_sprite(g_gs, 190, 328, 450, 332, 65332,
                      GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0));
    g_font->Align = GSKIT_FALIGN_CENTER;
    gsKit_fontm_print_scaled(g_gs, g_font, 320, 152, 65332, 1.1f,
                             GS_SETREG_RGBAQ(0xFF, 0xE8, 0x60,
                                             0x80, 0), "PAUSE");
    for (int i = 0; i < PAUSE_CHOICE_COUNT; i++) {
        float y = 196.0f + (float)i * 38.0f;
        if (i == g_pause.cursor)
            gsKit_prim_sprite(g_gs, 206, y - 4, 434, y + 28, 65331,
                              GS_SETREG_RGBAQ(0xFF, 0xC8, 0x20,
                                              0x80, 0));
        gsKit_fontm_print_scaled(g_gs, g_font, 320, y, 65332,
            0.85f,
            i == g_pause.cursor
                ? GS_SETREG_RGBAQ(0x20, 0x20, 0x60, 0x80, 0)
                : GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
            pause_menu_label(i));
    }
    gsKit_fontm_print_scaled(g_gs, g_font, 320, 306, 65332, 0.5f,
                             GS_SETREG_RGBAQ(0xB8, 0xE8, 0xB8,
                                             0x80, 0),
                             "Circle confirm   START continue");
    g_font->Align = GSKIT_FALIGN_LEFT;
}
static void loading_spinner_present(const char *etapa,
                                    const char *detail, int frame);
static void boot_present_n(GSGLOBAL *gs, GSFONTM *font,
                           const char *etapa, int flips)
{
    /* fps30: toda etapa do boot mostra o spinner girando (antes
     * era texto estatico e o spinner so existia no loading de
     * musica/selecao -- e invisivel pelo z, ver abaixo). */
    (void)gs; (void)font;
    for (int i = 0; i < flips; i++)
        loading_spinner_present(etapa, NULL, i);
}

static void boot_present(GSGLOBAL *gs, GSFONTM *font, const char *etapa)
{
    boot_present_n(gs, font, etapa, 2);
}

/* Tela de carregamento bloqueante (pedido do ADRIANO 2026-12-22):
 * fundo xadrez + animacao girando (12 pontos, primitivas, sem
 * asset novo) + etapa + detalhe (progresso/diag). Um flip por
 * chamada: quem chama avanca as cargas fatiadas entre flips, entao
 * a animacao girando prova que nao travou. */
static int g_spinner_frame; /* advances a each present of loading */
/* Blocos de memoria: durante a portinha (menu liberado) o
 * spinner NAO pode chamar hud_draw_boot -> menu_draw_loading_bg
 * -> ui_get(UI_MENU), que reiniciaria a leitura fatiada do
 * bundle do menu no meio da carga da corrida. Fundo solido +
 * etapa em texto, como o marcador R da correcao2. */
static int g_spinner_solid;
static void loading_spinner_present(const char *etapa,
                                    const char *detail, int frame)
{
    /* CORRECAO fps30 (relato: nenhuma animacao antes do titulo):
     * o spinner era desenhado com z=10, mas o fundo xadrez do
     * hud_draw_boot usa z=65190 (Z_HUD-10) -- a animacao ficava
     * ATRAS do fundo, invisivel, no boot e nas transicoes de
     * selecao. Agora z=65320+, acima de fundo/HUD. O angulo usa
     * contador global que avanca a cada present, entao gira em
     * qualquer tela de carga que faca flip por frame/fatia. */
    (void)frame;
    int fr = g_spinner_frame++;
    /* Frente 11: etapa/detalhe so com diagnostico (L3+R3) ou
     * erro forcado; o resto e' spinner + "LOADING". */
    int show_text = diag_on() || g_spinner_force_text;
    gsKit_clear(g_gs, GS_SETREG_RGBAQ(66, 90, 140, 0x80, 0x00));
    if (g_spinner_solid) {
        if (show_text && etapa && etapa[0]) {
            g_font->Align = GSKIT_FALIGN_CENTER;
            gsKit_fontm_print_scaled(g_gs, g_font, 320, 404, 65321,
                0.42f, GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
                etapa);
            g_font->Align = GSKIT_FALIGN_LEFT;
        }
    } else {
        hud_draw_boot(g_gs, g_font, show_text ? etapa : "");
    }
    for (int i = 0; i < 12; i++) {
        float ang = (float)i * 0.5235988f + (float)fr * 0.18f;
        float x = 320.0f + cosf(ang) * 40.0f;
        float y = 200.0f + sinf(ang) * 40.0f;
        int hot = i == (fr / 4) % 12;
        u64 c = hot ? GS_SETREG_RGBAQ(0xFF, 0xC8, 0x20, 0x80, 0)
                    : GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x50, 0);
        float r = hot ? 8.0f : 5.5f;
        gsKit_prim_sprite(g_gs, x - r, y - r, x + r, y + r, 65320, c);
    }
    g_font->Align = GSKIT_FALIGN_CENTER;
    gsKit_fontm_print_scaled(g_gs, g_font, 320, 262, 65321, 1.1f,
                             GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
                             "LOADING");
    if (show_text && detail && detail[0])
        gsKit_fontm_print_scaled(g_gs, g_font, 320, 372, 65321, 0.44f,
                                 GS_SETREG_RGBAQ(0xB8, 0xE8, 0xB8, 0x80, 0),
                                 detail);
    g_font->Align = GSKIT_FALIGN_LEFT;
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);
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

/* ---------- state global of the integracao ---------- */
static void *track_buf, *race_buf, *audio_buf, *manifest_buf;
static void *kart_bufs[RACE_KARTS];
static Scene track_scene, kart_scenes[RACE_KARTS];
static int kart_scene_ok[RACE_KARTS];
/* Phase 6 stage A: driver animado P_* do player + countdown original. */
#define DRIVER_BUF_SIZE (256 * 1024)
#define COUNTDOWN_BUF_SIZE (64 * 1024)
/* Frente 18: Lakitu/Jugem (lakitu.mk2m 27,6 KB; VRAM tex
 * ~25,3 KiB). Buffer de 48 KB no bloco da corrida. */
#define LAKITU_BUF_SIZE (48 * 1024)
static Scene driver_scene, countdown_scene, lakitu_scene;
static void *driver_buf, *countdown_buf, *lakitu_buf;
static int driver_ok = 0, countdown_ok = 0, lakitu_ok = 0;
static Lakitu g_lakitu;          /* maquina of states (lakitu.c) */
static int g_swing_prev[RACE_KARTS]; /* burst of smoke no swing */
/* Fase 15F: caixa de item original (box+question do MainRace.carc,
 * ja convertido p/ missoes como model_itembox.mk2m). */
static Scene itembox_scene;
static void *itembox_buf;
static int itembox_ok = 0;
/* Frente 16: modelos de item do original (items.mk2m, bundle unico
 * do MainRace.carc: it_* + koura_w 3D + box/question). Medido:
 * 17 modelos, 86 tris, 17 texturas PSMT4 exatas (DS fmt3, 16
 * cores), VRAM alocada 15.104 B com alinhamento; pulando o
 * model_itembox duplicado, liquido +13.312 B (13,0 KiB) no bloco
 * da corrida -- pior pista ~94,0% -> ~94,3%, folga ~232 KiB.
 * Sem o asset, tudo cai no billboard de icone anterior. */
static Scene items_scene;
static void *items_buf;
static int items_ok = 0;
/* Frente 42: real Bullet Bill (bullet.mk2m = KillerItem from
 * KartModelMainA.carc, 3D mesh 94 tris + 200f NSBCA sway,
 * texture 128x64 clean-upscale 2x -> 256x128 PSMT8, VRAM
 * 40,960 B). Before, the effect only scaled kart+driver 1.4x.
 * With the asset, the model replaces kart+driver (player and
 * bots) during bullet_timer; without it (old package), the
 * previous path is untouched. it_killer in items.mk2m stays
 * just the icon quad. */
#define BULLET_BUF_SIZE (64 * 1024) /* file is 50,480 B */
static Scene bullet_scene;
static void *bullet_buf;
static int bullet_ok = 0;
static int bullet_anim_idx = -1, bullet_anim_frames = 0;
static int g_bullet_drawn = 0; /* diag: bullets drawn/frame */
enum {
    ITM_KOURA_G, ITM_KOURA_R, ITM_BANANA, ITM_F_BOX, ITM_KINOKO,
    ITM_KINOKO_P, ITM_BOMB, ITM_BOMB_B, ITM_KOURA_W_3D, ITM_KOURA_W,
    ITM_STAR, ITM_THUNDER, ITM_GESSO, ITM_TERESA, ITM_KILLER,
    ITM_BOX, ITM_QUESTION, ITM_COUNT
};
static const char *const items_model_names[ITM_COUNT] = {
    "it_koura_g", "it_koura_r", "it_banana", "it_f_box", "it_kinoko",
    "it_kinoko_p", "it_bomb", "it_bomb_b", "koura_w", "it_koura_w",
    "it_star", "it_thunder", "it_gesso", "it_teresa", "it_killer",
    "box", "question"
};
static int items_model_idx[ITM_COUNT];
static int g_item3d_drawn = 0; /* diag: items desenhados c/ model */
static int g_box_drawn = 0; /* diag items: desenhadas no frame */
static int g_obj_drawn = 0; /* diag: objects do world desenhados */
/* Efeitos bullet/raio (frente 3): estouro de entrada/saida do
 * Bullet e raios sobre as vitimas, sem asset novo (sprite
 * projetado). Timers em frames de logica; desenho no render. */
static int g_bullet_fx_timer = 0;   /* frames remaining do pop */
static float g_bullet_fx_pos[3];
static int g_thunder_fx_timer = 0;
static unsigned g_thunder_victims = 0; /* mask of karts */
static int g_bullet_was[RACE_KARTS];
static int g_obj_active = 0; /* diag correcao2: objects ativos */

/* Objetos de item no mundo. Frente 1: billboard com o icone da
 * roleta (zero VRAM). Frente 16: modelo/textura REAIS do original
 * (items.mk2m) desenhados no mundo 3D -- ver draw_item_model_3d
 * abaixo; o billboard de icone vira fallback (asset ausente ou
 * objeto alem do LOD). So render: nao toca fisica. */
static int draw_item_sprite(const MeshCamera *cam, const float wp[3],
                            float radius, int item_id, u64 color,
                            int flash_red)
{
    float dx = wp[0] - cam->pos[0], dy = wp[1] - cam->pos[1];
    float dz = wp[2] - cam->pos[2];
    float cz = dx * cam->fwd[0] + dy * cam->fwd[1] + dz * cam->fwd[2];
    float cx, cyv, sx, syv, sz, szx;
    int iz;
    if (cz < 1.5f || cz > 260.0f) return 0;
    cx = dx * cam->right[0] + dy * cam->right[1] + dz * cam->right[2];
    if (cx > cz * 1.3f || cx < -cz * 1.3f) return 0;
    cyv = dx * cam->up[0] + dy * cam->up[1] + dz * cam->up[2];
    sx = cam->width * 0.5f + mesh_focal_x(cam) * cx / cz;
    syv = cam->height * 0.5f - mesh_focal_y(cam) * cyv / cz;
    sz = mesh_focal_y(cam) * radius / cz;
    if (sz < 2.5f) sz = 2.5f;       /* visible of far */
    if (sz > 90.0f) sz = 90.0f;
    szx = sz * mesh_focal_x(cam) / mesh_focal_y(cam);
    /* Correcao2: vies de z p/ a borda perto do sprite (cz -
     * raio): sem ele a metade de baixo perdia o z-test p/ a
     * pista mais perto da camera e o item ficava pela metade/
     * sumia. Teto 64900 nao fura HUD nem geometria realmente
     * a frente. */
    {
        float czb = cz - radius;
        if (czb < 1.0f) czb = 1.0f;
        iz = (int)(65000.0f / czb);
    }
    if (iz < 1) iz = 1;
    if (iz > 64900) iz = 64900;
    if (hud_draw_item_icon(g_gs, item_id, sx, syv, szx, sz, iz)) {
        /* Bob-omb piscando no fuse final: veu vermelho
         * translucido sobre o icone (flash original comeca no
         * frame 210 do fuse de 300). */
        if (flash_red)
            gsKit_prim_sprite(g_gs, sx - szx, syv - sz,
                              sx + szx, syv + sz, iz + 1,
                              GS_SETREG_RGBAQ(0xFF, 0x30, 0x20,
                                              0x38, 0));
        return 1;
    }
    /* Fallback without hud.mk2u: square colorido with contorno. */
    gsKit_prim_sprite(g_gs, sx - szx - 1.0f, syv - sz - 1.0f,
                      sx + szx + 1.0f, syv + sz + 1.0f, iz,
                      GS_SETREG_RGBAQ(0x08, 0x08, 0x08, 0x70, 0));
    gsKit_prim_sprite(g_gs, sx - szx, syv - sz, sx + szx, syv + sz,
                      iz + 1 > 65000 ? 65000 : iz + 1, color);
    return 1;
}

/* Kind do object no world -> icon ITEM_* of the roleta. */
static int item_object_icon(int kind)
{
    switch (kind) {
    case OBJ_BANANA:      return ITEM_BANANA;
    case OBJ_FAKE_BOX:    return ITEM_FAKE_BOX;
    case OBJ_GREEN_SHELL: return ITEM_GREEN_SHELL;
    case OBJ_RED_SHELL:   return ITEM_RED_SHELL;
    case OBJ_SPINY_SHELL: return ITEM_SPINY_SHELL;
    case OBJ_BOBOMB:      return ITEM_BOBOMB;
    case OBJ_BLOOPER:     return ITEM_BLOOPER;
    case OBJ_BOO:         return ITEM_BOO;
    default:              return ITEM_MUSHROOM;
    }
}

/* Item na mao -> icone unitario (triplo orbitando/segurado atras
 * mostra 1 casco/banana por posicao, nao o icone x3). Os demais
 * (cogumelo/estrela/raio/tinta...) tem icone proprio na roleta e
 * passam direto se um dia forem desenhados na mao. */
static int held_item_icon(int held)
{
    switch (held) {
    case ITEM_GREEN_SHELL3: return ITEM_GREEN_SHELL;
    case ITEM_RED_SHELL3:   return ITEM_RED_SHELL;
    case ITEM_BANANA3:      return ITEM_BANANA;
    case ITEM_MUSHROOM3:    return ITEM_MUSHROOM;
    default:                return held;
    }
}

static u64 item_object_color(int kind, int life, unsigned frame)
{
    switch (kind) {
    case OBJ_BANANA:
        return GS_SETREG_RGBAQ(0xFF, 0xD0, 0x20, 0x80, 0);
    case OBJ_FAKE_BOX: /* fallback without model: blue of the box */
        return GS_SETREG_RGBAQ(0x30, 0xB8, 0xFF, 0x80, 0);
    case OBJ_GREEN_SHELL:
        return GS_SETREG_RGBAQ(0x20, 0xC0, 0x40, 0x80, 0);
    case OBJ_RED_SHELL:
        return GS_SETREG_RGBAQ(0xE0, 0x30, 0x28, 0x80, 0);
    case OBJ_SPINY_SHELL:
        return GS_SETREG_RGBAQ(0x28, 0x50, 0xE0, 0x80, 0);
    case OBJ_BOBOMB:
        /* pisca nos ultimos 90f (flash comeca no frame 210 do
         * fuse de 300, ITEM_BOMB_FLASH_START_FRAMES 0xd2) */
        if (life < 90 && ((frame / 6) & 1))
            return GS_SETREG_RGBAQ(0xFF, 0x40, 0x30, 0x80, 0);
        return GS_SETREG_RGBAQ(0x18, 0x18, 0x20, 0x80, 0);
    default:
        return GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0);
    }
}

static u64 held_item_color(int held)
{
    switch (held) {
    case ITEM_BANANA: case ITEM_BANANA3:
        return GS_SETREG_RGBAQ(0xFF, 0xD0, 0x20, 0x80, 0);
    case ITEM_FAKE_BOX:
        return GS_SETREG_RGBAQ(0x30, 0xB8, 0xFF, 0x80, 0);
    case ITEM_GREEN_SHELL: case ITEM_GREEN_SHELL3:
        return GS_SETREG_RGBAQ(0x20, 0xC0, 0x40, 0x80, 0);
    case ITEM_RED_SHELL: case ITEM_RED_SHELL3:
        return GS_SETREG_RGBAQ(0xE0, 0x30, 0x28, 0x80, 0);
    case ITEM_BOBOMB:
        return GS_SETREG_RGBAQ(0x18, 0x18, 0x20, 0x80, 0);
    default:
        return GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0);
    }
}

/* ---- Frente 16: desenho dos itens com o modelo do original ----
 * Fato medido na ROM (MainRace.carc): os it_* do DS sao quads
 * billboard (SBC BB, 2 tris, 0,5x0,5, textura pintada 32x32) --
 * nao existe geometria 3D de casco verde/vermelho, banana, bomba,
 * cogumelo, estrela, raio, blooper, boo ou fake box no original;
 * o visual "3D" deles e' a pintura. Geometria de verdade so:
 * koura_w (casco azul, 44 tris), box (12 tris) e question (quad).
 * Inventar malha p/ os outros deformaria a textura original, entao
 * aqui o quad real entra pelo pipeline 3D (profundidade por
 * vertice, perspectiva, sombra blob, tamanho de mundo constante --
 * sem o clamp de tela e o vies de z do sprite, que achatavam o
 * item em "little block"), orientado como o BB do DS (eixos da
 * camera), e o azul usa a malha 3D girando. LOD: alem de 160
 * unid. o modelo tem <3 px; volta o sprite de icone com tamanho
 * minimo (mais legivel de longe, 1 quad). */
static int item_object_model(int kind)
{
    switch (kind) {
    case OBJ_BANANA:      return ITM_BANANA;
    case OBJ_FAKE_BOX:    return ITM_F_BOX;
    case OBJ_GREEN_SHELL: return ITM_KOURA_G;
    case OBJ_RED_SHELL:   return ITM_KOURA_R;
    case OBJ_SPINY_SHELL: return ITM_KOURA_W_3D;
    case OBJ_BOBOMB:      return ITM_BOMB;
    case OBJ_BLOOPER:     return ITM_GESSO;
    case OBJ_BOO:         return ITM_TERESA;
    default:              return -1;
    }
}

/* Item na mao -> modelo unitario (triplo/segurado atras). Cogumelo,
 * dourado, estrela, raio e bullet tem modelo proprio p/ quando
 * forem desenhados na mao; hoje so arremessaveis aparecem atras/
 * orbitando, como no original. */
static int held_item_model(int held)
{
    switch (held) {
    case ITEM_GREEN_SHELL: case ITEM_GREEN_SHELL3: return ITM_KOURA_G;
    case ITEM_RED_SHELL: case ITEM_RED_SHELL3:     return ITM_KOURA_R;
    case ITEM_BANANA: case ITEM_BANANA3:           return ITM_BANANA;
    case ITEM_FAKE_BOX:                            return ITM_F_BOX;
    case ITEM_MUSHROOM: case ITEM_MUSHROOM3:       return ITM_KINOKO;
    case ITEM_GOLD_MUSHROOM:                       return ITM_KINOKO_P;
    case ITEM_BOBOMB:                              return ITM_BOMB;
    case ITEM_SPINY_SHELL:                         return ITM_KOURA_W;
    case ITEM_STAR:                                return ITM_STAR;
    case ITEM_LIGHTNING:                           return ITM_THUNDER;
    case ITEM_BLOOPER:                             return ITM_GESSO;
    case ITEM_BOO:                                 return ITM_TERESA;
    case ITEM_BULLET_BILL:                         return ITM_KILLER;
    default:                                       return -1;
    }
}

/* Desenha 1 modelo de item no mundo. slot = ITM_*; wp = centro;
 * diameter = largura desejada em unid. de modelo; yaw so p/ a
 * malha 3D do azul (quad usa os eixos da camera, BB do DS).
 * Retorna 1 se desenhou (0 = chamador usa o fallback sprite). */
static int draw_item_model_3d(const MeshCamera *cam, MeshStats *stats,
                              int slot, const float wp[3],
                              float diameter, float yaw)
{
    MeshMat34 mm;
    float dx, dy, dz, cz, cx, s;
    int idx;
    if (!items_ok || slot < 0 || slot >= ITM_COUNT) return 0;
    idx = items_model_idx[slot];
    if (idx < 0 || idx >= items_scene.model_count) return 0;
    dx = wp[0] - cam->pos[0]; dy = wp[1] - cam->pos[1];
    dz = wp[2] - cam->pos[2];
    cz = dx * cam->fwd[0] + dy * cam->fwd[1] + dz * cam->fwd[2];
    if (cz < 1.2f || cz > 160.0f) return 0; /* LOD: sprite alem */
    cx = dx * cam->right[0] + dy * cam->right[1] + dz * cam->right[2];
    if (cx > cz * 1.3f || cx < -cz * 1.3f) return 0;
    if (slot == ITM_KOURA_W_3D) {
        /* Malha real: largura 0,592 unid. no modelo; gira em Y
         * (o azul voa girando) com leve inclinacao p/ frente. */
        float cy = cosf(yaw), sy = sinf(yaw);
        float cp = cosf(0.35f), sp = sinf(0.35f);
        s = diameter / 0.592f;
        mm.m[0][0] = cy * s;       mm.m[0][1] = 0.0f;
        mm.m[0][2] = sy * s;       mm.m[0][3] = wp[0];
        mm.m[1][0] = sp * sy * s;  mm.m[1][1] = cp * s;
        mm.m[1][2] = -sp * cy * s; mm.m[1][3] = wp[1];
        mm.m[2][0] = -sy * cp * s; mm.m[2][1] = sp * s;
        mm.m[2][2] = cy * cp * s;  mm.m[2][3] = wp[2];
    } else {
        /* Quad BB original (0,5x0,5): axes = camera. */
        s = diameter * 2.0f;
        for (int r = 0; r < 3; r++) {
            mm.m[r][0] = cam->right[r] * s;
            mm.m[r][1] = cam->up[r] * s;
            mm.m[r][2] = -cam->fwd[r] * s;
            mm.m[r][3] = wp[r];
        }
    }
    scene_draw_model(&items_scene, g_gs, idx, &mm, cam, stats);
    g_item3d_drawn++;
    return 1;
}

static float drive_offset = 0.0f;   /* frame of the pose of direction (drive) */
static int driver_anim_frame = 0;   /* spin/win/lose */
static int driver_prev_state = 0;   /* 0 drive, 1 spin, 2 win, 3 lose */
static int driver_celebrate_until = 0; /* frente 29: race.frame ate
    quando o piloto comemora (win 1x) o hit que acertou, como o
    StartKartCharacterAnimationOnce(owner,2,0) do original */
/* character do menu -> index no conversor (drivers/dNN) */
static const int char_driver_index[12] =
    { 0, 7, 4, 6, 2, 1, 5, 3, 9, 8, 10, 11 };
static RaceData rd;
static Race race;
static MkdsSave save;
static MenuState menu;
static int have_assets = 0;      /* track+kart+race basicos found */
static int audio_started = 0, audio_beeped = 0, want_music = 0;
static char cur_audio_name[64] = "";
/* Phase 6B: voices of the 8 corredores (audio/voiceNN.mk2a by set). */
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
static int flyover_active = 0;    /* resident e' flyover, track pending */
static int flyover_missing_seq[16]; /* SEQ of flyover absent (cache) */
/* Volta final: jingle SEQ62 embutido (sfx_final_lap) + musica da
 * pista reiniciada a 117% (tempo 0x12c do original). Timer em
 * frames do jingle (3,21 s = 193 frames a 60 Hz); 0 = sem jingle.
 * Sem a amostra (assets antigos) nada muda: musica segue. */
#define FINAL_LAP_JINGLE_FRAMES 193
static int final_lap_timer = 0, final_lap_done = 0;
static int final_lap_fast = 0; /* jingle tocou: track a 117% */
static char menu_diag_buf[160];
static int g_loading_screen = 0; /* 1 = callback can redesenhar */
static char g_loading_label[64] = "loading...";
/* Fase 15D: throttle do progresso. Antes era 1 flip (redesenho
 * + espera de vsync, ate 16,7 ms) POR ARQUIVO: ~21 flips so na
 * carga da corrida = piso de ~0,35 s de espera pura, fora o
 * redesenho da tela de carga, no PS2 real. Agora redesenha a
 * cada 4 arquivos ou 384 KB (o que vier primeiro): ~5 flips na
 * corrida, progresso ainda visivel e nomeado. */
static int g_prog_files_shown = 0;
static u32 g_prog_bytes_shown = 0;
/* Correcao2 PRIORITARIO (trava selecao->corrida no PS2 real):
 * marcador de etapa GRANDE durante a carga da corrida. Cada
 * passo bloqueante (fopen/fread mass:, upload DMA, race_start)
 * e' anunciado ANTES de executar, com contador de presents:
 * se travar, a foto mostra R<n> + etapa + arquivo + contador
 * parado = onde parou. Causa nao provada em host (load/start
 * identicos a build provada; o que muda e' o estado que a
 * selecao fps30 deixa: leitor fatiado, preview residente,
 * bundles liberados por tela) -- por isso a transicao tambem
 * quiesce o leitor e libera a selecao antes, em ordem fixa. */
/* ---- Bloco do menu: arena exclusiva (mem_blocks.h) ----
 * Alocada no loading pre-titulo, liberada INTEIRA na portinha
 * p/ corrida e realocada/recarregada na volta. Dentro dela:
 * 11 bundles de menu + 27 previews de kart, tudo residente. */
static void *g_menu_arena_base;
static MbArena g_menu_arena;
static const u8 *g_preview_arena[27]; /* karts/kNN.mk2m in the arena */
static int g_preview_arena_bytes[27];
static int g_menu_block_files_ok;     /* files that entraram */
static int g_menu_block_files_total;

static int g_race_loading;      /* 1 = inside of the load of the race */
static int g_race_stage_num;    /* R<n> current */
static char g_race_stage_label[64] = "";
static int g_race_stage_count;  /* presents in this load */
static void race_stage_present(const char *detail)
{
    if (!g_gs || !g_font) return;
    g_race_stage_count++;
    gsKit_clear(g_gs, GS_SETREG_RGBAQ(66, 90, 140, 0x80, 0x00));
    if (!diag_on()) {
        /* Frente 11: sem o marcador R<n>/etapa/detalhe -- so o
         * spinner girando + "LOADING" (mesmos z do spinner
         * comum). O contador de etapa segue contando p/ quando
         * o diagnostico for ligado antes da proxima carga. */
        int fr = g_spinner_frame++;
        for (int i = 0; i < 12; i++) {
            float ang = (float)i * 0.5235988f + (float)fr * 0.18f;
            float x = 320.0f + cosf(ang) * 40.0f;
            float y = 200.0f + sinf(ang) * 40.0f;
            int hot = i == (fr / 4) % 12;
            u64 c = hot ? GS_SETREG_RGBAQ(0xFF, 0xC8, 0x20, 0x80, 0)
                        : GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x50, 0);
            float r = hot ? 8.0f : 5.5f;
            gsKit_prim_sprite(g_gs, x - r, y - r, x + r, y + r,
                              65320, c);
        }
        g_font->Align = GSKIT_FALIGN_CENTER;
        gsKit_fontm_print_scaled(g_gs, g_font, 320, 262, 65321,
            1.1f, GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
            "LOADING");
        g_font->Align = GSKIT_FALIGN_LEFT;
        gsKit_queue_exec(g_gs);
        gsKit_sync_flip(g_gs);
        return;
    }
    /* SEM hud_draw_boot aqui: ele chama menu_draw_loading_bg ->
     * ui_get(UI_MENU), que pode INICIAR leitura fatiada do bundle
     * se ele nao estiver residente -- exatamente o FILE aberto
     * concorrente que o quiesce acabou de fechar. Fundo solido +
     * fonte ja residente bastam p/ o marcador. */
    char big[32], line[128];
    snprintf(big, sizeof(big), "R%d", g_race_stage_num);
    g_font->Align = GSKIT_FALIGN_CENTER;
    gsKit_fontm_print_scaled(g_gs, g_font, 320, 120, 65321, 3.0f,
                             GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF,
                                             0x80, 0), big);
    gsKit_fontm_print_scaled(g_gs, g_font, 320, 215, 65321, 1.1f,
                             GS_SETREG_RGBAQ(0xFF, 0xE8, 0x60,
                                             0x80, 0),
                             g_race_stage_label);
    snprintf(line, sizeof(line),
             "loading race... counter %d (if it stops, "
             "take a photo)", g_race_stage_count);
    gsKit_fontm_print_scaled(g_gs, g_font, 320, 262, 65321, 0.62f,
                             GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF,
                                             0x80, 0), line);
    if (detail && detail[0])
        gsKit_fontm_print_scaled(g_gs, g_font, 320, 330, 65321,
                                 0.5f,
                                 GS_SETREG_RGBAQ(0xB8, 0xE8, 0xB8,
                                                 0x80, 0), detail);
    g_font->Align = GSKIT_FALIGN_LEFT;
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);
}
static void race_stage(int num, const char *label,
                       const char *detail)
{
    g_race_stage_num = num;
    snprintf(g_race_stage_label, sizeof(g_race_stage_label),
             "%s", label);
    snprintf(g_loading_label, sizeof(g_loading_label), "R%d %s",
             num, label);
    race_stage_present(detail);
}
/* Pulso do assets.c durante fread large: counter avanca. */
static void race_pulse_cb(const char *name, u32 bytes_read,
                          void *ctx)
{
    (void)ctx;
    if (!g_race_loading) return;
    char detail[128];
    snprintf(detail, sizeof(detail), "reading %s (%u KB)", name,
             (unsigned)(bytes_read / 1024));
    race_stage_present(detail);
}
static void race_load_quiesce(void); /* def. after o preview */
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
    snprintf(etapa, sizeof(etapa), "%s %s (%d files, %u KB)",
             g_loading_label, name, session_files,
             (unsigned)(session_bytes / 1024));
    if (g_race_loading) race_stage_present(etapa);
    else boot_present_n(g_gs, g_font, etapa, 1);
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

/* Logo de abertura (pedido do Rhuan): primeiro frame com fonte,
 * antes de qualquer I/O de assets/modulo IOP: pill + "Nintendo"
 * centrado no fundo azul xadrez. So retangulos+fonte gsKit, sem
 * asset novo; fica na tela durante o passo seguinte do boot. */
static void logo_present(void)
{
    hud_draw_boot(g_gs, g_font, "");
    /* z acima do fundo xadrez (65190): com z=2 o logo tambem
     * ficava atras do fundo (mesmo defeito do spinner). */
    gsKit_prim_sprite(g_gs, 170, 196, 470, 252, 65320,
                      GS_SETREG_RGBA(0xff, 0xff, 0xff, 0x80));
    gsKit_prim_sprite(g_gs, 176, 202, 464, 246, 65321,
                      GS_SETREG_RGBA(0x10, 0x30, 0x80, 0x80));
    g_font->Align = GSKIT_FALIGN_CENTER;
    gsKit_fontm_print_scaled(g_gs, g_font, 320, 210, 65322, 2.2f,
                             GS_SETREG_RGBA(0xff, 0xff, 0xff, 0x80),
                             "Nintendo");
    g_font->Align = GSKIT_FALIGN_LEFT;
    gsKit_queue_exec(g_gs);
    gsKit_sync_flip(g_gs);
}

/* (personagem do menu, slot) -> arquivo kNN: tabela em kart_map.h
 * (conferida contra gKartNames + kart_select.bmg da ROM). Antes o
 * slot 0 dos nao-Mario mostrava o modelo b e, p/ Mario/Peach/DK/
 * Bowser/Daisy/Dry Bones, os slots 1/2 estavam trocados (ex.: o
 * nome "Rambi Rider" desenhava o Wildlife, um jipe). O Standard
 * de verdade (k27-k37) nao entra na arena de previews do bloco do
 * menu (27 residentes, frente de blocos): preview_ensure carrega
 * k>=27 do arquivo pelo caminho fatiado ja' existente, e a corrida
 * le o arquivo direto; sem o asset novo, cai no fallback kart.mk2m
 * como qualquer kNN ausente. */
static int kart_file_index(int character, int slot)
{
    return kart_map_file_index(character, slot);
}

/* Matriz do piloto P_* animado: matriz do kart + offset do
 * personagem no kart (kartoffsetdata.bin, via kart_map.h). A
 * rotacao de `base` ja' inclui KART_SCALE, entao o deslocamento
 * em mundo e' base_rot * offset_modelo. O E_* estatico dos bots/
 * preview ja' tem o mesmo offset assado no bundle (conversor). */
static void driver_offset_matrix(const MeshMat34 *base, int character,
                                 int slot, MeshMat34 *out)
{
    int ki = kart_map_ds_kart_index(character, slot);
    *out = *base;
    for (int r = 0; r < 3; r++) {
        float d = 0.0f;
        for (int c = 0; c < 3; c++)
            d += base->m[r][c] *
                 (kart_map_driver_offset_fx12[ki][c] / 4096.0f);
        out->m[r][3] += d;
    }
}

static void vram_reset(void)
{
    /* Troca de tela/pista: libera a VRAM de texturas (o alocador
     * do gsKit e' bump, sem free individual).
     * Frente 35 (crash ao confirmar personagem, PCSX2): NAO chamar
     * gsKit_fontm_upload aqui. Apesar do nome, ele nao sobe textura
     * p/ VRAM: relê rom0:FONTM e desempacota os glifos num buffer
     * novo de ~1,46 MB (memalign em gsFontM.c) + tabela de offsets,
     * sobrescrevendo GSFONTM.TexBase/offset_table SEM liberar os
     * anteriores. Como vram_reset roda a cada troca de tela, cada
     * navegacao vazava ~1,46 MB: heap usado 14,9 MB no titulo ->
     * 19,4 MB na classe -> 20,9 MB no personagem, e o upload
     * seguinte (personagem->kart; com arena maior, classe->
     * personagem) recebia NULL do malloc e escrevia em 0
     * (TLB miss em gsKit_fontm_unpack, EE executando lixo).
     * O desempacotamento e' 1x no boot (main); o print do gsKit
     * envia a pagina de glifos sob demanda a partir do TexBase
     * residente, entao limpar a VRAM nao exige refaze-lo. So tenta
     * de novo se o boot nao conseguiu desempacotar (TexBase NULL:
     * FONTM ausente), p/ nao perder a recuperacao nesse caso. */
    gsKit_vram_clear(g_gs);
    if (g_font && !g_font->TexBase)
        gsKit_fontm_upload(g_gs, g_font);
    menu_ui_invalidate();
    hud_ui_invalidate();
    font_invalidate();
    g_font->Spacing = 0.58f;
    g_font->Align = GSKIT_FALIGN_LEFT;
    as_set_vram_used(g_gs->CurrentPointer);
}

/* Streaming: buffers grandes da corrida (pista 1280 KB + race
 * 256 KB + 8 karts x 128 KB = ~2,5 MB) NAO sao alocados no boot.
 * Nascem na primeira corrida/cerimonia e ficam residentes depois
 * (realocar a cada corrida fragmentaria o heap). Todos os usos ja
 * checavam NULL; aqui a alocacao tardia e' centralizada e
 * registrada no budget. Retorna 1 se o essencial existe. */
static int ensure_race_buffers(void)
{
    if (!track_buf) {
        track_buf = memalign(64, TRACK_BUF_SIZE);
        if (track_buf)
            as_mark_resident(as_register("buffer/pista", AS_CAT_TRACK),
                             TRACK_BUF_SIZE);
        else as_note_alloc_failure();
    }
    if (!race_buf) {
        race_buf = memalign(64, RACE_BUF_SIZE);
        if (race_buf)
            as_mark_resident(as_register("buffer/race", AS_CAT_TRACK),
                             RACE_BUF_SIZE);
        else as_note_alloc_failure();
    }
    for (int i = 0; i < RACE_KARTS; i++) {
        if (kart_bufs[i]) continue;
        kart_bufs[i] = memalign(64, KART_BUF_SIZE);
        if (kart_bufs[i]) {
            char nm[24];
            snprintf(nm, sizeof(nm), "buffer/kart%d", i);
            as_mark_resident(as_register(nm, AS_CAT_KART),
                             KART_BUF_SIZE);
        } else as_note_alloc_failure();
    }
    return track_buf && race_buf && kart_bufs[0];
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

/* Fase 20 (diff Claude): leitura FATIADA 32 KB/frame, um dono
 * por vez. Chamar todo frame com o mesmo (owner,name).
 * 0 = em andamento/ocupado; >0 = bytes (pronto); <0 = falhou.
 * Trocar o name do mesmo dono cancela e reinicia. Nunca le o
 * arquivo inteiro num frame (titulo/menu respondem ao pad). */
static char g_own_music, g_own_boot; /* donos distintos */
static const void *g_sl_owner = NULL;
static char g_sl_name[64];
static int g_sl_frames = 0; /* watchdog of the reading fatiada */
/* Marcador de etapa da selecao (2026-12-22, trava no personagem):
 * ultima etapa concluida, visivel na linha diag das telas de
 * selecao junto do contador de frames e do dono do leitor. Se
 * travar, a foto mostra onde parou (etapa + frame parado). */
static char g_sel_stage[48] = "boot";
static int g_sel_stage_num; /* stage numerada large in the selection */
static void sel_stage(const char *s)
{ snprintf(g_sel_stage, sizeof(g_sel_stage), "%s", s); }
static void sel_stage_num(int n, const char *s)
{ g_sel_stage_num = n; sel_stage(s); }
/* Fallback navegavel da selecao (fps30, UI travando): se uma
 * etapa estoura o watchdog, desliga o componente suspeito --
 * 1o o preview 3D, depois a arte UI da tela -- e a selecao
 * continua com primitivas/fonte, com aviso na tela. Nunca
 * congela a UI inteira esperando um componente. */
static int g_preview_disabled; /* watchdog: without preview 3D */
static int g_art_disabled;     /* watchdog: without art of the screen */
static int g_sel_ticks;        /* ticks in the screen of selection current */
static int g_sel_slow_renders; /* renders lentos seguidos */
static int stepped_cancel(const void *owner)
{
    if (g_sl_owner != owner) return 0;
    assets_read_cancel();
    g_sl_owner = NULL;
    g_sl_frames = 0;
    return 1;
}
static int stepped_load(const void *owner, const char *name, void *buf,
                        u32 cap)
{
    if (g_sl_owner && g_sl_owner != owner) return 0; /* busy */
    /* Leitor fatiado ocupado por outro dono (ex.: bundle de UI
     * carregando em fatias no menu.c): esperar, NAO falhar --
     * falhar aqui marcava preview/musica como ausentes p/ sempre. */
    if (!g_sl_owner && assets_read_busy()) return 0;
    if (g_sl_owner && strcmp(g_sl_name, name) != 0)
        stepped_cancel(owner);
    if (!g_sl_owner) {
        int rc = assets_read_begin(name, buf, cap);
        if (rc != 0) return rc; /* cache hit or failure imediata */
        g_sl_owner = owner;
        g_sl_frames = 0;
        snprintf(g_sl_name, sizeof(g_sl_name), "%s", name);
        return 0;
    }
    /* Watchdog: leitura normal termina em poucos frames (preview
     * ~3, musica a001 ~50); 1800 frames (30 s) = leitor preso em
     * espera circular. Cancela e devolve falha (-3): o chamador
     * marca ausente/falhou e a tela segue, em vez de congelar
     * com o leitor ocupado p/ sempre. */
    if (++g_sl_frames > 1800) {
        stepped_cancel(owner);
        return -3;
    }
    int rc = assets_read_step(32 * 1024);
    if (rc != 0) { g_sl_owner = NULL; g_sl_frames = 0; }
    return rc;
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
    audio_set_sfx_volume_pct(save.options[1] * 10);
    /* Fase 20 (video Rhuan PCSX2: diag ok -> rota 1/3 timeout ->
     * rota 2/3 congela o titulo): NENHUM retry automatico de
     * audio no menu. Retry/re-init com thread presa no IOP
     * disputava o loadfile e prendia titulo/input. Falhou = mudo no menu nesta sessao, diag nomeando a etapa,
     * jogo navegavel; som tenta de novo so na corrida/boot. */
    if (audio_status() == AUDIO_FALHOU)
        return;
    int idx = 0;
    const char *want = menu_music_file(&idx);
    if (!want || !audio_buf) return;
    if (strcmp(want, cur_audio_name) != 0) {
        if (menu_music_missing[idx]) return;
        if (audio_status() == AUDIO_CARREGANDO) return;
        int ab = stepped_load(&g_own_music, want, audio_buf,
                              AUDIO_BUF_SIZE);
        if (ab == 0) return; /* reading in fatias / leitor busy */
        if (ab < 0) {
            menu_music_missing[idx] = 1;
            return;
        }
        snprintf(cur_audio_name, sizeof(cur_audio_name), "%s", want);
        cur_voice_count = 0; /* voices of the race sairam of the SPU2 */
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
 * vez do "ok ready" que escondia o silencio do menu. */
static const char *menu_audio_diag(void)
{
    if (audio_boot_pending)
        return "audio: loading menu sound...";
    int idx = 0;
    const char *want = menu_music_file(&idx);
    if (want && menu_music_missing[idx] && audio_ready()) {
        snprintf(menu_diag_buf, sizeof(menu_diag_buf),
                 "audio: route %d ready, no %s - regenerate assets",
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
 * MR_stage (track 0..2, tracks/m0N, fase 10), 3 extra de missao
 * (tracks/x0N, frente 27). chars[8] =
 * personagens, player_kart_slot = slot do kart do jogador.
 * mission_boss: missao da coluna de chefe (flyover SEQ14).
 * Retorna 1 se ok. */
/* Fim da carga da corrida (sucesso/falha): desliga marcador e
 * pulso. Falha volta p/ a tela de erro nomeada do start_race
 * (fallback navegavel, como antes). */
static int race_load_done(void)
{
    loading_screen_end();
    g_race_loading = 0;
    assets_set_pulse_cb(NULL, NULL);
    return 1;
}
static int race_load_fail(void)
{
    loading_screen_end();
    g_race_loading = 0;
    assets_set_pulse_cb(NULL, NULL);
    return 0;
}
static int load_race_assets(int kind, int track, const int chars[8],
                            int player_kart_slot, int mission_boss)
{
    char name[64];
    /* Correcao2: ordem fixa e anunciada (R0..R10 aqui, R11/R12
     * no start_race). 1o quiesce: nenhum leitor fatiado (musica
     * do menu, bundle UI, preview) fica com FILE aberto no
     * mass:/BDM enquanto a carga sincrona abre os arquivos da
     * corrida -- no IOP real dois arquivos abertos no mesmo
     * volume e' o suspeito que o PCSX2 nao reproduz. Sem
     * printf aqui (RPC EE->IOP sem host pode prender; fase 21
     * ja tirou printf dos outros caminhos). */
    g_race_loading = 1;
    g_race_stage_count = 0;
    assets_set_pulse_cb(race_pulse_cb, NULL);
    /* Portinha: registra o residente do bloco que sai (arena
     * do menu + cache) p/ o diag de vazamento na volta. */
    mb_transition_begin(g_menu_arena.used + assets_cache_bytes());
    {
        char det[128];
        snprintf(det, sizeof(det),
                 "menu arena %uKB + cache %uKB freeing",
                 (unsigned)(g_menu_arena.used / 1024u),
                 (unsigned)(assets_cache_bytes() / 1024u));
        race_stage(0, "door: clearing menu block", det);
    }
    audio_boot_pending = 0; /* a race resolve o audio */
    race_load_quiesce();
    race_stage(1, "race buffers and VRAM", NULL);
    /* Streaming: only now allocates os buffers of the race (o
     * titulo/menu not pagam that custo). */
    if (!ensure_race_buffers()) return race_load_fail();
    /* loading_screen_begin sem o spinner/hud_draw_boot (ver
     * race_stage_present): so arma o callback de progresso. */
    assets_progress_reset();
    g_prog_files_shown = 0;
    g_prog_bytes_shown = 0;
    g_loading_screen = 1;
    scene_free(&track_scene);
    scene_free(&driver_scene);
    scene_free(&countdown_scene);
    scene_free(&lakitu_scene);
    scene_free(&itembox_scene);
    scene_free(&items_scene);
    scene_free(&bullet_scene);
    driver_ok = 0; countdown_ok = 0; lakitu_ok = 0; itembox_ok = 0; items_ok = 0;
    bullet_ok = 0; bullet_anim_idx = -1; bullet_anim_frames = 0;
    for (int i = 0; i < RACE_KARTS; i++) {
        scene_free(&kart_scenes[i]);
        kart_scene_ok[i] = 0;
    }
    race_data_free(&rd);
    vram_reset();

    snprintf(name, sizeof(name), "tracks/%c%02d.mk2m",
             kind == 2 ? 'm' : kind == 3 ? 'x' : kind ? 'b' : 't', track);
    race_stage(2, "track: model", name);
    int tb = assets_load_file(name, track_buf, TRACK_BUF_SIZE);
    if (tb <= 0 && kind == 0 && track == 0)
        tb = assets_load_file("track.mk2m", track_buf, TRACK_BUF_SIZE);
    snprintf(name, sizeof(name), "tracks/%c%02d.mk2r",
             kind == 2 ? 'm' : kind == 3 ? 'x' : kind ? 'b' : 't', track);
    race_stage(3, "track: data", name);
    int rb = assets_load_file(name, race_buf, RACE_BUF_SIZE);
    if (rb <= 0 && kind == 0 && track == 0)
        rb = assets_load_file("race.mk2r", race_buf, RACE_BUF_SIZE);
    if (tb <= 0 || rb <= 0) return race_load_fail();
    race_stage(4, "track: scene and textures", NULL);
    if (scene_load(&track_scene, track_buf, tb) != 0)
        return race_load_fail();
    scene_upload_textures(&track_scene, g_gs, track_buf);
    race_stage(5, "track: collision and routes", NULL);
    if (race_data_load(&rd, race_buf, rb) != 0)
        return race_load_fail();

    for (int i = 0; i < RACE_KARTS; i++) {
        int slot = (i == 0) ? player_kart_slot : 1;
        int ki = kart_file_index(chars[i], slot);
        snprintf(name, sizeof(name), "karts/k%02d.mk2m", ki);
        {
            char det[96];
            snprintf(det, sizeof(det), "kart %d/8: %s", i + 1,
                     name);
            race_stage(6, "karts", det);
        }
        int kb = kart_bufs[i]
            ? assets_load_file(name, kart_bufs[i], KART_BUF_SIZE) : -1;
        if (kb <= 0) kb = assets_load_file("kart.mk2m", kart_bufs[i],
                                           KART_BUF_SIZE);
        if (kb > 0 && scene_load(&kart_scenes[i], kart_bufs[i], kb) == 0) {
            scene_upload_textures(&kart_scenes[i], g_gs, kart_bufs[i]);
            /* Frente 10: cores kartcrsmat da pista (lateral nao
             * preta). Frente 28: filtro NEAREST sobre textura
             * upscale-limpo 2x (upscale.py): borda definida e
             * cor limpa, sem o borrao do bilinear da frente 10. */
            scene_set_kart_course_colors(&kart_scenes[i], rd.course_id);
            scene_set_texture_filter(&kart_scenes[i], 0); /* front 28: upscale-limpo+NEAREST clean, without borrao bilinear */
            kart_scene_ok[i] = 1;
        }
    }
    if (!kart_scene_ok[0]) return race_load_fail();

    race_stage(7, "driver, countdown and box", NULL);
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
            scene_set_kart_course_colors(&driver_scene, rd.course_id);
            scene_set_texture_filter(&driver_scene, 0); /* front 28 */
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
    /* Frente 16: bundle de itens (items.mk2m, ~21 KB). Se entrar,
     * box/question dele servem de caixa/fake e o model_itembox
     * separado NAO sobe (sem duplicar VRAM). Asset antigo sem
     * items.mk2m: caminho anterior intacto (itembox + sprite). */
    if (!items_buf) items_buf = memalign(64, 64 * 1024); /* front 28: items upscale-limpo ~52 KB */
    if (items_buf) {
        int ib = assets_load_file("items.mk2m", items_buf,
                                  64 * 1024);
        if (ib > 0 && scene_load(&items_scene, items_buf, ib) == 0) {
            int found = 0;
            for (int s2 = 0; s2 < ITM_COUNT; s2++) {
                items_model_idx[s2] = -1;
                for (int mi = 0; mi < items_scene.model_count; mi++)
                    if (strcmp(items_scene.models[mi].name,
                               items_model_names[s2]) == 0) {
                        items_model_idx[s2] = mi;
                        found++;
                        break;
                    }
            }
            if (found >= ITM_COUNT - 2) {
                scene_upload_textures(&items_scene, g_gs, items_buf);
                items_ok = 1;
                if (items_model_idx[ITM_BOX] >= 0 &&
                    items_model_idx[ITM_QUESTION] >= 0)
                    itembox_ok = 2; /* box comes do bundle of items */
            } else
                scene_free(&items_scene);
        }
    }
    /* Frente 42: Bullet Bill (bullet.mk2m). Without the asset or
     * without VRAM for the texture (upload < 0), bullet_ok stays 0
     * and the effect falls back to the previous 1.4x scaled kart;
     * nothing else changes. VRAM cost when present: +40,960 B
     * (256x128 PSMT8 + CLUT), on top of the race block. */
    if (!bullet_buf) bullet_buf = memalign(64, BULLET_BUF_SIZE);
    if (bullet_buf) {
        int bb = assets_load_file("bullet.mk2m", bullet_buf,
                                  BULLET_BUF_SIZE);
        if (bb > 0 && scene_load(&bullet_scene, bullet_buf, bb) == 0 &&
            bullet_scene.model_count >= 1 &&
            scene_upload_textures(&bullet_scene, g_gs,
                                  bullet_buf) >= 0) {
            scene_set_kart_course_colors(&bullet_scene, rd.course_id);
            scene_set_texture_filter(&bullet_scene, 0); /* frente 28/42: clean upscale + NEAREST */
            bullet_anim_idx =
                scene_find_node_anim(&bullet_scene, "killer");
            bullet_anim_frames = bullet_anim_idx >= 0
                ? bullet_scene.node_anims[bullet_anim_idx].frames : 0;
            bullet_ok = 1;
        } else
            scene_free(&bullet_scene);
    }
    { /* Lakitu SEMPRE (bug: estava dentro do if(!itembox_ok) e nao
       * carregava quando o bundle de itens entrava) */
        /* Frente 18: Lakitu (resgate/plaquinha/largada). Sem o asset
     * ou sem VRAM p/ as texturas (upload retorna <0), lakitu_ok
     * fica 0 e nada muda no resto. */
    if (!lakitu_buf) lakitu_buf = memalign(64, LAKITU_BUF_SIZE);
    if (lakitu_buf) {
        int lb = assets_load_file("lakitu.mk2m", lakitu_buf,
                                  LAKITU_BUF_SIZE);
        if (lb > 0 && scene_load(&lakitu_scene, lakitu_buf, lb) == 0 &&
            lakitu_scene.model_count >= 4 &&
            scene_upload_textures(&lakitu_scene, g_gs,
                                  lakitu_buf) >= 0)
            lakitu_ok = 1;
    }
    lakitu_reset(&g_lakitu);
    memset(g_swing_prev, 0, sizeof g_swing_prev);
    if (!itembox_ok) {
    if (!itembox_buf) itembox_buf = memalign(64, 64 * 1024);
        if (itembox_buf) {
            int ib = assets_load_file("missions/model_itembox.mk2m",
                                      itembox_buf, 64 * 1024);
            if (ib > 0 &&
                scene_load(&itembox_scene, itembox_buf, ib) == 0 &&
                itembox_scene.model_count >= 2) {
                scene_upload_textures(&itembox_scene, g_gs,
                                      itembox_buf);
                itembox_ok = 1;
            }
        }
    }
    }
    drive_offset = 0.0f;
    driver_anim_frame = 0;
    driver_prev_state = 0;
    driver_celebrate_until = 0;

    /* Correcao2: HUD sobe AQUI, antes de disparar o reload de
     * audio. Antes hud_ui_preupload rodava no start_race DEPOIS
     * do audio_reload_async: leitura sincrona do hud.mk2u no
     * mass: concorrendo no IOP com o upload ADPCM da thread de
     * audio. Mesma ordem de VRAM final, um dono do IOP por vez. */
    race_stage(8, "HUD", "ui/hud.mk2u");
    hud_ui_preupload(g_gs);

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
    race_stage(9, "track music", aname);
    {
        int fseq = flyover_seq_for(kind, rd.course_id, mission_boss);
        char fname[64];
        snprintf(fname, sizeof(fname), "audio/a%03d.mk2a", fseq);
        race_stage(9, "music: flyover", fname);
        int fb = -1;
        if (audio_buf && fseq < 16 && !flyover_missing_seq[fseq])
            fb = assets_load_file(fname, audio_buf, AUDIO_BUF_SIZE);
        if (fb <= 0 && fseq < 16 && !flyover_missing_seq[fseq]) {
            flyover_missing_seq[fseq] = 1;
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
                        race_stage(10, "voices", name);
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
                race_stage(10, "sound: uploading samples", fname);
                if (audio_started) audio_reload_async(audio_buf, fb);
                else {
                    audio_started = 1;
                    audio_init_async(audio_buf, fb);
                }
                return race_load_done();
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
            race_stage(10, "voices", name);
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
                race_stage(10, "voices", name);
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
    return race_load_done();
}

/* Preview 3D do menu (personagem/kart): cena unica, troca ao mudar
 * a selecao. So desenha nas telas CHARACTER/KART. */
static Scene preview_scene;
static void *preview_buf;  /* buffer do model in exibicao */
static void *preview_buf2; /* reserva/leitura: load without apagar current */
static int preview_kart = -1, preview_ok = 0;
static int preview_bytes; /* mk2m in preview_buf (re-upload) */
static int preview_failed = -1; /* ki that failed: not retentar */
static int preview_pending = -1, preview_pending_frames = 0;
static int preview_try = 0; /* 0 = karts/kNN, 1 = fallback kart.mk2m */
static int preview_try_ki = -1; /* ki do fallback in curso */
static void preview_cancel(void)
{
    stepped_cancel(&preview_scene);
    preview_try = 0;
}
static void preview_ensure(int character, int slot)
{
    int ki = kart_file_index(character, slot);
    if (!preview_buf) return;
    if (ki == preview_kart && preview_ok) {
        preview_cancel();
        preview_pending = -1;
        preview_pending_frames = 0;
        return;
    }
    /* Fase 15E: kart ausente/corrompido nao recarrega TODO frame.
     * Falhou uma vez, so tenta outro kart (ou ao reentrar na
     * tela: preview_failed e' limpo na troca de tela). */
    if (ki == preview_failed) return;
    /* Debounce (fase 19, alongado 2026-12-22 apos relato de
     * trava na escolha do personagem): com preview na tela,
     * espera o cursor parar 10 frames (~1/6 s); o modelo
     * anterior segue desenhando e leitura em curso e' cancelada
     * se o cursor andar. Sem preview (entrada na tela), comeca
     * ja. Segurar a direcao nao dispara carga+upload por celula. */
    if (preview_ok) {
        if (ki != preview_pending) {
            preview_pending = ki;
            preview_pending_frames = 0;
            preview_cancel();
            return;
        }
        if (++preview_pending_frames < 10) return;
    }
    if (preview_try_ki != ki) { preview_try = 0; preview_try_ki = ki; }
    if (!preview_buf2) preview_buf2 = memalign(64, KART_BUF_SIZE);
    void *load_buf = preview_buf2 ? preview_buf2 : preview_buf;
    char name[64];
    if (preview_try == 0)
        snprintf(name, sizeof(name), "karts/k%02d.mk2m", ki);
    else
        snprintf(name, sizeof(name), "kart.mk2m");
    /* Bloco do menu: preview ja esta na arena (loading
     * pre-titulo) -- memcpy de ~30 KB, zero leitura do
     * pendrive ao navegar personagem/kart. Sem arena (asset
     * ausente na carga do bloco), cai na leitura fatiada. */
    int kb;
    int from_arena = 0;
    if (preview_try == 0 && ki >= 0 && ki < 27 &&
        g_preview_arena[ki] &&
        g_preview_arena_bytes[ki] > 0 &&
        g_preview_arena_bytes[ki] <= KART_BUF_SIZE) {
        preview_cancel();
        memcpy(load_buf, g_preview_arena[ki],
               (size_t)g_preview_arena_bytes[ki]);
        kb = g_preview_arena_bytes[ki];
        from_arena = 1;
    } else {
        /* Fase 20: leitura fatiada 32 KB/frame no buffer reserva;
         * cache do preload da fase 19 responde na hora (>0). */
        kb = stepped_load(&preview_scene, name, load_buf,
                          KART_BUF_SIZE);
    }
    if (kb == 0) return; /* reading: model current segue in the screen */
    if (kb < 0 && preview_try == 0) { preview_try = 1; return; }
    preview_try = 0;
    preview_pending = -1;
    preview_pending_frames = 0;
    Scene next;
    memset(&next, 0, sizeof(next));
    if (kb > 0 && scene_load(&next, load_buf, kb) == 0) {
        /* Fase 19: SEM vram_reset por troca (invalidava fonte +
         * bundles UI = congelamento); kart usa ~8,5 KB de VRAM.
         * Reset so perto do teto do bump, uma vez. */
        if (g_gs->CurrentPointer > 4u * 1024u * 1024u - 512u * 1024u)
            vram_reset();
        scene_upload_textures(&next, g_gs, load_buf);
        /* Front 10: colors of menu + filtro linear no preview. */
        scene_set_kart_menu_colors(&next);
        scene_set_texture_filter(&next, 0); /* front 28: preview clean */
        /* switch only with o new ready; o old vira reserva */
        scene_free(&preview_scene);
        preview_scene = next;
        if (load_buf == preview_buf2) {
            void *tmp = preview_buf;
            preview_buf = preview_buf2;
            preview_buf2 = tmp;
        }
        preview_ok = 1;
        preview_bytes = kb;
        preview_kart = ki;
        preview_failed = -1;
    } else {
        /* fallback that never congela: mantem o model previous */
        scene_free(&next);
        if (load_buf == preview_buf) preview_ok = 0;
        if (from_arena) {
            /* Bytes da arena rejeitados: invalida a slice e cai
             * p/ leitura de disco/fallback na proxima tentativa,
             * em vez de reler os mesmos bytes ruins p/ sempre. */
            g_preview_arena[ki] = NULL;
            g_preview_arena_bytes[ki] = 0;
            preview_try = 0;
            preview_failed = -1;
        } else
            preview_failed = ki;
    }
}
static void preview_draw(int frame)
{
    if (!preview_ok) return;
    MeshStats stats; memset(&stats, 0, sizeof(stats));
    /* Repouso/giro do original (analise-modelos-direcao): nariz
     * ~30 graus a esquerda do eixo da camera e giro no sentido
     * do DS; antes fase arbitraria do contador global e sentido
     * oposto. */
    /* Frente 10: preview iluminado (antes sem env: cor de vertice
     * chapada, sem volume). Luz 0 de cima + luz 1 de frente/cima;
     * cores de menu ja estao nos materiais (load). Restaura NULL
     * no fim p/ nao vazar p/ o resto do menu. */
    {
        MeshEnv env; memset(&env, 0, sizeof(env));
        env.lights_on = 1;
        env.light_dir[0][1] = -1.0f;
        env.light_dir[1][0] = 0.45f;
        env.light_dir[1][1] = -0.75f;
        env.light_dir[1][2] = 0.49f;
        env.light_color[0][0] = env.light_color[0][1] =
            env.light_color[0][2] = 128;
        env.light_color[1][0] = env.light_color[1][1] =
            env.light_color[1][2] = 96;
        mesh_set_env(&env);
        scene_draw_preview(&preview_scene, g_gs, -0.07f - frame * 0.02f,
                           MENU_PREVIEW_X, MENU_PREVIEW_Y,
                           MENU_PREVIEW_W, MENU_PREVIEW_H,
                           KART_SCALE, &stats);
        mesh_set_env(NULL);
    }
}

/* Correcao2 + blocos de memoria: a "door" antes da carga
 * da corrida, em ordem fixa: preview fatiado -> musica/boot
 * fatiada -> leitor restante -> fila warm-up -> LIMPA O BLOCO
 * DO MENU (bundles todos, preview decodificado, cache de
 * conteudo e a arena inteira volta p/ o heap). Depois disto
 * NENHUM FILE fatiado esta aberto no volume e nenhuma RAM do
 * menu compete com a corrida: toda a RAM/VRAM livre e' dela.
 * Na volta, o bloco do menu e' recarregado no loading
 * simetrico (menu_block_reload_after_race). */
static void race_load_quiesce(void)
{
    preview_cancel();
    preview_pending = -1;
    preview_pending_frames = 0;
    if (g_sl_owner) stepped_cancel(g_sl_owner);
    if (assets_read_busy()) assets_read_cancel();
    g_sl_owner = NULL;
    g_sl_frames = 0;
    as_queue_clear();
    /* clears o cache do menu/titulo (request explicit) */
    scene_free(&preview_scene);
    preview_ok = 0;
    preview_bytes = 0;
    preview_kart = -1;
    menu_ui_block_release_all();
    for (int i = 0; i < 27; i++) {
        g_preview_arena[i] = NULL;
        g_preview_arena_bytes[i] = 0;
    }
    assets_cache_clear();
    free(g_menu_arena_base);
    g_menu_arena_base = NULL;
    mb_arena_init(&g_menu_arena, NULL, 0);
}

/* Carregamento bloqueante de transicao (pedido do ADRIANO
 * 2026-12-22): spinner girando + etapa + progresso real, sem
 * deixar avancar antes de bundle da tela (+ preview inicial na
 * selecao) estar pronto. Libera os bundles da tela anterior
 * (economia de RAM; mantem ui/menu + bundle destino). Input e'
 * lido e descartado (presses nao acumulam p/ a proxima tela).
 * Falha de carga ou timeout de 1800 frames (30 s) sai com
 * fallback de primitivas + diag: nunca preso no loading.
 * A musica do menu continua avancando (menu_music_update). */
static void selection_loading(MenuScreen screen)
{
    /* Bloco do menu residente: bundle da tela e previews ja
     * estao na arena -- navegar nao bloqueia nem rele disco.
     * Preview decodifica no loop principal a partir da arena. */
    if (menu_ui_block_active() &&
        menu_ui_screen_bundle_state(screen) >= 2) {
        sel_stage_num(5, "menu block resident");
        return;
    }
    menu_ui_release_except(screen);
    int need_preview = screen == MENU_ST_CHARACTER ||
                       screen == MENU_ST_KART;
    int ch = screen == MENU_ST_CHARACTER ? menu.cursor
                                          : menu.config.character;
    int slot = screen == MENU_ST_KART ? (menu.cursor % 3)
             : (menu.config.kart / 3 == ch ? menu.config.kart % 3 : 0);
    const char *what = screen == MENU_ST_CHARACTER ? "character"
                     : screen == MENU_ST_KART ? "kart"
                     : screen == MENU_ST_CUP ? "cup"
                     : screen == MENU_ST_CC ? "engine class" : "title";
    int done = 0;
    /* fps30: teto de 420 frames (7 s) -- bundle+preview normais
     * levam dezenas de frames; 30 s de spinner era percebido
     * como trava. Estourou: desliga o suspeito (preview, depois
     * arte) e entra navegavel no fallback. Minimo de 18 frames
     * p/ a animacao ser perceptivel mesmo com tudo em cache. */
    font_preupload(g_gs); /* atlas goes up no loading, not in the screen */
    for (int frame = 0; frame < 420 && (!done || frame < 18);
         frame++) {
        MkdsPad pad;
        pad_input_set_rpc_allowed(audio_status() != AUDIO_CARREGANDO);
        pad_input_poll(&pad); /* descarta: not advances no loading */
        diag_toggle_update(&g_diag, pad.buttons); /* L3+R3 */
        audio_poll_frame();
        audio_set_music_volume_pct(save.options[0] * 10);
        audio_set_sfx_volume_pct(save.options[1] * 10);
        as_tick();
        menu_music_update();
        menu_ui_tick();
        int bst = menu_ui_screen_bundle_state(screen);
        if (bst == 0) {
            sel_stage_num(2, "loading bundle");
            menu_ui_request(screen);
            bst = menu_ui_screen_bundle_state(screen);
        }
        /* Preview NAO gateado pelo bundle: modelo na arena/disco
         * aparece mesmo se a arte da tela atrasar/falhar. */
        if (need_preview && !g_preview_disabled &&
            !preview_ok && preview_failed < 0) {
            sel_stage_num(3, "loading preview");
            preview_ensure(ch, slot);
        }
        /* bst 2=pronto, 3=falhou/desligada (fallback): os dois
         * concluem; so bst 0/1 (ausente/carregando) espera. */
        done = bst >= 2 &&
               (!need_preview || g_preview_disabled || preview_ok ||
                preview_failed >= 0);
        char etapa[96], detail[256], mem[96];
        snprintf(etapa, sizeof(etapa), "loading %s... %s", what,
                 bst >= 2 ? (need_preview && !preview_ok &&
                             preview_failed < 0 ? "preview" : "ok")
                          : "screen art");
        as_set_vram_used(g_gs->CurrentPointer);
        as_diag_line(mem, sizeof(mem));
        snprintf(detail, sizeof(detail),
                 "%s | vol M%d/E%d | %s | stage %s rd %s/%u",
                 menu_audio_diag(), save.options[0] * 10,
                 save.options[1] * 10, mem, g_sel_stage,
                 assets_read_busy() ? assets_read_name() : "-",
                 assets_read_progress());
        loading_spinner_present(etapa, detail, frame);
    }
    if (!done) {
        /* Watchdog do loading: desliga o componente que estourou.
         * Bundle nao pronto (bst<2) = arte primeiro; preview que
         * nem teve chance nao e punido. */
        int bst_end = menu_ui_screen_bundle_state(screen);
        if (bst_end < 2 && !g_art_disabled) {
            g_art_disabled = 1;
            menu_ui_disable_art_for_screen(screen);
            sel_stage_num(7, "art off (watchdog)");
        } else if (need_preview && !preview_ok && !g_preview_disabled) {
            g_preview_disabled = 1;
            preview_cancel();
            sel_stage_num(6, "preview off (watchdog)");
        } else if (!g_art_disabled) {
            g_art_disabled = 1;
            menu_ui_disable_art_for_screen(screen);
            sel_stage_num(7, "art off (watchdog)");
        }
    } else {
        sel_stage_num(5, "loading ok");
    }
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
static int award_order[3]; /* definido with inicializador adiante */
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
    loading_screen_begin("loading ceremony...");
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
    /* T_kono*.mk2m passa of 128 KB (131.680 B): 192 KB. */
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
    /* karts do podio: re-sobe textures after o vram_reset */
    for (int i = 0; i < RACE_KARTS; i++)
        if (kart_scene_ok[i]) {
            scene_upload_textures(&kart_scenes[i], g_gs, kart_bufs[i]);
            /* Frente 10: re-upload zera o Filter; cerimonia usa as
             * cores de menu (claras) no kart/piloto. */
            scene_set_kart_menu_colors(&kart_scenes[i]);
            scene_set_texture_filter(&kart_scenes[i], 0); /* front 28: upscale-limpo+NEAREST clean, without borrao bilinear */
        }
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
                scene_set_kart_menu_colors(&driver_scene);
                scene_set_texture_filter(&driver_scene, 0); /* front 28 */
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
            scene_set_kart_menu_colors(&award_driver_scenes[i]);
            scene_set_texture_filter(&award_driver_scenes[i], 0); /* front 28 */
            award_driver_ok[i] = 1;
        }
    }
    loading_screen_end();
}

/* ---------- flow of corrida/modos ---------- */
typedef enum { ST_MENU, ST_INTRO, ST_RACE, ST_AWARD, ST_CREDITS } AppState;
static AppState app = ST_MENU;
static MenuRaceConfig cfg;
static GpState gp;
static TtState tt;
static BattleState battle;
static MissionState mission;
static F6VsState vs;
static int vs_active = 0;
/* Frente 27: VS "Choose" - entre corridas volta p/ copa/pista
 * com a serie viva; o START_RACE seguinte nao reinicia a serie. */
static int vs_choose_pending = 0;
/* Frente 27: pontos de Shine da arena (OBJI 107): slot ativo =
 * Shine no chao naquele ponto (visivel); pego = some, derrubado
 * reativa um ponto livre. */
#define SHINE_SLOTS_MAX 16
static int shine_slot_obji[SHINE_SLOTS_MAX];
static int shine_slot_active[SHINE_SLOTS_MAX];
static int shine_slot_count = 0;
static int shine_slot_next = 0;
static void shine_slots_sync_visible(void)
{
    for (int i = 0; i < shine_slot_count; i++)
        if (shine_slot_obji[i] < race.mapobj_count)
            race.mapobj[shine_slot_obji[i]].visible =
                shine_slot_active[i];
}
/* Shine derrubado/eliminado lap p/ a point free of the arena. */
static void shine_slots_reactivate(int n)
{
    for (int k = 0; k < n; k++) {
        for (int t = 0; t < shine_slot_count; t++) {
            int i = (shine_slot_next + t) % shine_slot_count;
            if (!shine_slot_active[i]) {
                shine_slot_active[i] = 1;
                shine_slot_next = i + 1;
                break;
            }
        }
    }
    shine_slots_sync_visible();
}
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
#define MISSION_MODEL_BUF (256 * 1024) /* phase 11: all as NSBCA
 * of the bosses in s16 (larger: bomb_king ~221 KiB) */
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
        /* phase 9: segmentos/sombras acompanham o boss */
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
/* ---- Blocos de memoria: loading do menu / volta da corrida ----
 * Arquitetura pedida pelo ADRIANO (2026-12-22 15:43): loading
 * completo antes do titulo com o bloco do menu residente numa
 * arena exclusiva; portinha limpa o bloco do menu e a corrida
 * usa toda a RAM; volta simetrica limpa a corrida e recarrega
 * o menu. Leitura sempre fatiada (32 KB/frame) com spinner
 * girando: nenhum fread longo congela a tela. */
static int block_load_file_sliced(const char *name, void *buf,
                                  u32 cap, const char *etapa,
                                  int done_files, int total_files)
{
    int rc = assets_read_begin(name, buf, cap);
    if (rc != 0) return rc; /* cache hit or failure imediata */
    for (int frame = 0; frame < 1800; frame++) {
        MkdsPad pad;
        pad_input_poll(&pad); /* descarta: not advances no loading */
        diag_toggle_update(&g_diag, pad.buttons); /* L3+R3 */
        audio_poll_frame();
        char detail[192];
        snprintf(detail, sizeof(detail),
                 "%s %d/%d files | arena %u/%uKB | reading %s step %u",
                 etapa, done_files, total_files,
                 (unsigned)(g_menu_arena.used / 1024u),
                 (unsigned)(g_menu_arena.cap / 1024u),
                 name, (unsigned)assets_read_progress());
        loading_spinner_present(etapa, detail, frame);
        rc = assets_read_step(32 * 1024); /* fatia curta: RPC ao IOP
         * igual ao resto do jogo; 128 KB era suspeito de leitura
         * parcial no USB virando bloco incompleto */
        if (rc != 0) return rc;
    }
    assets_read_cancel();
    return -3; /* watchdog: leitor stuck, item absent */
}

/* Carrega o bloco inteiro do menu p/ arena exclusiva.
 * Retorna arquivos que entraram (bundles + previews). Falha de
 * um arquivo = fallback daquela tela, nunca trava o boot. */
static int menu_block_load(void)
{
    if (menu_ui_block_active() && g_menu_arena_base)
        return g_menu_block_files_ok;
    g_spinner_solid = 1;
    mb_transition_begin(assets_cache_bytes());
    /* estado limpo: bundles antigos (boot lazy), preview e
     * cache de conteudo nao atravessam p/ dentro da arena */
    preview_cancel();
    scene_free(&preview_scene);
    preview_ok = 0; preview_bytes = 0; preview_kart = -1;
    /* Quiesce do leitor fatiado global: sem isto, entrar com um
     * dono stepped ativo (musica/boot) fazia os 38 arquivos
     * falharem na hora, em silencio. */
    if (g_sl_owner) stepped_cancel(g_sl_owner);
    if (assets_read_busy()) assets_read_cancel();
    g_sl_owner = NULL;
    g_sl_frames = 0;
    menu_ui_block_release_all();
    assets_cache_clear();
    if (!g_menu_arena_base)
        g_menu_arena_base = memalign(64, MB_MENU_ARENA_BYTES);
    if (!g_menu_arena_base) {
        /* Sem arena (RAM fragmentada): volta ao caminho antigo
         * title+menu sincronos; jogo abre do mesmo jeito. */
        g_spinner_solid = 0;
        menu_ui_preload(NULL, NULL);
        mb_transition_end(MB_MENU, menu_ui_block_resident_bytes());
        return menu_ui_block_resident_count();
    }
    mb_arena_init(&g_menu_arena, g_menu_arena_base,
                  MB_MENU_ARENA_BYTES);
    for (int i = 0; i < 27; i++) {
        g_preview_arena[i] = NULL;
        g_preview_arena_bytes[i] = 0;
    }
    int total = menu_ui_block_count() + 27;
    int ok = 0, done = 0;
    for (int i = 0; i < menu_ui_block_count(); i++, done++) {
        const char *name = menu_ui_block_file(i);
        u32 cap = 0;
        void *slice = mb_arena_reserve(&g_menu_arena, 64, &cap);
        if (!slice || !name) continue;
        u32 used_before = g_menu_arena.used;
        int n = block_load_file_sliced(
            name, slice, cap, "loading menu block...",
            done, total);
        if (n <= 0) /* uma retentativa: falha transitoria de USB
                     * nao pode apagar a arte da selecao */
            n = block_load_file_sliced(
                name, slice, cap, "loading menu block...",
                done, total);
        if (n > 0 && mb_arena_commit(&g_menu_arena, slice,
                                     (u32)n) == 0 &&
            menu_ui_block_adopt(i, slice, (u32)n) == 0)
            ok++;
        else
            g_menu_arena.used = used_before; /* rollback: slice
                rejeitada not consome arena nem stays pegajosa */
    }
    for (int ki = 0; ki < 27; ki++, done++) {
        char name[64];
        snprintf(name, sizeof(name), "karts/k%02d.mk2m", ki);
        u32 cap = 0;
        void *slice = mb_arena_reserve(&g_menu_arena, 64, &cap);
        if (!slice) continue;
        if (cap > KART_BUF_SIZE) cap = KART_BUF_SIZE;
        u32 used_before = g_menu_arena.used;
        int n = block_load_file_sliced(
            name, slice, cap, "loading menu block...",
            done, total);
        if (n <= 0)
            n = block_load_file_sliced(
                name, slice, cap, "loading menu block...",
                done, total);
        /* Valida MK2M antes de adotar: bytes ruins na arena eram
         * relidos p/ sempre e o preview sumia a sessao inteira. */
        if (n > 64 && memcmp(slice, "MK2M", 4) == 0 &&
            mb_arena_commit(&g_menu_arena, slice, (u32)n) == 0) {
            g_preview_arena[ki] = (const u8 *)slice;
            g_preview_arena_bytes[ki] = n;
            ok++;
        } else
            g_menu_arena.used = used_before;
    }
    g_menu_block_files_ok = ok;
    g_menu_block_files_total = total;
    /* fonte compartilhada: garante carregada + atlas na VRAM
     * ainda no loading (nao no 1o frame do titulo). Retry: a 1a
     * tentativa pode ter sido antes da montagem USB. */
    font_retry_reset();
    (void)font_available();
    vram_reset();
    font_preupload(g_gs);
    /* previews lidos fatiados duplicaram no cache de conteudo:
     * a copia que vale e' a da arena, cache sai limpo */
    assets_cache_clear();
    /* Bloco ativo so com os essenciais da selecao residentes.
     * Antes bastavam 2 de 11: char/kart podiam ter falhado e a
     * selecao ficava sem arte/preview, sem recuperacao. Sem os
     * essenciais, cai no caminho fatiado antigo (que se recupera
     * tela a tela) mantendo o que ja esta na arena. */
    menu_ui_block_set_active(menu_ui_block_essential_resident());
    {
        char detail[192];
        snprintf(detail, sizeof(detail),
                 "menu block ready: %d/%d files arena %u/%uKB",
                 ok, total,
                 (unsigned)(g_menu_arena.used / 1024u),
                 (unsigned)(g_menu_arena.cap / 1024u));
        loading_spinner_present("loading menu block...",
                                detail, 0);
    }
    g_spinner_solid = 0;
    mb_transition_end(MB_MENU, g_menu_arena.used);
    return ok;
}

/* Residente medido do bloco da corrida (buffers + HUD +
 * cache; cenas decodificadas sao liberadas via scene_free e
 * nao entram na conta -- numero honesto, nao inflado). */
static u32 race_block_resident_bytes(void)
{
    u32 total = assets_cache_bytes() + hud_ui_resident_bytes();
    if (track_buf) total += TRACK_BUF_SIZE;
    if (race_buf) total += RACE_BUF_SIZE;
    for (int i = 0; i < RACE_KARTS; i++)
        if (kart_bufs[i]) total += KART_BUF_SIZE;
    if (driver_buf) total += DRIVER_BUF_SIZE;
    if (countdown_buf) total += COUNTDOWN_BUF_SIZE;
    if (lakitu_buf) total += LAKITU_BUF_SIZE;
    if (itembox_buf) total += 64u * 1024u;
    if (items_buf) total += 32u * 1024u;
    if (bullet_buf) total += BULLET_BUF_SIZE;
    if (track_audio_buf) total += AUDIO_BUF_SIZE;
    for (int i = 0; i < 8; i++)
        if (voice_bufs[i]) total += VOICE_BUF_SIZE;
    if (trophy_buf) total += 192u * 1024u;
    if (award_race_buf) total += RACE_BUF_SIZE;
    for (int i = 0; i < 3; i++)
        if (award_driver_bufs[i]) total += DRIVER_BUF_SIZE;
    for (int i = 0; i < MISSION_MODEL_SLOTS; i++)
        if (mission_bufs[i]) total += MISSION_MODEL_BUF;
    return total;
}

static void race_buffer_evict_mark(const char *name,
                                   AsCategory cat)
{
    int id = as_find(name, cat);
    if (id >= 0) as_mark_evicted(id);
}

/* Limpa o bloco da corrida inteiro: cenas, dados, HUD, cache
 * e TODOS os buffers brutos (free + NULL -- a alocacao e'
 * preguiçosa "if (!buf)" em cada uso, entao a proxima corrida
 * realoca limpo). Compartilhados ficam: audio_buf, manifest,
 * fonte, preview_buf/buf2. */
static void race_block_clear(void)
{
    scene_free(&track_scene);
    scene_free(&driver_scene);
    scene_free(&countdown_scene);
    scene_free(&lakitu_scene);
    scene_free(&itembox_scene);
    scene_free(&items_scene);
    scene_free(&bullet_scene);
    scene_free(&award_scene);
    scene_free(&trophy_scene);
    driver_ok = 0; countdown_ok = 0; lakitu_ok = 0; itembox_ok = 0; items_ok = 0;
    bullet_ok = 0; bullet_anim_idx = -1; bullet_anim_frames = 0;
    award_scene_ok = 0; trophy_ok = 0; award_drive_ok = 0;
    for (int i = 0; i < RACE_KARTS; i++) {
        scene_free(&kart_scenes[i]);
        kart_scene_ok[i] = 0;
    }
    for (int i = 0; i < 3; i++) {
        scene_free(&award_driver_scenes[i]);
        award_driver_ok[i] = 0;
    }
    for (int i = 0; i < MISSION_MODEL_SLOTS; i++) {
        scene_free(&mission_scenes[i]);
        mission_scene_kind[i] = 0;
    }
    mission_world_ok = 0;
    boss_ok = 0;
    race_data_free(&rd);
    race_data_free(&award_rd);
    free(award_walls); award_walls = NULL; award_wall_count = 0;
    hud_ui_release();
    assets_cache_clear();
    free(track_buf); track_buf = NULL;
    free(race_buf); race_buf = NULL;
    race_buffer_evict_mark("buffer/pista", AS_CAT_TRACK);
    race_buffer_evict_mark("buffer/race", AS_CAT_TRACK);
    for (int i = 0; i < RACE_KARTS; i++) {
        char nm[24];
        free(kart_bufs[i]); kart_bufs[i] = NULL;
        snprintf(nm, sizeof(nm), "buffer/kart%d", i);
        race_buffer_evict_mark(nm, AS_CAT_KART);
    }
    free(driver_buf); driver_buf = NULL;
    free(countdown_buf); countdown_buf = NULL;
    free(lakitu_buf); lakitu_buf = NULL;
    free(itembox_buf); itembox_buf = NULL;
    free(items_buf); items_buf = NULL;
    free(bullet_buf); bullet_buf = NULL;
    free(track_audio_buf); track_audio_buf = NULL;
    track_audio_bytes = 0;
    for (int i = 0; i < 8; i++) {
        free(voice_bufs[i]); voice_bufs[i] = NULL;
    }
    free(trophy_buf); trophy_buf = NULL;
    free(award_race_buf); award_race_buf = NULL;
    for (int i = 0; i < 3; i++) {
        free(award_driver_bufs[i]); award_driver_bufs[i] = NULL;
    }
    for (int i = 0; i < MISSION_MODEL_SLOTS; i++) {
        free(mission_bufs[i]); mission_bufs[i] = NULL;
    }
    flyover_active = 0;
    pending_voice_count = 0;
    cur_voice_count = 0;
    want_music = 0;
    cur_audio_name[0] = 0; /* music do menu recarrega fatiada */
    vram_reset();
}

/* Volta simetrica: loading bloqueante que limpa o bloco da
 * corrida e recarrega o bloco do menu antes do titulo. */
static void menu_block_reload_after_race(void)
{
    if (mb_current() == MB_MENU && menu_ui_block_active())
        return;
    g_spinner_solid = 1;
    /* upload ADPCM em voo referencia track_audio/voice bufs:
     * espera terminar (com spinner) antes de liberar */
    for (int frame = 0;
         frame < 600 && audio_status() == AUDIO_CARREGANDO;
         frame++) {
        MkdsPad pad;
        pad_input_poll(&pad);
        audio_poll_frame();
        loading_spinner_present(
            "back to menu: waiting for sound...", NULL, frame);
    }
    {
        char detail[160];
        snprintf(detail, sizeof(detail),
                 "clearing race block: freeing %uKB",
                 (unsigned)(race_block_resident_bytes() / 1024u));
        loading_spinner_present(
            "back to menu: clearing the race...", detail, 0);
    }
    race_block_clear();
    g_spinner_solid = 0;
    menu_block_load();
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
/* Frente 27: buffers SEPARADOS p/ gravar e reproduzir. Antes era
 * um so: o writer zerava o header do ghost carregado e as
 * amostras novas sobrescreviam a reproducao no meio da corrida
 * (fantasma quebrado), e o reader nunca era desenhado. */
static u8 ghost_buf[64 * 1024];       /* gravacao desta race */
static u8 ghost_play_buf[64 * 1024];  /* ghost saved, p/ reproduzir */
static GhostWriter ghost_w;
static GhostReader ghost_r;
static int ghost_track = -1, ghost_len = 0; /* ghost_play_buf valid */
static int ghost_play_ok = 0;
static u32 ghost_existing_total = 0;  /* total do ghost saved (MC) */
static float map_pts[RACE_MAX_EPOI * 2];
static float map_aspect = 0.55f;
/* Fase 15F: MapObj ESTATICOS (billboard view-rotated + escala do
 * OBJI), kind -> modelo NSBMD exato. Tabela conferida na
 * decompilacao: gMapObjectKindRows (view_frustum.c) +
 * empty_kind_data.c (Create<Kind> carrega "<model>.nsbmd" e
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
 * ("camera turning wrong while driving"). Original
 * (UpdateChaseCameraPos): olho += movimento do kart, depois
 * olho += 0x11f/4096 (~0,07) do delta ate o alvo
 * (kart - forward*dist + altura); lookAt = kart + altura,
 * Y suavizado a 0xccd/4096 (~0,8). Distancia/altura aqui
 * mantem o enquadramento atual (11/5 na nossa escala visual;
 * DS: 58/34 mundo = 3,625/2,125 modelo com kart 3,2x menor). */
static RaceCamera race_cam; /* phase 19F anti-chicote */
static int cam_state_ok = 0;
static MeshFogForce fog_force_state; /* phase 7: forcamento fog */
/* Phase 7: voice espacial do kart i (falloff/pan of the decompilacao). */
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
 * de sombra por kart (sh_<kart>.nsbmd, alpha 13/31 =
 * SHADOW_MODEL_ALPHA; e' um volume p/ o shadow do GX, nao um
 * quad plano -- nao da' p/ assar como textura). Sem sombra o
 * kart parecia flutuar ("wrong shadow"). Elipse escura no chao
 * (ground_y), alpha 13/31, encolhe e some com a altura.
 * Frente 10: borda suave (disco interno a 72% do raio com alpha
 * cheio + anel externo a 35% -- antes era um decagono duro de
 * alpha unico, recortado na TV) e footprint por kart (antes
 * 1,55x2,35 fixo p/ todos: sombra pequena demais no Tyrant/
 * Rambi e grande demais no Standard). 30 tris/sombra, 0 VRAM. */
/* Frente 41: axis_x/axis_z/normal (linhas visuais do kart)
 * deitam a sombra no plano inclinado do terreno; NULL mantem o
 * blob horizontal de sempre (MapObj/item). Centro = (px,gy,pz),
 * cantos = centro +- eixos*raio + normal*0,06. */
static void draw_blob_shadow_axes(const MeshCamera *cam, float px,
                                  float pz, float gy, float h,
                                  float yaw, float rad_x, float rad_z,
                                  const float *axis_x,
                                  const float *axis_z,
                                  const float *normal)
{
    if (h < 0.0f) h = 0.0f;
    if (h > 6.0f) return;
    float shrink = 1.0f - h * 0.08f;
    int alpha = (int)(54.0f * (1.0f - h / 6.0f));
    if (alpha < 4) return;
    float fx = -sinf(yaw), fz = -cosf(yaw);   /* front */
    float rx = cosf(yaw), rz = -sinf(yaw);    /* right */
    float focal_x = mesh_focal_x(cam);
    float focal_y = mesh_focal_y(cam);
    /* anel 0 = edge externa (radius 1), anel 1 = disco internal */
    float sx[2][11], sy[2][11];
    int iz[2][11];
    /* Frente6: cos/sin do leque sao constantes -- tabela calculada
     * 1x (mesmos valores float) em vez de 22 trig por sombra/frame
     * (ate 24 MapObj + 8 karts). */
    static float fan_cos[10], fan_sin[10];
    static int fan_ready;
    if (!fan_ready) {
        for (int i = 0; i < 10; i++) {
            float a = i * 0.6283185f;
            fan_cos[i] = cosf(a);
            fan_sin[i] = sinf(a);
        }
        fan_ready = 1;
    }
    for (int ring = 0; ring < 2; ring++) {
        float rr = ring == 0 ? 1.0f : 0.72f;
        for (int i = 0; i < 11; i++) {
            float lx = fan_cos[i % 10] * rad_x * shrink * rr;
            float lz = fan_sin[i % 10] * rad_z * shrink * rr;
            float wx, wy, wz;
            if (axis_x && axis_z && normal) {
                wx = px + axis_x[0] * lx + axis_z[0] * lz +
                     normal[0] * 0.06f;
                wy = gy + axis_x[1] * lx + axis_z[1] * lz +
                     normal[1] * 0.06f;
                wz = pz + axis_x[2] * lx + axis_z[2] * lz +
                     normal[2] * 0.06f;
            } else {
                wx = px + rx * lx + fx * lz;
                wz = pz + rz * lx + fz * lz;
                wy = gy + 0.06f;
            }
            float dx = wx - cam->pos[0], dy = wy - cam->pos[1];
            float dz = wz - cam->pos[2];
            float cz = dx * cam->fwd[0] + dy * cam->fwd[1] +
                       dz * cam->fwd[2];
            if (cz < 1.5f) return;
            float cx = dx * cam->right[0] + dy * cam->right[1] +
                       dz * cam->right[2];
            float cy = dx * cam->up[0] + dy * cam->up[1] +
                       dz * cam->up[2];
            sx[ring][i] = cam->width * 0.5f + focal_x * cx / cz;
            sy[ring][i] = cam->height * 0.5f - focal_y * cy / cz;
            iz[ring][i] = (int)(65000.0f / cz);
            if (iz[ring][i] < 1) iz[ring][i] = 1;
            if (iz[ring][i] > 64900) iz[ring][i] = 64900;
        }
    }
    /* center = average of the extremos projetados (aprox. sufficient) */
    float ccx = 0, ccy = 0;
    int ciz = 0;
    for (int i = 0; i < 10; i++) {
        ccx += sx[1][i]; ccy += sy[1][i]; ciz += iz[1][i];
    }
    ccx /= 10.0f; ccy /= 10.0f; ciz /= 10;
    u64 col = GS_SETREG_RGBAQ(0x00, 0x00, 0x00, alpha, 0);
    u64 col_edge = GS_SETREG_RGBAQ(0x00, 0x00, 0x00,
                                   (alpha * 35) / 100, 0);
    for (int i = 0; i < 10; i++) {
        gsKit_prim_triangle_3d(g_gs, ccx, ccy, ciz,
                               sx[1][i], sy[1][i], iz[1][i],
                               sx[1][i + 1], sy[1][i + 1], iz[1][i + 1],
                               col);
        gsKit_prim_triangle_3d(g_gs, sx[1][i], sy[1][i], iz[1][i],
                               sx[0][i], sy[0][i], iz[0][i],
                               sx[0][i + 1], sy[0][i + 1], iz[0][i + 1],
                               col_edge);
        gsKit_prim_triangle_3d(g_gs, sx[1][i], sy[1][i], iz[1][i],
                               sx[0][i + 1], sy[0][i + 1], iz[0][i + 1],
                               sx[1][i + 1], sy[1][i + 1], iz[1][i + 1],
                               col_edge);
    }
}


static void draw_blob_shadow(const MeshCamera *cam, float px, float pz,
                             float gy, float h, float yaw,
                             float rad_x, float rad_z)
{
    draw_blob_shadow_axes(cam, px, pz, gy, h, yaw, rad_x, rad_z,
                          NULL, NULL, NULL);
}

static void draw_kart_shadow(const MeshCamera *cam, const RaceKart *k,
                             int kart_idx)
{
    /* Footprint do modelo carregado (corpo + pneu, sem o piloto
     * E_*): bounds locais x KART_SCALE, com folga de 6%. */
    float rad_x = 1.55f, rad_z = 2.35f;
    if (kart_idx >= 0 && kart_idx < RACE_KARTS &&
        kart_scene_ok[kart_idx]) {
        Scene *sc = &kart_scenes[kart_idx];
        float ex = 0.0f, ez = 0.0f;
        for (int mi = 0; mi < sc->model_count; mi++) {
            SceneModel *sm = &sc->models[mi];
            if (sm->name[0] == 'E' && sm->name[1] == '_') continue;
            float mx = sm->mesh.bbox_max[0] - sm->mesh.bbox_min[0];
            float mz = sm->mesh.bbox_max[2] - sm->mesh.bbox_min[2];
            if (mx > ex) ex = mx;
            if (mz > ez) ez = mz;
        }
        if (ex > 0.1f && ez > 0.1f) {
            rad_x = ex * 0.5f * KART_SCALE * 1.06f;
            rad_z = ez * 0.5f * KART_SCALE * 1.06f;
            if (rad_x < 1.05f) rad_x = 1.05f;
            if (rad_x > 2.90f) rad_x = 2.90f;
            if (rad_z < 1.55f) rad_z = 1.55f;
            if (rad_z > 3.60f) rad_z = 3.60f;
        }
    }
    {
        /* frente 41: sombra deitada na rampa/banking (eixos do
         * kart inclinado), nao um disco horizontal cortando o
         * terreno. No ar, ground_y e o ultimo chao: idem. */
        float vrow[3][3];
        race_kart_visual_rows(k, vrow);
        draw_blob_shadow_axes(cam, FXF(k->pos[0]), FXF(k->pos[2]),
                              FXF(k->ground_y),
                              FXF(k->pos[1]) - FXF(k->ground_y),
                              FXF(k->yaw), rad_x, rad_z,
                              vrow[0], vrow[2], vrow[1]);
    }
}

/* Frente 4: faiscas/fogo nas rodas traseiras no drift/mini-turbo
 * (drift_fx.h: pool fixo 96, sem textura/VRAM nova, 1 primitiva
 * solida projetada por particula, mesmo caminho da sombra blob e
 * dos sprites de item). Cores pela carga existente: fumaca cinza
 * (carga 0..1) -> faisca azul (2..3) -> laranja (4, pronto p/
 * soltar) -> chama durante o mini-turbo. O mini-turbo e detectado
 * na transicao "was ready and released with boost" (mt_flame), nao
 * por boost_timer puro: cogumelo/painel/largada nao acendem, e o
 * PRB (MT com boost de item ativo) acende mesmo assim. */
static DriftFx g_drift_fx;
static int g_mt_flame[RACE_KARTS];   /* ticks of calls remaining */
static int g_drift_ready_prev[RACE_KARTS];
static u32 g_drift_fx_frame;         /* detecta race new */
/* front 7: snapshots p/ bursts (caixa/aterrissagem) */
static int g_fx_ipoi_prev[RACE_MAX_IPOI];
static int g_fx_air_prev[RACE_KARTS];
static int g_fx_air_frames_prev[RACE_KARTS];

/* Explosao visual (bob-omb/azul via fila de items.h, bomba de
 * chefe via boss.explosion_pos): burst no pool do drift_fx
 * expandindo ~18-24f ate o raio real do dano, sem textura/VRAM
 * nova. So perto do jogador (o desenho corta em cz>90); azul
 * longe na frente nao gasta o pool. Centro 0,7 acima do objeto
 * (mesma altura do burst de hit). */
static void explosion_fx_spawn(const float pos[3], float radius,
                               int blue)
{
    float dx = pos[0] - FXF(race.karts[0].pos[0]);
    float dz = pos[2] - FXF(race.karts[0].pos[2]);
    if (dx * dx + dz * dz > 75.0f * 75.0f) return;
    float c[3] = { pos[0], pos[1] + 0.7f, pos[2] };
    drift_fx_explosion(&g_drift_fx, c, radius, blue);
}

static void drift_fx_snapshot_ready(void)
{
    for (int i = 0; i < RACE_KARTS; i++) {
        const RaceKart *k = &race.karts[i];
        g_drift_ready_prev[i] = i < race.active_karts && k->drifting &&
            (k->drift_charge >= 4 ||
             (k->ai_charge_won && k->drift_frames >= 40));
        g_fx_air_prev[i] = k->airborne;
        g_fx_air_frames_prev[i] = k->air_frames;
    }
    for (int i = 0; i < RACE_MAX_IPOI; i++)
        g_fx_ipoi_prev[i] = race.ipoi_timer[i];
}

/* 1x by tick of logic, soon after o race_step. */
static void drift_fx_update_tick(void)
{
    if (race.frame < g_drift_fx_frame) { /* race new */
        drift_fx_reset(&g_drift_fx);
        memset(g_mt_flame, 0, sizeof g_mt_flame);
        memset(g_fx_ipoi_prev, 0, sizeof g_fx_ipoi_prev);
        memset(g_fx_air_prev, 0, sizeof g_fx_air_prev);
    }
    g_drift_fx_frame = race.frame;

    DriftFxEmitter em[RACE_KARTS];
    int n = race.active_karts;
    if (n > RACE_KARTS) n = RACE_KARTS;
    float px = FXF(race.karts[0].pos[0]);
    float pz = FXF(race.karts[0].pos[2]);
    for (int i = 0; i < n; i++) {
        const RaceKart *k = &race.karts[i];
        if (g_drift_ready_prev[i] && !k->drifting &&
            k->boost_timer > 0)
            g_mt_flame[i] = k->boost_timer > 90 ? 90 : k->boost_timer;
        DriftFxEmitter *e = &em[i];
        for (int a = 0; a < 3; a++) {
            e->pos[a] = FXF(k->pos[a]);
            e->vel[a] = FXF(k->vel[a]);
        }
        e->yaw = FXF(k->yaw);
        e->ground_y = FXF(k->ground_y);
        float dx = e->pos[0] - px, dz = e->pos[2] - pz;
        e->dist2 = dx * dx + dz * dz;
        /* Bot nao incrementa drift_charge (so o humano alterna o
         * volante; o MT do bot e ai_charge_won no frame 40):
         * carga efetiva derivada do tempo de drift p/ a cor
         * acompanhar (azul a partir de 24f, laranja no pronto). */
        e->charge = k->drift_charge;
        if (i != 0 && e->charge == 0 && k->drifting) {
            if (k->ai_charge_won && k->drift_frames >= 40)
                e->charge = 4;
            else if (k->drift_frames >= 24)
                e->charge = 2;
            else if (k->drift_frames >= 10)
                e->charge = 1;
        }
        e->drifting = k->drifting;
        /* chama: mini-turbo (transicao) OU boost de item/painel/
         * largada (boost_is_item) -- frente 7 completa o foguinho
         * do cogumelo que a frente 4 nao acendia */
        e->boosting = g_mt_flame[i] > 0 ||
                      (k->boost_timer > 0 && k->boost_is_item);
        e->is_player = i == 0;
        /* front 7: emissores continuos novos */
        e->speed = FXF(k->speed);
        e->dust_kind = k->airborne ? 0 : k->surface_kind;
        e->dust_variant = k->surface_variant;
        e->star = race.items.karts[i].star_timer > 0;
        e->bullet = race.items.karts[i].bullet_timer > 0;
        e->spin = k->spin_timer > 0;
        e->contact = k->contact_touch || k->kart_contact_timer > 0;
        /* vento de velocidade (frente 17): boost qualquer
         * (mini-turbo/cogumelo/painel/largada -- camera 6/7 do
         * original, aqui ao redor do kart, jogador e bots
         * perto), estrela e boost do vacuo = nivel 2; drift
         * rapido e slipstream acumulando (0x80, so jogador
         * como no original) = nivel 1. Antes so jogador em
         * boost/vacuo riscava: bot de cogumelo e drift rapido
         * nao tinham vento nenhum. */
        e->wind = drift_fx_wind_wanted(
            e->boosting || k->boost_timer > 0,
            k->drifting, e->speed, e->star,
            k->ahead.boost_frames > 0 ? 2 :
            (i == 0 && k->ahead.building) ? 1 : 0);
        e->exhaust = i == 0 && !k->drifting && !k->airborne &&
                     e->speed > 0.02f && e->speed < 0.32f;
        /* front 18: smoke of escape do rev in the start */
        if (race.countdown > 0) {
            if (i == 0)
                e->rev = k->rev_level / 4096.0f;
            else {
                int seq = 180 - race.countdown;
                float base = seq > 55 ? (seq - 55) / 90.0f : 0.0f;
                e->rev = base * (0.65f + 0.07f * (i % 5));
                if (e->rev > 1.0f) e->rev = 1.0f;
            }
        } else
            e->rev = 0.0f;
        if (g_mt_flame[i] > 0) g_mt_flame[i]--;
    }
    drift_fx_tick(&g_drift_fx, em, n);

    /* Frente 7: bursts de evento, so perto do jogador (teto por
     * burst no drift_fx_burst; pool compartilhado de 96). */
    {
        float px2 = FXF(race.karts[0].pos[0]);
        float pz2 = FXF(race.karts[0].pos[2]);
        /* box of item quebrando: ipoi_timer skips p/ 128 */
        int nb = race.data->itembox_count;
        if (nb > RACE_MAX_IPOI) nb = RACE_MAX_IPOI;
        for (int i = 0; i < nb; i++) {
            if (race.ipoi_timer[i] != 128 ||
                g_fx_ipoi_prev[i] == 128)
                continue;
            const RacePoint *box = &race.data->itembox[i];
            float bx = FXF(box->pos[0]), by = FXF(box->pos[1]);
            float bz = FXF(box->pos[2]);
            if (race.data->itembox_obji) {
                int oi = race.data->itembox_obji[i];
                if (oi >= 0 && oi < race.mapobj_count) {
                    bx = race.mapobj[oi].pos[0] / 65536.0f;
                    by = race.mapobj[oi].pos[1] / 65536.0f;
                    bz = race.mapobj[oi].pos[2] / 65536.0f;
                }
            }
            float dx = bx - px2, dz = bz - pz2;
            if (dx * dx + dz * dz >
                DRIFT_FX_BOT_RANGE * DRIFT_FX_BOT_RANGE)
                continue;
            float bp[3] = { bx, by + 0.4f, bz };
            drift_fx_burst(&g_drift_fx, DRIFT_FX_SHARD, bp, 10,
                           0.16f);
        }
        /* aterissagem: estava no ar >=10f e pousou */
        for (int i = 0; i < n; i++) {
            const RaceKart *k = &race.karts[i];
            if (!g_fx_air_prev[i] || g_fx_air_frames_prev[i] < 10 ||
                k->airborne)
                continue;
            float dx = FXF(k->pos[0]) - px2;
            float dz = FXF(k->pos[2]) - pz2;
            if (dx * dx + dz * dz >
                DRIFT_FX_BOT_RANGE * DRIFT_FX_BOT_RANGE)
                continue;
            float lp[3] = { FXF(k->pos[0]),
                            FXF(k->ground_y) + 0.25f,
                            FXF(k->pos[2]) };
            drift_fx_burst(&g_drift_fx, DRIFT_FX_DUST, lp,
                           i == 0 ? 6 : 4, 0.13f);
        }
        /* hit of item: faisca no kart atingido */
        for (int h = 0; h < race.items.hit_count; h++) {
            int v = race.items.hit_victim[h];
            if (v < 0 || v >= RACE_KARTS) continue;
            const RaceKart *k = &race.karts[v];
            float dx = FXF(k->pos[0]) - px2;
            float dz = FXF(k->pos[2]) - pz2;
            if (dx * dx + dz * dz >
                DRIFT_FX_BOT_RANGE * DRIFT_FX_BOT_RANGE)
                continue;
            float hp[3] = { FXF(k->pos[0]),
                            FXF(k->pos[1]) + 0.7f,
                            FXF(k->pos[2]) };
            drift_fx_burst(&g_drift_fx, DRIFT_FX_SPARK, hp, 6,
                           0.18f);
        }
        /* explosoes deste frame (fila de items.h: o objeto ja
         * morreu no items_step; posicao/tipo/raio vem dela).
         * O sfx segue no ITEM_EV_EXPLOSION mais abaixo. */
        for (int e = 0; e < race.items.explosion_count; e++) {
            const ItemExplosion *ex = &race.items.explosions[e];
            float ep[3] = { FXF(ex->pos[0]), FXF(ex->pos[1]),
                            FXF(ex->pos[2]) };
            explosion_fx_spawn(ep, FXF(ex->radius),
                               ex->kind == ITEM_EXPLOSION_SPINY);
        }
    }
}

/* Desenho no frame renderizado (30 Hz), depois dos karts/itens e
 * antes do HUD: z-test normal (GEQUAL) com vies p/ a borda perto,
 * igual ao sprite de item. Fumaca = sprite quadrado que cresce;
 * faisca/chama = triangulo apontando p/ cima (lingua de fogo). */
/* Frente 18: Lakitu/Jugem no mundo. Modelos do lakitu.mk2m:
 * [0]=jg_main (rosto via mat anim jg_main_pat) [1]=jg_cloud
 * [2]=lap_final [3]=lap_count (rosto lap_count_pat). Sao quads
 * billboard do original: matriz com colunas = direita da camera,
 * cima do mundo e normal p/ a camera. Ancora relativa ao kart do
 * jogador (o original so acompanha o entry kart): plaquinha a
 * frente/acima, resgate sobre o kart com linha de pesca ate ele,
 * largada ao lado da plaquinha da contagem. Balanco da nuvem/
 * corpo pela tabela de 60f do original (CreateJg: offsetY
 * sin*0x4c fx12, escala nuvem ~1,1/0,9, rotacao leve do corpo). */
static void lakitu_billboard(MeshMat34 *m, const MeshCamera *cam,
                             const float pos[3], float scale,
                             float roll)
{
    float rx = cam->right[0], rz = cam->right[2];
    float rl = sqrtf(rx * rx + rz * rz);
    if (rl < 0.001f) { rx = 1.0f; rz = 0.0f; rl = 1.0f; }
    rx /= rl; rz /= rl;
    float cr = cosf(roll), sr = sinf(roll);
    /* col0 = right (with roll), col1 = up (with roll),
     * col2 = normal horizontal p/ a camera */
    m->m[0][0] = rx * cr * scale;  m->m[1][0] = sr * scale;
    m->m[2][0] = rz * cr * scale;
    m->m[0][1] = -rx * sr * scale; m->m[1][1] = cr * scale;
    m->m[2][1] = -rz * sr * scale;
    m->m[0][2] = -rz * scale;      m->m[1][2] = 0.0f;
    m->m[2][2] = rx * scale;
    m->m[0][3] = pos[0]; m->m[1][3] = pos[1]; m->m[2][3] = pos[2];
}

static void draw_lakitu(const MeshCamera *cam, MeshStats *stats)
{
    if (!lakitu_ok || g_lakitu.state == LAKITU_OFF) return;
    const RaceKart *k = &race.karts[0];
    float yaw = FXF(k->yaw);
    float fx = -sinf(yaw), fz = -cosf(yaw);   /* front do kart */
    float rx = cosf(yaw), rz = -sinf(yaw);    /* right do kart */
    float pos[3];
    float ahead, side, up;
    switch (g_lakitu.kind) {
    case LAKITU_KIND_FOLLOW:
        ahead = 1.2f; side = 0.0f; up = 3.6f;
        break;
    case LAKITU_KIND_START:
        ahead = 8.5f; side = 3.4f; up = 3.4f;
        break;
    default: /* sign of lap */
        ahead = 7.5f; side = 1.8f; up = 3.2f;
        break;
    }
    /* balanco: periodo 60f (JG_TABLE_LENGTH) */
    float ph = (g_lakitu.frame % 60) * (6.2831853f / 60.0f);
    float bob = sinf(ph) * 0.12f;
    pos[0] = FXF(k->pos[0]) + fx * ahead + rx * side;
    pos[1] = FXF(k->pos[1]) + up + g_lakitu.height + bob;
    pos[2] = FXF(k->pos[2]) + fz * ahead + rz * side;
    float dx = pos[0] - cam->pos[0], dy = pos[1] - cam->pos[1];
    float dz = pos[2] - cam->pos[2];
    float cz = dx * cam->fwd[0] + dy * cam->fwd[1] +
               dz * cam->fwd[2];
    if (cz < 2.0f || cz > 200.0f) return;

    MeshEnv env; memset(&env, 0, sizeof(env));
    env.alpha_scale = g_lakitu.alpha / 31.0f;
    if (env.alpha_scale < 0.03f) env.alpha_scale = 0.03f; /* 0 = 1 no mesh */
    mesh_set_env(&env);
    MeshMat34 mm;
    /* nuvem (scale pulsante of the table original) */
    lakitu_billboard(&mm, cam, pos, 2.6f, 0.0f);
    mm.m[0][0] *= 1.10f + 0.06f * sinf(ph + 1.1f);
    mm.m[2][0] *= 1.10f + 0.06f * sinf(ph + 1.1f);
    mm.m[1][1] *= 0.92f + 0.06f * sinf(ph + 0.4f);
    scene_draw_model(&lakitu_scene, g_gs, 1, &mm, cam, stats);
    /* corpo with roll leve; rosto by the mat anim */
    int pi = scene_find_mat_anim(&lakitu_scene, "jg_main_pat");
    if (pi >= 0) scene_set_mat_anim(&lakitu_scene, pi, g_lakitu.face);
    lakitu_billboard(&mm, cam, pos, 2.0f, sinf(ph) * 0.05f);
    scene_draw_model(&lakitu_scene, g_gs, 0, &mm, cam, stats);
    /* sign to the lado/abaixo do corpo */
    if (g_lakitu.kind == LAKITU_KIND_LAP_FINAL ||
        g_lakitu.kind == LAKITU_KIND_LAP_COUNT) {
        float sp[3] = { pos[0] + cam->right[0] * 1.7f,
                        pos[1] - 0.9f,
                        pos[2] + cam->right[2] * 1.7f };
        if (g_lakitu.kind == LAKITU_KIND_LAP_COUNT) {
            int ci = scene_find_mat_anim(&lakitu_scene,
                                         "lap_count_pat");
            int face = g_lakitu.sign_lap - 2;
            if (face < 0) face = 0;
            if (face > 2) face = 2;
            if (ci >= 0) scene_set_mat_anim(&lakitu_scene, ci, face);
        }
        lakitu_billboard(&mm, cam, sp, 2.2f, 0.0f);
        scene_draw_model(&lakitu_scene, g_gs,
                         g_lakitu.kind == LAKITU_KIND_LAP_FINAL ? 2 : 3,
                         &mm, cam, stats);
    }
    mesh_set_env(NULL);

    /* line of pesca do resgate: of the nuvem until o kart */
    if (g_lakitu.kind == LAKITU_KIND_FOLLOW) {
        float kp[3] = { FXF(k->pos[0]), FXF(k->pos[1]) + 0.8f,
                        FXF(k->pos[2]) };
        float pts[2][3] = { {pos[0], pos[1] - 1.2f, pos[2]},
                            {kp[0], kp[1], kp[2]} };
        float sx[2], sy[2];
        int iz[2], ok = 1;
        for (int i = 0; i < 2; i++) {
            float ddx = pts[i][0] - cam->pos[0];
            float ddy = pts[i][1] - cam->pos[1];
            float ddz = pts[i][2] - cam->pos[2];
            float czz = ddx * cam->fwd[0] + ddy * cam->fwd[1] +
                        ddz * cam->fwd[2];
            if (czz < 1.5f) { ok = 0; break; }
            float cxx = ddx * cam->right[0] + ddy * cam->right[1] +
                        ddz * cam->right[2];
            float cyy = ddx * cam->up[0] + ddy * cam->up[1] +
                        ddz * cam->up[2];
            sx[i] = cam->width * 0.5f +
                    mesh_focal_x(cam) * cxx / czz;
            sy[i] = cam->height * 0.5f -
                    mesh_focal_y(cam) * cyy / czz;
            iz[i] = (int)(65000.0f / czz);
            if (iz[i] > 64900) iz[i] = 64900;
        }
        if (ok)
            gsKit_prim_line_3d(g_gs, sx[0], sy[0], iz[0],
                               sx[1], sy[1], iz[1],
                               GS_SETREG_RGBAQ(0xE8, 0xE8, 0xE8,
                                               0x80, 0));
    }
}

static void draw_drift_fx(const MeshCamera *cam)
{
    float focal_x = mesh_focal_x(cam);
    float focal_y = mesh_focal_y(cam);
    for (int i = 0; i < DRIFT_FX_POOL; i++) {
        const DriftFxParticle *pt = &g_drift_fx.pool[i];
        if (!pt->life) continue;
        float dx = pt->pos[0] - cam->pos[0];
        float dy = pt->pos[1] - cam->pos[1];
        float dz = pt->pos[2] - cam->pos[2];
        float cz = dx * cam->fwd[0] + dy * cam->fwd[1] +
                   dz * cam->fwd[2];
        if (cz < 1.5f || cz > 90.0f) continue;
        float cx = dx * cam->right[0] + dy * cam->right[1] +
                   dz * cam->right[2];
        if (cx > cz * 1.3f || cx < -cz * 1.3f) continue;
        float cyv = dx * cam->up[0] + dy * cam->up[1] +
                    dz * cam->up[2];
        float sx = cam->width * 0.5f + focal_x * cx / cz;
        float syv = cam->height * 0.5f - focal_y * cyv / cz;
        float size = pt->size;
        if ((pt->stage == DRIFT_FX_SMOKE ||
             pt->stage == DRIFT_FX_DUST ||
             pt->stage == DRIFT_FX_EXHAUST) && pt->max_life)
            size *= 1.0f + 0.9f * (1.0f - (float)pt->life /
                                               pt->max_life);
        float sz = focal_y * size / cz;
        if (sz < 1.5f) sz = 1.5f;
        if (sz > 26.0f) sz = 26.0f;
        float szx = sz * focal_x / focal_y;
        float czb = cz - size;
        if (czb < 1.0f) czb = 1.0f;
        int iz = (int)(65000.0f / czb);
        if (iz < 1) iz = 1;
        if (iz > 64900) iz = 64900;
        unsigned char rgba[4];
        drift_fx_color(pt, rgba);
        u64 col = GS_SETREG_RGBAQ(rgba[0], rgba[1], rgba[2],
                                  rgba[3], 0);
        if (pt->stage == DRIFT_FX_WIND)
            /* risk of wind: sprite well alongado e fino */
            gsKit_prim_sprite(g_gs, sx - szx * 3.2f, syv - sz * 0.32f,
                              sx + szx * 3.2f, syv + sz * 0.32f,
                              iz, col);
        else if (pt->stage == DRIFT_FX_SMOKE ||
                 pt->stage == DRIFT_FX_DUST ||
                 pt->stage == DRIFT_FX_SPLASH ||
                 pt->stage == DRIFT_FX_EXHAUST)
            gsKit_prim_sprite(g_gs, sx - szx, syv - sz,
                              sx + szx, syv + sz, iz, col);
        else
            gsKit_prim_triangle_3d(g_gs, sx, syv - sz * 1.5f, iz,
                                   sx - szx, syv + sz * 0.7f, iz,
                                   sx + szx, syv + sz * 0.7f, iz,
                                   col);
    }
}

/* Fase 18: sombras blob dos MapObj (mesmo caminho/alpha da do
 * kart, sem VRAM nova). Raio do extent de colisao (modelo),
 * clamp; exclui caixa/plataforma/agua/sol e shape 0 sem extent.
 * Correcao2 (corte seguro de desempenho): cull 180->120 e teto
 * 48->24 blobs/frame (cada blob = 1 race_ground + 10
 * primitivas GIF). Perto o visual e' identico; some so sombra
 * longe/pequena. Chao via KCL sob o objeto. */
static void draw_mapobj_shadows(const MeshCamera *cam)
{
    int drawn = 0;
    for (int i = 0; i < race.mapobj_count && drawn < 24; i++) {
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
        if (dx * dx + dz * dz > 120.0f * 120.0f) continue;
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
/* Kind 423 poo_pat frame per instance (-1 = not the poo part):
 * 0 short (race states 1/2, and 3 wait-tall which follows
 * lower-short), 1 tall (states 4/5/6), as DrawCoverPooHole sets
 * the NSBTP frame by state. draw_state_mapobjs splits kind 423
 * by this so moles in different phases keep their own frame. */
static signed char state_poo_frame[768];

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
    state_poo_frame[*n] = -1;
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
            /* 4 pneus (offsets VehicleKindInfo, fx12 world) */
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
            /* poste + corrente until o center */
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
            /* Original DrawCoverPooHole draws the poo in every
             * state except WAIT_SHORT (race state 0), even while
             * poo_h is still below the hole (short peek: the mole
             * body fills the hole under the cover). The old
             * poo_h > 0 gate only showed it in the tall phase. */
            if (mo->state != 0) {
                int before = n;
                state_push(mo->kind, x, y + poo_h, z, 0.0f,
                           mo->rot_deg[1], 0.0f, mo->scale[0],
                           mo->scale[1], mo->scale[2], 1,
                           mo->alpha, 1, &n);
                if (n > before)
                    state_poo_frame[before] =
                        (mo->state >= 4 && mo->state <= 6) ? 1 : 0;
            }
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
        case 431: { /* fireball2: elementos of the aneis */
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
        case 434: { /* sanbo/Pokey: 3 corpos + cabeca */
            if (mo->state == 2) {
                /* espalhado (DrawSanbo SCATTERED): pecas in the
                 * positions proprias turning in Z */
                for (int p = 0; p < 4; p++) {
                    if (mo->piece_pos[p][1] <= 0) continue;
                    float sc = mo->scale[0];
                    state_push(mo->kind,
                        mo->piece_pos[p][0] / 65536.0f,
                        mo->piece_pos[p][1] / 65536.0f + 0.625f,
                        mo->piece_pos[p][2] / 65536.0f, 0.0f,
                        mo->rot_deg[1],
                        mo->piece_rot[p] * (360.0f / 65536.0f),
                        sc, sc, sc, p == 3 ? 1 : 0, mo->alpha, 1,
                        &n);
                }
                break;
            }
            int pieces = mo->aux[1];
            if (pieces < 0) pieces = 0;
            if (pieces > 4) pieces = 4;
            for (int p = 0; p < pieces; p++) {
                float sc = mo->scale[0];
                if (mo->state == 3 && p == pieces - 1)
                    sc *= mo->aux_f[0] > 0.05f ? mo->aux_f[0] : 0.05f;
                /* balanco por peca com atraso p*20f (mWobbleDelay-
                 * Timer = p*0x14) e rotacao cumulativa da pilha
                 * (DrawSanbo STANDING: RotZ acumula na matriz) */
                float wob = sinf((mo->aux[3] - p * 20 * 0x2d8) *
                                 (6.2831853f / 65536.0f));
                state_push(mo->kind,
                           x + wob * 0.08f * p,
                           y + 0.625f + p * 1.25f, z, 0.0f,
                           mo->rot_deg[1], wob * (p + 1) * 2.5f,
                           sc, sc, sc, p == 3 ? 1 : 0, mo->alpha, 1,
                           &n);
            }
            break;
        }
        case 303: /* cano: idle=pipe1, tumble=pipe2 turning
                   * (DrawEarthenPipe) */
            state_push(mo->kind, x, y, z, 0.0f, mo->rot_deg[1],
                       mo->rot_deg[2], mo->scale[0], mo->scale[1],
                       mo->scale[2], mo->state != 0 ? 1 : 0,
                       mo->alpha, 1, &n);
            break;
        case 420: /* chama: origem do modelo no topo (bbox
                   * y -10..0); DrawMkdEfBurner translada
                   * extent.y>>4 -> origem na linha do OBJI */
            state_push(mo->kind, x,
                       (mo->pos[1] + mo->extent[1]) / 65536.0f, z,
                       0.0f, mo->rot_deg[1], 0.0f, mo->scale[0],
                       mo->scale[1], mo->scale[2], 0, mo->alpha, 1,
                       &n);
            break;
        case 429: /* sol: angulos do offset visual p/ scene */
            state_push_mo(mo, 0, &n);
            if (n > 0) {
                state_inst[n - 1].settings[0] =
                    (s16)(mo->aux[0] >> 8);
                state_inst[n - 1].settings[1] =
                    (s16)(mo->aux[1] >> 8);
            }
            break;
        case 204: /* bridge: frame NSBCA = |angle|*2 */
            state_push_mo(mo, 0, &n);
            if (n > 0)
                state_inst[n - 1].settings[0] =
                    (s16)(-mo->aux_f[0] * 2.0f + 0.5f);
            break;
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
    /* agrupa by kind (list curta; selection simple) */
    for (int i = 0; i < n; i++) {
        int kind = state_kind_of[i];
        int seen = 0;
        for (int j = 0; j < i; j++)
            if (state_kind_of[j] == kind) { seen = 1; break; }
        if (seen) continue;
        /* junta instancias do kind no start of a buffer local */
        static SceneMapObjInstance buf[256];
        if (kind == 423) {
            /* poo_pat is state-driven, not a free-running cycle:
             * draw cover/hole + short-frame poos, then tall-frame
             * poos, setting the shared mat anim before each group
             * (the generic cycle in the render loop skips it). */
            int pi = scene_find_mat_anim(&track_scene, "poo_pat");
            for (int fr = 0; fr <= 1; fr++) {
                int m = 0;
                for (int j = i; j < n && m < 256; j++)
                    if (state_kind_of[j] == kind &&
                        (state_poo_frame[j] == fr ||
                         (fr == 0 && state_poo_frame[j] < 0)))
                        buf[m++] = state_inst[j];
                if (!m) continue;
                if (pi >= 0)
                    scene_set_mat_anim(&track_scene, pi, fr);
                scene_draw_mapobj_kind(&track_scene, g_gs, cam,
                                       stats, kind, buf, m,
                                       (int)race.mapobj_frame);
            }
            continue;
        }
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
     * 101 ia p/ a lista de "trees" -- 101 e' a caixa de item,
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

/* Mounts a race current (cfg + track) e goes p/ a intro. */
static int start_race(int kind, int track)
{
    race_kind = kind; race_track = track;
    chars[0] = cfg.character;
    int next = 0;
    for (int i = 1; i < 8; i++) {
        do { next = (next + 1) % 12; } while (next == cfg.character);
        chars[i] = next;
    }
    /* Boss of mission (column 9): flyover SEQ14 no original. */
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
         * nada" ("only Figure-8 works"). */
        const char *msg = assets_last_missing();
        if (!msg[0])
            msg = "track assets not found - regenerate";
        MkdsPad ep;
        g_spinner_solid = 1; /* menu released: without hud_draw_boot */
        g_spinner_force_text = 1; /* error acionavel: always visible */
        do {
            pad_input_poll(&ep);
            loading_spinner_present(msg, "press X or START", 0);
        } while (!(ep.pressed & (PAD_CIRCLE | PAD_START)));
        g_spinner_force_text = 0;
        g_spinner_solid = 0;
        /* A portinha ja limpou o bloco do menu: recarrega ele
         * (limpando o resto da corrida) antes de voltar p/ a
         * tela de selecao, senao o menu volta sem arte. */
        menu_block_reload_after_race();
        return 0;
    }
    /* Mirror geometrico (fase 6 etapa A): espelha colisao/waypoints/
     * checkpoints/objetos/spawn em X; desenho da pista com diag(-1,1,1),
     * minimapa espelhado via rd, direcao normal (sem inverter steer). */
    /* Correcao2: R11 cobre mapa/race_start/ghost/missao (CPU +
     * leituras restantes); HUD ja subiu no R8, antes do audio. */
    g_race_loading = 1;
    assets_set_pulse_cb(race_pulse_cb, NULL);
    race_stage(11, "map, start and mode", NULL);
    if (cfg.mirror) race_data_mirror_x(&rd);
    mesh_fog_force_init(&fog_force_state, rd.course_id);
    build_map_and_trees();
    cam_state_ok = 0; /* chase recomeca behind do kart (phase 15F) */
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
    /* Frente 19: fim sem depender do jogador (race.c). GP/VS
     * campo; VS Win Count vencedor; TT/Battle/missao fim
     * proprio (player_finished/battle_tick/mission_tick). */
    race.end_rule = cfg.mode == MENU_MODE_GRAND_PRIX
                        ? RACE_END_FIELD
                    : cfg.mode == MENU_MODE_VS
                        ? (vs_active &&
                           vs.rules.rule == F6_VS_RULE_WIN
                               ? RACE_END_WINNER : RACE_END_FIELD)
                        : RACE_END_NONE;
    if (cfg.mode == MENU_MODE_VS && vs_active) {
        race.active_karts = f6_vs_bot_count(&vs) + 1;
        race.cc = vs.rules.cc;
    }
    race.item_table = cfg.mode == MENU_MODE_VS ? ITEM_TABLE_VS
        : cfg.mode == MENU_MODE_BATTLE
            ? (cfg.battle_kind ? ITEM_TABLE_SHINE : ITEM_TABLE_BALLOON)
            : ITEM_TABLE_GP;
    race.cc = cfg.cc_value;
    /* Frente 27: Baby Park = 5 voltas tambem no GP/VS (antes so
     * no TT; GP/VS corriam 3). Battle/missao sobrescrevem abaixo. */
    if (kind == 0 && rd.course_id == 9) race.laps = 5;
    race.param_row = 0;
    /* Identidade fisica = linhas DS (kartIndex/personagem enum),
     * nao indices do menu: kartphysicalparam/charphysicalparam
     * vem crus da ROM nessa ordem (conversor nao reordena), igual
     * ao header do ghost. Antes cfg.kart/chars[i] (ordem do menu)
     * caiam na linha de outro personagem/kart. Bots: slot 1
     * (tematico do proprio personagem, como o modelo carregado). */
    race_set_kart_identity(&race, 0,
                           kart_map_ds_kart_index(cfg.character,
                                                  cfg.kart % 3),
                           kart_map_ds_char[kart_map_clamp_char(cfg.character)]);
    for (int i = 1; i < RACE_KARTS; i++)
        race_set_kart_identity(&race, i,
                               kart_map_ds_kart_index(chars[i], 1),
                               kart_map_ds_char[kart_map_clamp_char(chars[i])]);
    /* Frente 17: variante a/b/c p/ roleta (GetKartVariant do
     * original; PickItem: variante b divide peso de indice>=9
     * por 4, variante c multiplica por 3 -- estrela inclusa).
     * item_variant nunca era setado: todo mundo sorteava como
     * variante a, entao kart c nunca ganhava o x3 da estrela.
     * Bots usam o slot 1 (tematico), igual ao modelo/identidade
     * acima; a variante real do slot vem de kart_map_variant. */
    race.karts[0].item_variant =
        kart_map_variant[kart_map_clamp_char(cfg.character)]
                        [kart_map_clamp_slot(cfg.kart % 3)];
    for (int i = 1; i < RACE_KARTS; i++)
        race.karts[i].item_variant =
            kart_map_variant[kart_map_clamp_char(chars[i])][1];
    /* Frente 17: seed da roleta. race_start fixa 0x4D4B4453 em
     * toda corrida: a sequencia de sorteios repetia igual a
     * cada largada (com o mesmo padrao de posicao/caixas, o
     * mesmo item sempre -- estrela podia simplesmente nunca
     * cair). Original: seed do tick do sistema (race_score.c
     * da decompilacao; so missao/Wi-Fi/TT usam seed fixa).
     * TT nao tem itens e missao usa linha forcada: mantem. */
    if (cfg.mode != MENU_MODE_TIME_TRIAL &&
        cfg.mode != MENU_MODE_MISSION)
        race.items.rng ^= (u32)GetTimerSystemTime() * 2654435761u;
    if (cfg.mode == MENU_MODE_TIME_TRIAL) {
        race.active_karts = 1;
        race.items_enabled = 0;
        /* Baby Park = 5 laps (course_id 9), as no original */
        race.laps = rd.course_id == 9 ? 5 : 3;
        tt_init(&tt, track, race.laps);
        /* TT original: spawn KTPS (not grid) + 3 cogumelos */
        race_place_kart_at_spawn(&race, 0);
        race_set_time_trial_mushrooms(&race, 0, 3);
        ghost_writer_init(&ghost_w, ghost_buf, sizeof(ghost_buf), track);
        /* Frente 27: ghost salvo vai p/ o buffer de reproducao
         * (ghost_play_buf), nunca p/ o de gravacao. Recarrega do
         * MC a cada TT: o que vale e o melhor tempo salvo, nao o
         * da corrida anterior nesta sessao. */
        ghost_play_ok = 0;
        ghost_existing_total = 0;
        {
            char fn[40];
            static u8 mc_buf[64 * 1024 + 64];
            if (ghost_mc_filename(track, fn, sizeof(fn)) == 0) {
                int n = ghost_mc_load_file(fn, mc_buf, sizeof(mc_buf));
                const u8 *blob; u32 blob_len, saved_total = 0;
                if (n > 0 && ghost_mc_unpack(mc_buf, (u32)n, NULL,
                                             &saved_total,
                                             NULL, NULL, NULL,
                                             &blob, &blob_len) == 0 &&
                    blob_len <= sizeof(ghost_play_buf)) {
                    memcpy(ghost_play_buf, blob, blob_len);
                    ghost_len = (int)blob_len;
                    ghost_track = track;
                    ghost_existing_total = saved_total;
                }
            }
        }
        if (ghost_track == track && ghost_len > 0)
            ghost_play_ok = ghost_reader_init(&ghost_r, ghost_play_buf,
                                              ghost_len) == 0;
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
        /* Frente 27: sem relogio total (original: Balloon sem
         * countdown; Shine vive dos periodos 60 s/30 s). Antes
         * os dois acabavam em 180 s - e o relogio ja corria na
         * contagem de largada. */
        battle_init(&battle,
                    cfg.battle_kind ? BATTLE_SHINE : BATTLE_BALLOON,
                    8, -1);
        /* Pontos de Shine da arena (OBJI 107): ativos = Shines no
         * chao. Arena com menos de 9 pontos: total = pontos. */
        shine_slot_count = 0;
        shine_slot_next = 0;
        for (int i = 0; i < rd.obji_count &&
             shine_slot_count < SHINE_SLOTS_MAX; i++) {
            if (rd.obji[i].id != 107) continue;
            shine_slot_obji[shine_slot_count] = i;
            shine_slot_active[shine_slot_count] =
                shine_slot_count < BATTLE_SHINE_TOTAL;
            shine_slot_count++;
        }
        if (battle.kind == BATTLE_SHINE &&
            shine_slot_count < battle.shines_ground)
            battle.shines_ground = shine_slot_count;
        for (int i = 0; i < shine_slot_count; i++)
            if (shine_slot_obji[i] < race.mapobj_count)
                race.mapobj[shine_slot_obji[i]].visible =
                    battle.kind == BATTLE_SHINE &&
                    shine_slot_active[i];
    } else if (cfg.mode == MENU_MODE_MISSION) {
        mission_init(&mission, cfg.cup + 1, cfg.track);
        mission_drifts = 0; mission_items = 0;
        /* phase 6: objects of the mission (missions/mrNN.mk2o) */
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
        mission_models_load(); /* phase 7: models 3D no world */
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
                    /* phase 9: PATH/POIT do group do boss (MK2O v2) */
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
        /* Frente 27: missao e solo (ou 1 rival), como no
         * original. Antes os 7 bots corriam junto em toda
         * missao de pista: colidiam, pegavam item e contavam
         * acerto de casco como objetivo. Chefe de corrida
         * (kind 6 na coluna do chefe, sem rival kart) mantem os
         * bots: o oponente e o chefe MapObj, que ainda nao
         * corre - sem bots a missao fecharia sozinha. */
        if (mission.def.rival_character >= 0)
            race.active_karts = 2;
        else if (!(mission.def.is_boss &&
                   mission.def.kind_orig == 6))
            race.active_karts = 1;
        /* Voltas por kind: 2 (voltas no tempo), 4 (mini-turbos
         * em 1 volta) e 6 rival (chegar antes em 1 volta) sao
         * de 1 volta; contagem (0/1/3/5/7) nao acaba por volta
         * - so por objetivo ou timeout. */
        if (mission.def.kind_orig == 2 ||
            mission.def.kind_orig == 4 ||
            (mission.def.kind_orig == 6 &&
             mission.def.rival_character >= 0))
            race.laps = 1;
        else if (mission.def.kind_orig != 6)
            race.laps = 99;
    }
    prev_countdown = race.countdown;
    finish_wait = 0;
    intro_frame = 0;
    /* R12: carga terminou; se a foto parar aqui, a trava e' no
     * 1o desenho da intro/corrida, nao no carregamento. */
    race_stage(12, "ready: race intro", NULL);
    g_race_loading = 0;
    assets_set_pulse_cb(NULL, NULL);
    /* Portinha concluida: bloco da corrida residente, menu
     * fora da RAM. Registra p/ diag de vazamento na volta. */
    mb_transition_end(MB_RACE, race_block_resident_bytes());
    pause_menu_init(&g_pause);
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

/* Race finished: registra modo/save e shows resultados. */
static void race_finished(void)
{
    int order[8];
    finish_order(order);
    MenuResultEntry entries[8];
    memset(entries, 0, sizeof(entries));
    int player_idx = 0, trophy = 0;
    audio_music_stop();
    audio_engine(0, 0);
    audio_sfx_loop(AUDIO_CH_STAR, "sfx_star_music", 0, 0);
    audio_sfx_loop(AUDIO_CH_BLOOPER, "sfx_blooper_loop", 0, 0);
    audio_sfx_loop(AUDIO_CH_SHELL, "sfx_shell_green", 0, 0);
    audio_sfx_loop(AUDIO_CH_ORBIT, "sfx_orbit1", 0, 0);
    audio_sfx_loop(AUDIO_CH_DRIFT, "sfx_drift_ready", 0, 0);
    if (cfg.mode == MENU_MODE_BATTLE)
        audio_voice(chars[0], order[0] == 0 ? 12 : 13, 100);

    if (cfg.mode == MENU_MODE_GRAND_PRIX && gp_active) {
        int engine = cfg.cc_value == 50 ? 0 : cfg.cc_value == 100 ? 1 : 2;
        gp_record_race_score(&gp, order, race_gp_score(&race, engine));
        int standings[8];
        gp_standings(&gp, standings);
        /* Frente 12: classificacao acumulada com chegada e
         * pontos desta corrida (+N) e total da copa. */
        MenuResultInfo info;
        memset(&info, 0, sizeof(info));
        info.kind = MENU_RESULT_GP;
        info.race_index = gp.race_index;
        info.race_total = MODE_CUP_TRACKS;
        info.series_done = gp.done;
        info.grade = gp.done ? gp_grade(&gp) : -1;
        for (int i = 0; i < 8; i++) {
            int k = standings[i];
            entries[i].character = chars[k];
            entries[i].points = gp.points[k];
            entries[i].total_ms = race.karts[k].finished
                ? race.karts[k].finish_frame * 1000 / 60
                : race.karts[k].dnf
                    ? race.karts[k].dnf_est_frame * 1000 / 60 : 0;
            entries[i].race_points = gp.last_points[k];
            entries[i].race_position = gp.last_position[k];
            entries[i].wins = gp.wins[k];
            if (k == 0) player_idx = i;
        }
        if (gp.done) {
            trophy = gp_trophy(&gp, 0);
            int cc = cfg.cc;
            if (trophy > save.trophy[cc][cfg.cup])
                save.trophy[cc][cfg.cup] = trophy;
            int stars = gp_stars(&gp, 0);
            if (stars > save.stars[cc][cfg.cup])
                save.stars[cc][cfg.cup] = stars;
            /* desbloqueios exatos (phase 6) of the matrix of trophies */
            {
                u8 gold[4][8], trop[4][8];
                for (int a = 0; a < 4; a++)
                    for (int b = 0; b < 8; b++) {
                        gold[a][b] = save.trophy[a][b] == 3;
                        trop[a][b] = save.trophy[a][b] >= 1;
                    }
                /* Frente 25: copas POR cilindrada + personagens
                 * + Mirror + nivel de karts, sem re-trancar.
                 * Antes a mascara unica era sobrescrita pela
                 * classe recem-jogada (abrir Star no 50cc e
                 * terminar copa no 100cc re-trancava a Star). */
                save_recompute_unlocks(&save);
                award_pending_credits = f6_staff_roll_kind(
                    gold, trop, cc, cfg.cup, player_idx + 1);
            }
            save_mc_store(&save);
            gp_active = 0;
            if (trophy >= 1) {
                /* cerimonia 3D (phase 6) before of the results */
                award_order[0] = standings[0];
                award_order[1] = standings[1];
                award_order[2] = standings[2];
                award_trophy = trophy;
                award_frame = 0;
                award_load(cfg.cup, trophy); /* phase 7: scene Award */
                menu_show_results_info(&menu, entries, 8, player_idx,
                                       trophy, &info);
                app = ST_AWARD;
                preview_kart = -1; preview_cancel();
                return;
            }
        }
        menu_show_results_info(&menu, entries, 8, player_idx,
                               trophy, &info);
    } else if (cfg.mode == MENU_MODE_TIME_TRIAL) {
        u32 total = race.player_finish_frame;
        /* Frente 27: writer em buffer proprio; ghost_len e' o do
         * buffer de reproducao e nao pode ser sobrescrito aqui. */
        int new_ghost_len = (int)ghost_writer_finish(&ghost_w, total);
        u32 lap_ms = tt.best_lap_frames * 1000 / 60;
        u32 tot_ms = total * 1000 / 60;
        /* New record BEFORE of gravar (first time account). */
        int tt_new_lap = !save.best_lap_ms[race_track] ||
                         lap_ms < save.best_lap_ms[race_track];
        int tt_new_total = !save.best_total_ms[race_track] ||
                           tot_ms < save.best_total_ms[race_track];
        /* Frente 25: ghost so substitui o salvo se o total
         * melhorar. Antes TODA corrida TT sobrescrevia o ghost
         * do Memory Card, mesmo pior que o recorde. */
        if (tt_new_total) {   /* grava no MC (format modes.h) */
            char fn[40];
            static u8 mc_buf[64 * 1024 + 64];
            if (ghost_mc_filename(race_track, fn, sizeof(fn)) == 0) {
                int n = ghost_mc_pack(mc_buf, sizeof(mc_buf), ghost_buf,
                                      (u32)new_ghost_len, cfg.character,
                                      cfg.kart, tt.best_lap_frames);
                if (n > 0) ghost_mc_store_file(fn, mc_buf, (u32)n);
            }
            ghost_existing_total = total;
        }
        /* (o original marca recorde se entra no top 5; aqui o
         * save so guarda o melhor tempo - adaptacao no menu.h) */
        if (tt_new_lap)
            save.best_lap_ms[race_track] = lap_ms;
        if (tt_new_total) {
            save.best_total_ms[race_track] = tot_ms;
            save.tt_char[race_track] = cfg.character;
            save.tt_kart[race_track] = cfg.kart;
        }
        if (tt_new_lap || tt_new_total)
            save_mc_store(&save);
        entries[0].character = cfg.character;
        entries[0].points = 0;
        entries[0].total_ms = tot_ms;
        menu_show_tt_result(&menu, entries, 1, 0,
                            tt_new_total, tt_new_lap, lap_ms);
    } else if (cfg.mode == MENU_MODE_BATTLE) {
        /* Frente 12: Battle nao tem pontos de corrida; a ordem
         * e a de battle_standings (vivos, baloes/Shines,
         * estouros) e a linha mostra baloes/Shine, nao "pts"
         * inventados. Frente 27: Shine e contagem, nao tempo. */
        int standings[8];
        battle_standings(&battle, standings);
        MenuResultInfo info;
        memset(&info, 0, sizeof(info));
        info.kind = MENU_RESULT_BATTLE;
        info.battle_kind = cfg.battle_kind ? 1 : 0;
        info.grade = -1;
        info.series_done = 1;
        for (int i = 0; i < 8; i++) {
            int k = standings[i];
            entries[i].character = chars[k];
            entries[i].points = cfg.battle_kind ? battle.score[k]
                                                : battle.balloons[k];
            entries[i].total_ms = 0;
            entries[i].race_points = battle.reserve[k];
            entries[i].race_position = battle.alive[k] ? 1 : 0;
            entries[i].wins = battle.score[k];
            if (k == 0) player_idx = i;
        }
        menu_show_results_info(&menu, entries, 8, player_idx, 0,
                               &info);
    } else if (cfg.mode == MENU_MODE_MISSION) {
        mission.elapsed_frames = race.frame;
        mission_finish_race(&mission, race.karts[0].position);
        int stars = mission.stars;
        int idx = cfg.cup * 9 + cfg.track;
        /* Phase 13: note previous p/ o piscar of new record
         * (ler before of atualizar o slot). */
        int prev_grade =
            menu_mission_grade_from_save(save.mission_rank[idx]);
        /* slot guarda grade-1 (1..6); 6 = estrela. Frente 25:
         * so grava no MC se a nota melhorar. */
        if (mission.grade - 1 > save.mission_rank[idx]) {
            save.mission_rank[idx] = (u8)(mission.grade - 1);
            save_mc_store(&save);
        }
        entries[0].character = cfg.character;
        entries[0].points = stars;
        entries[0].total_ms = race.player_finish_frame * 1000 / 60;
        menu_show_mission_result_ex(&menu, entries, 1, 0,
                                    mission.grade, mission.score,
                                    prev_grade);
    } else { /* VS: series complete phase 6 */
        if (vs_active) f6_vs_record_race(&vs, order);
        /* Frente 12: classificacao acumulada da serie (antes a
         * lista era a ordem de chegada com o total ao lado, sem
         * os pontos da corrida), so karts ativos (sem CPU nao
         * lista 7 bots parados) e total das equipes. */
        MenuResultInfo info;
        memset(&info, 0, sizeof(info));
        info.kind = MENU_RESULT_VS;
        info.grade = -1;
        int count = 8;
        if (vs_active) {
            int standings[8];
            count = f6_vs_standings(&vs, standings);
            info.race_index = vs.race_index;
            info.race_total = vs.rules.rule == F6_VS_RULE_RACE
                                  ? vs.rules.rule_count : 0;
            info.series_done = vs.done;
            info.teams = vs.rules.teams != F6_VS_TEAMS_OFF;
            info.team_points[0] = vs.team_points[0];
            info.team_points[1] = vs.team_points[1];
            info.team_wins[0] = vs.team_wins[0];
            info.team_wins[1] = vs.team_wins[1];
            info.show_wins = vs.rules.rule == F6_VS_RULE_WIN;
            for (int i = 0; i < count; i++) {
                int k = standings[i];
                entries[i].character = chars[k];
                entries[i].points = vs.points[k];
                entries[i].total_ms = race.karts[k].finished
                    ? race.karts[k].finish_frame * 1000 / 60
                    : race.karts[k].dnf
                        ? race.karts[k].dnf_est_frame * 1000 / 60
                        : 0;
                entries[i].race_points = vs.last_points[k];
                entries[i].race_position = vs.last_position[k];
                entries[i].wins = vs.wins[k];
                if (k == 0) player_idx = i;
            }
        } else {
            for (int i = 0; i < 8; i++) {
                entries[i].character = chars[order[i]];
                entries[i].points = gp_points_for_position(i + 1);
                entries[i].total_ms = race.karts[order[i]].finished
                    ? race.karts[order[i]].finish_frame * 1000 / 60
                    : race.karts[order[i]].dnf
                        ? race.karts[order[i]].dnf_est_frame
                              * 1000 / 60 : 0;
                entries[i].race_points = entries[i].points;
                entries[i].race_position = i + 1;
                entries[i].wins = i == 0;
                if (order[i] == 0) player_idx = i;
            }
        }
        menu_show_results_info(&menu, entries, count, player_idx, 0,
                               &info);
    }
    app = ST_MENU;
    preview_kart = -1; preview_cancel(); /* VRAM resetada p/ race */
}

/* Blocos de memoria: loading COMPLETO antes do titulo.
 * Substitui o streaming antigo (so title+menu no boot, resto
 * sob demanda com teto de 4 bundles): agora o bloco inteiro
 * do menu entra na arena exclusiva com spinner, e navegar
 * nao rele do pendrive. So avanca p/ o titulo com o bloco
 * carregado (arquivo que faltar vira fallback daquela tela). */
static void boot_preload(void)
{
    menu_block_load();
}

int main(int argc, char *argv[])
{
    /* Fase 14 frente F (fase 13: "freeze when opening the game"): cada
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
    as_init();
    mb_init();
    assets_init(argv0);
    assets_set_progress_cb(boot_progress_cb, NULL);

    g_gs = init_gs();
    boot_blue(g_gs); /* blue = before of fonte/UI/modulos IOP */
    load_iop_modules();
    g_font = gsKit_init_fontm();
    gsKit_fontm_upload(g_gs, g_font);
    g_font->Spacing = 0.58f;
    g_font->Align = GSKIT_FALIGN_LEFT;
    logo_present(); /* soon before of qualquer I/O */
    /* 1o hud_draw_boot: loads font.mk2f + ui/menu.mk2u. */
    boot_present(g_gs, g_font, "starting controller...");
    pad_input_init();

    boot_present(g_gs, g_font, "reading Memory Card save...");
    save_defaults(&save);
    save_mc_init();
    (void)save_mc_load(&save); /* timeout internal: never freeze */
    save_recompute_unlocks(&save); /* all unlocked even without save */
    menu_init(&menu, &save);

    /* Streaming: pista/race/karts da corrida nascem na primeira
     * corrida (ensure_race_buffers). No titulo ficam so audio do
     * menu, manifest e os 2 buffers de preview. */
    audio_buf = memalign(64, AUDIO_BUF_SIZE);
    if (audio_buf)
        as_mark_resident(as_register("buffer/audio", AS_CAT_AUDIO),
                         AUDIO_BUF_SIZE);
    else as_note_alloc_failure();
    manifest_buf = memalign(64, MANIFEST_SIZE);
    preview_buf = memalign(64, KART_BUF_SIZE);
    preview_buf2 = memalign(64, KART_BUF_SIZE); /* phase 20 ping-pong */
    if (preview_buf)
        as_mark_resident(as_register("buffer/preview", AS_CAT_PREVIEW),
                         KART_BUF_SIZE);
    if (preview_buf2)
        as_mark_resident(as_register("buffer/preview2", AS_CAT_PREVIEW),
                         KART_BUF_SIZE);
    /* BDM antes de qualquer leitura: antes o manifest era
     * sondado em mass: sem driver (miss garantido no PS2 real)
     * e so depois a pilha USB subia. Em host/ISO nao faz nada. */
    /* Correcao2: BDM tenta tambem com argv0 vazio/desconhecido
     * (so host:/cdrom: nao sobem) -- a tela nomeia a etapa. */
    if (!argv0 || (strncmp(argv0, "host", 4) != 0 &&
                   strncmp(argv0, "cdrom", 5) != 0))
        boot_present(g_gs, g_font, "mounting USB (BDM)...");
    assets_mass_init();
    boot_present(g_gs, g_font, "reading manifest.txt...");
    if (manifest_buf) {
        int mb = assets_load_file("manifest.txt", manifest_buf,
                                  MANIFEST_SIZE - 1);
        if (mb > 0) {
            ((char *)manifest_buf)[mb] = 0;
            /* Streaming: manifest real e' ~64 KB; nao deixar os
             * 512 KB do buffer presos o jogo todo. */
            void *shrunk = realloc(manifest_buf, (size_t)mb + 1);
            if (shrunk) manifest_buf = shrunk;
            as_mark_resident(
                as_register("manifest.txt", AS_CAT_BUFFER),
                (u32)mb + 1);
        } else ((char *)manifest_buf)[0] = 0;
    }
    /* Deteccao p/ tela de erro SEM pre-carregar a corrida:
     * existencia da pista 0 + race + kart (nomes novos ou
     * antigos). Arquivo corrompido aparece nomeado ao largar
     * (start_race), nao como trava no boot. */
    boot_present(g_gs, g_font, "checking assets...");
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
    if (have_assets && !assets_exists("tracks/t01.mk2m")) {
        g_spinner_force_text = 1; /* warning acionavel, not diag */
        boot_present_n(g_gs, g_font, assets_last_missing(), 180);
        g_spinner_force_text = 0;
    }
    preview_kart = -1; preview_cancel();
    if (have_assets) boot_preload();
    /* fps30 (postura estabilidade): volta ao caminho de audio
     * COMPROVADO do som-personagem -- a musica do titulo le
     * fatiada e o audsrv sobe JA NO TITULO (audio_boot_pending,
     * loop principal), nao num loading bloqueante pre-titulo
     * (mudanca do pacote personagem, apos a qual o som sumiu e
     * nenhuma animacao foi vista). Antes do titulo, spinner
     * visivel por ~1 s com a etapa (animacao perceptivel sem
     * segurar o boot). */
    audio_boot_pending = have_assets && audio_buf != NULL;
    if (have_assets)
        for (int i = 0; i < 18; i++)
            loading_spinner_present(
                "preparing title (sound starts at title)...",
                NULL, i);

    MkdsRaceState st;
    memset(&st, 0, sizeof(st));
    st.lap = 1; st.position = 8; st.laps_total = 3;
    int loop_frame = 0;

    perf_init(&g_perf);
    for (;;) {
        /* fps30: tick de logica 60 Hz; render so nos ticks pares
         * (loop_frame conta ticks, nao frames desenhados). */
        int render_frame = perf_should_render((unsigned)loop_frame);
        g_tick_start_clocks = GetTimerSystemTime();
        MkdsPad pad;
        /* Fase 21: sem RPC extra de pad enquanto o som carrega
         * (titulo/input nunca disputam com rota de audio). */
        pad_input_set_rpc_allowed(audio_status() != AUDIO_CARREGANDO);
        pad_input_poll(&pad);
        /* Front 11: L3+R3 juntos alternam o diagnostico. */
        diag_toggle_update(&g_diag, pad.buttons);
        if (audio_boot_pending && app == ST_MENU &&
            loop_frame >= 15) {
            /* Titulo ja na tela: le o MK2A do tema (a000/SEQ_0)
             * em FATIAS de 32 KB/frame (fase 20: antes fread
             * bloqueante podia congelar o titulo no PS2 real) e
             * so entao dispara o init assincrono. Sem a000
             * (assets antigos): fallback pista 0 residente. */
            static int boot_phase = 0;
            static char boot_aname[64] = "audio.mk2a";
            const char *nm = boot_phase == 0 ? "audio/a000.mk2a"
                                             : boot_aname;
            int ab = stepped_load(&g_own_boot, nm, audio_buf,
                                  AUDIO_BUF_SIZE);
            if (ab > 0) {
                audio_boot_pending = 0;
                snprintf(cur_audio_name, sizeof(cur_audio_name),
                         "%s", nm);
                audio_started = 1;
                audio_init_async(audio_buf, ab);
            } else if (ab < 0) {
                if (boot_phase == 0) {
                    boot_phase = 1;
                    menu_music_missing[0] = 1;
                    manifest_audio_for(0, boot_aname,
                                       sizeof(boot_aname));
                } else {
                    audio_boot_pending = 0;
                }
            }
        }
        audio_poll_frame();
        /* Som ligado: opcoes do save valem em todo estado
         * (menu e corrida), nao so quando a musica do menu troca. */
        audio_set_music_volume_pct(save.options[0] * 10);
        audio_set_sfx_volume_pct(save.options[1] * 10);
        as_tick();
        if (app == ST_MENU && have_assets) menu_music_update();
        /* Blocos de memoria: previews ja residentes na arena,
         * sem fila de warm-up disputando o leitor no menu. */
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
        if (want_music && audio_ready() && app == ST_RACE &&
            !g_pause.open) {
            audio_music_start();
            want_music = 0;
        }
        loop_frame++;
        {
            /* Clear acompanha o fade fog do raio (densidade
             * nivel/127 rumo ao preto): sem isso o ceu sem
             * geometria continuava azul claro atras da pista
             * escurecida -- o artefato azul. */
            int lvl = mesh_fade_fog_level();
            int keep = 127 - lvl;
            gsKit_clear(g_gs, GS_SETREG_RGBAQ(
                0x5E * keep / 127, 0xB4 * keep / 127,
                0xE8 * keep / 127, 0x80, 0x00));
        }

        if (!have_assets) {
            if (render_frame) {
                perf_draw_begin();
                scene_draw_placeholder(g_gs, &st);
                hud_draw_no_assets(g_gs, g_font, assets_report(),
                                   0, 0, 0);
            }
            present_frame(render_frame);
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
            /* frente 41: normal do chao por kart da cerimonia
             * (suavizada no desenho, como o fantasma) */
            static float award_normal[3][3] = {
                {0, 1, 0}, {0, 1, 0}, {0, 1, 0} };
            if (award_drive_ok) {
                for (int i = 0; i < 3; i++) {
                    scene_award_kart_step(&award_path,
                        &award_karts[i], (u32)award_frame,
                        award_base[i], award_accel[i],
                        award_end_accel[i], award_end_ratio[i]);
                    /* Y do floor KCL do Award (a sim. only does XZ) */
                    fx32 gy;
                    float ground_y = award_karts[i].pos[1];
                    {
                        float gn[3];
                        if (race_ground_normal(
                                &award_rd,
                                FX(award_karts[i].pos[0]),
                                FX(award_karts[i].pos[2]),
                                FX(award_karts[i].pos[1] + 6.0f),
                                &gy, gn)) {
                            float dot = gn[0] * award_normal[i][0] +
                                        gn[1] * award_normal[i][1] +
                                        gn[2] * award_normal[i][2];
                            if (dot < 0.5f) {
                                award_normal[i][0] = gn[0];
                                award_normal[i][1] = gn[1];
                                award_normal[i][2] = gn[2];
                            } else {
                                float l;
                                for (int a = 0; a < 3; a++)
                                    award_normal[i][a] +=
                                        (gn[a] - award_normal[i][a]) *
                                        0.12f; /* 60 Hz, = blend fisico */
                                l = sqrtf(award_normal[i][0] *
                                              award_normal[i][0] +
                                          award_normal[i][1] *
                                              award_normal[i][1] +
                                          award_normal[i][2] *
                                              award_normal[i][2]);
                                if (l > 0.001f)
                                    for (int a = 0; a < 3; a++)
                                        award_normal[i][a] /= l;
                            }
                            ground_y = FXF(gy);
                        }
                    }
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
            if (render_frame) { /* fps30: drawing 30 Hz, logic 60 */
            perf_draw_begin();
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
                /* Award dirigindo: frente 41, inclina pela
                 * normal do chao do curso Award (linhas = mesma
                 * convencao da corrida, nariz +Z na frente);
                 * podio estatico mantem o yaw visual atual (pi,
                 * chao plano). */
                if (award_drive_ok) {
                    float vrow[3][3];
                    race_rows_from_yaw_normal(yaw, award_normal[i],
                                              vrow);
                    mesh_mat_rows_pos(&model, vrow, pos);
                } else
                    mesh_mat_yaw_pos(&model, yaw, pos);
                for (int r = 0; r < 3; r++)
                    for (int cc2 = 0; cc2 < 3; cc2++)
                        model.m[r][cc2] *= KART_SCALE;
                float dx = pos[0] - cam.pos[0];
                float dz = pos[2] - cam.pos[2];
                float dist = sqrtf(dx * dx + dz * dz);
                int use_driver = award_drive_ok &&
                                 award_driver_ok[i];
                /* Frente 10: pneu girando na cerimonia (velocidade
                 * do award_karts; parado no podio = giro 0). */
                {
                    static float award_spin[8];
                    float sp = award_drive_ok ? award_karts[i].speed
                                              : 0.0f;
                    award_spin[ki & 7] += sp * 0.55f;
                    scene_draw_kart_ex2(&kart_scenes[ki], g_gs, &model,
                                        &cam, &stats, dist, use_driver,
                                        award_spin[ki & 7], 0.0f);
                }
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
                        /* front 29: face of dano only spin/lose */
                        scene_set_mat_anim(dsc, face,
                            (anim == 1 || anim == 3) ? 1 : 0);
                    MeshMat34 dmodel;
                    driver_offset_matrix(&model, chars[ki],
                                         ki == 0 ? cfg.kart % 3 : 1,
                                         &dmodel);
                    scene_draw_node_anim(dsc, g_gs, 0, ai,
                                         frame, &dmodel, &cam,
                                         &stats);
                }
            }
            {
                char line[96];
                int phase = f6_award_phase((u32)award_frame);
                snprintf(line, sizeof(line), "%s - %s",
                         menu_cup_names[cfg.cup],
                         award_trophy == 3 ? "GOLD" :
                         award_trophy == 2 ? "SILVER" : "BRONZE");
                gsKit_fontm_print_scaled(g_gs, g_font, 180, 60, 10,
                    0.9f, GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, 0x80, 0),
                    line);
                snprintf(line, sizeof(line), "grade %s  %d stars",
                         f6_grade_name(gp_grade(&gp)), gp_stars(&gp, 0));
                gsKit_fontm_print_scaled(g_gs, g_font, 200, 380, 10,
                    0.7f, GS_SETREG_RGBAQ(0xFF, 0xE0, 0x40, 0x80, 0),
                    line);
                (void)phase;
            }
            } /* render_frame (award) */
            if (award_frame >= F6_AWARD_TOTAL_FRAMES ||
                (pad.pressed & (PAD_CIRCLE | PAD_START))) {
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
            present_frame(render_frame);
            continue;
        }

        if (app == ST_CREDITS) {
            /* Staff roll (fase 6): creditos do asset gerado da ROM,
             * rolando 1 linha a cada 90 frames. */
            credits_frame++;
            int first = f6_credits_line((u32)credits_frame,
                                        credits_lines);
            if (render_frame) { /* fps30 */
            perf_draw_begin();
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
            } /* render_frame (credits) */
            if (first < 0 || (pad.pressed & (PAD_CIRCLE | PAD_START)))
                app = ST_MENU;
            present_frame(render_frame);
            continue;
        }

        if (app == ST_MENU) {
            hud_ui_release(); /* HUD only in the race (block) */
            /* Blocos de memoria: confirmar em RESULTS e'
             * capturado ANTES do menu_update_ex (ele consumia
             * X/START e mudava p/ MAIN, deixando o ramo de
             * proxima pista/volta morto). GP/VS pendente vai
             * direto p/ proxima corrida (portinha corrida->
             * corrida); senao, loading simetrico limpa a
             * corrida e recarrega o bloco do menu. */
            if (menu.screen == MENU_ST_RESULTS &&
                (pad.pressed & (PAD_CIRCLE | PAD_START |
                                PAD_TRIANGLE | PAD_CROSS))) {
                /* Frente 27: cancelar tambem passa pela portinha.
                 * Antes Triangulo/Circulo caia no menu_update_ex,
                 * que mudava p/ MAIN com o bloco da corrida ainda
                 * residente e o do menu fora da RAM (menu sem
                 * arte) e gp/vs_active velhos. Cancelar = sair da
                 * serie/copa p/ o titulo. */
                int confirm = (pad.pressed &
                               (PAD_CIRCLE | PAD_START)) != 0;
                if (confirm && gp_active && !gp.done) {
                    start_race(0, gp_current_track(&gp));
                } else if (confirm && vs_active && !vs.done &&
                           cfg.mode == MENU_MODE_VS &&
                           vs.rules.track_list ==
                               F6_VS_LIST_SINGLE) {
                    /* VS Choose: choose a next track in the
                     * screen of copa/pista, series viva. */
                    vs_choose_pending = 1;
                    menu_block_reload_after_race();
                    menu.screen = MENU_ST_CUP;
                    menu.stack_depth = 0;
                    menu.cursor = cfg.cup >= 0 && cfg.cup < 8
                                      ? cfg.cup : 0;
                } else if (confirm && vs_active && !vs.done &&
                           cfg.mode == MENU_MODE_VS) {
                    start_race(0, vs.current_track);
                } else {
                    gp_active = 0;
                    vs_active = 0;
                    vs_choose_pending = 0;
                    menu_block_reload_after_race();
                    menu_reset_to_title(&menu);
                }
                present_frame(render_frame);
                continue;
            }
            /* VS Choose abandonado (cancelou copa/pista): a serie
             * nao fica pendurada p/ o proximo VS. */
            if (vs_choose_pending &&
                menu.screen != MENU_ST_CUP &&
                menu.screen != MENU_ST_TRACK) {
                vs_choose_pending = 0;
                vs_active = 0;
            }
            MenuAction a = menu_update_ex(&menu, pad.pressed, pad.buttons,
                                          pad.lx, pad.ly);
            if (a == MENU_ACTION_SAVE) save_mc_store(&save);
            /* phase 21: without SFX denied no menu (RPC sincrono no title) */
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
                    /* Palco de chefe MR_stage (course_kind=3 ->
                     * tracks/m0N). Frente 27: arena de batalha
                     * (1 -> tracks/b0N, 7 missoes) e extra
                     * (2 -> tracks/x0N, L6-5) tambem carregam o
                     * curso certo; antes caiam na Figure-8. */
                    if (mission_def(cfg.cup + 1, cfg.track,
                                    &def) == 0 &&
                        def.course_kind == 3)
                        start_race(2, def.course_index % 4);
                    else if (mission_def(cfg.cup + 1, cfg.track,
                                         &def) == 0 &&
                             def.course_kind == 1)
                        start_race(1, def.course_index % 6);
                    else if (mission_def(cfg.cup + 1, cfg.track,
                                         &def) == 0 &&
                             def.course_kind == 2)
                        start_race(3, def.course_index % 7);
                    else
                        start_race(0, track);
                } else if (cfg.mode == MENU_MODE_VS &&
                           vs_choose_pending && vs_active &&
                           !vs.done) {
                    /* VS Choose: track escolhida, series continues
                     * (pontos/vitorias not zeram). */
                    vs_choose_pending = 0;
                    vs.current_track = cfg.track;
                    start_race(0, vs.current_track);
                } else if (cfg.mode == MENU_MODE_VS) {
                    F6VsRules rules;
                    memset(&rules, 0, sizeof(rules));
                    /* phase 7: rules escolhidas in the screen do menu */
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
                    menu_ui_set_selection_pinned(
                        menu.screen == MENU_ST_CHARACTER ||
                        menu.screen == MENU_ST_KART);
                    vram_reset();
                    g_sel_ticks = 0;
                    g_sel_slow_renders = 0;
                    /* Correcao2: watchdog nunca desliga p/ sempre.
                     * Cada entrada de tela religa preview/arte; se
                     * esta visita estourar de novo, desliga so nela.
                     * Antes um estouro apagava os bonequinhos do
                     * titulo e o preview pelo resto da sessao. */
                    g_preview_disabled = 0;
                    g_art_disabled = 0;
                    menu_ui_reset_art_disabled();
                    /* fps30: preview ja decodificado NAO recarrega
                     * a cada troca de tela (personagem->kart era
                     * leitura+decode+upload de novo); so re-sobe
                     * as texturas do buffer residente apos o
                     * vram_reset. Cursor diferente troca depois,
                     * com debounce, como antes. */
                    if (preview_ok && preview_bytes > 0 &&
                        !g_preview_disabled) {
                        preview_cancel();
                        scene_upload_textures(&preview_scene, g_gs,
                                              preview_buf);
                    } else {
                        preview_kart = -1; preview_cancel();
                        preview_ok = 0;
                        preview_bytes = 0;
                    }
                    preview_failed = -1;
                    preview_pending = -1;
                    preview_pending_frames = 0;
                    sel_stage_num(1, "entry");
                    /* Carregamento bloqueante com spinner nas
                     * transicoes de selecao: libera a tela anterior
                     * e so entra com bundle+preview prontos (ou
                     * falha/timeout com fallback). Correcao2: TITULO
                     * FORA daqui (como na build provada): o bundle
                     * ja vem do preload do boot e o spinner bloqueante
                     * disputava o leitor fatiado com a musica a000,
                     * gatilho provavel do watchdog que apagava a
                     * arte com os bonequinhos. */
                    if (menu.screen == MENU_ST_CC ||
                        menu.screen == MENU_ST_CHARACTER ||
                        menu.screen == MENU_ST_KART ||
                        menu.screen == MENU_ST_CUP)
                        selection_loading(menu.screen);
                }
                /* Bundle de UI da tela entra fatiado (32 KB/frame):
                 * avancar ANTES do preview, 1x por frame. Ordem
                 * deterministica (2026-12-22): bundle da tela
                 * primeiro, preview 3D depois -- um leitor fatiado
                 * por vez, sem preview e UI disputando/esperando
                 * um ao outro na entrada da selecao. */
                menu_ui_tick();
                if (menu.screen == MENU_ST_CHARACTER ||
                    menu.screen == MENU_ST_KART) {
                    int bst = menu_ui_screen_bundle_state(menu.screen);
                    /* Preview segue o cursor na tela de
                     * personagem (antes mostrava sempre o
                     * personagem ja confirmado). So comeca com o
                     * bundle residente ou falhado (fallback). */
                    int ch = menu.screen == MENU_ST_CHARACTER
                        ? menu.cursor : menu.config.character;
                    int slot = menu.screen == MENU_ST_KART
                        ? (menu.cursor % 3)
                        : (menu.config.kart / 3 == ch
                               ? menu.config.kart % 3 : 0);
                    /* Preview desgateado do bundle (revisao
                     * 2026-12-22): boneco aparece mesmo com a
                     * arte atrasada/falhada; etapa mostra os dois. */
                    if (g_preview_disabled) {
                        sel_stage_num(6, "preview off");
                    } else {
                        preview_ensure(ch, slot);
                        if (preview_ok)
                            sel_stage_num(4, bst >= 2 ? "preview ok"
                                         : "preview ok, art...");
                        else if (preview_failed >= 0)
                            sel_stage_num(4, "preview failed");
                        else
                            sel_stage_num(3, "preview loading");
                    }
                    /* Watchdog na tela (ticks avancam sempre):
                     * preview/bundle sem concluir em 15 s ou
                     * desenho lento demais por muito tempo ->
                     * desliga o suspeito e segue navegavel. */
                    /* Retry periodico dentro da tela: watchdog
                     * nao deixa a visita inteira sem bonecos;
                     * a cada ~5 s religa e tenta de novo. */
                    if (g_sel_ticks > 0 && g_sel_ticks % 300 == 0 &&
                        (g_preview_disabled || g_art_disabled)) {
                        g_preview_disabled = 0;
                        g_art_disabled = 0;
                        menu_ui_reset_art_disabled();
                        preview_failed = -1;
                    }
                    if (++g_sel_ticks > 900) {
                        if (bst < 2 && !g_art_disabled) {
                            /* bundle not ready: art e a culpada,
                             * preview nem teve chance */
                            g_art_disabled = 1;
                            menu_ui_disable_art_for_screen(
                                menu.screen);
                            sel_stage_num(7,
                                "art off (watchdog)");
                            g_sel_ticks = 0;
                        } else if (!g_preview_disabled && !preview_ok) {
                            g_preview_disabled = 1;
                            preview_cancel();
                            sel_stage_num(6,
                                "preview off (watchdog)");
                            g_sel_ticks = 0;
                        } else if (!g_art_disabled && bst < 2) {
                            g_art_disabled = 1;
                            menu_ui_disable_art_for_screen(
                                menu.screen);
                            sel_stage_num(7,
                                "art off (watchdog)");
                        }
                    }
                    if (render_frame &&
                        g_perf.render_us_avg > 28000u) {
                        if (++g_sel_slow_renders > 240 &&
                            !g_preview_disabled) {
                            g_preview_disabled = 1;
                            preview_cancel();
                            sel_stage_num(6,
                                "preview off (slow)");
                        }
                    } else if (render_frame) {
                        g_sel_slow_renders = 0;
                    }
                    /* Fundo xadrez atras do modelo (antes o
                     * recorte do preview mostrava a cor de clear:
                     * caixa azul solida, video fase 15). O
                     * menu_draw preserva este retangulo. */
                    if (render_frame) { /* fps30: preview 30 Hz,
                        * carga/debounce above seguem by tick */
                        perf_draw_begin();
                        menu_ui_upload_budget_reset();
                        /* z=1: acima do clear (0), abaixo do iz do
                         * preview (~1348+). Com z=65190 o fundo
                         * vencia o depth test e o boneco sumia. */
                        menu_draw_loading_bg_z(g_gs, 1);
                        if (!g_preview_disabled)
                            preview_draw(loop_frame);
                    }
                }
                /* Frente 11: linha de diag do rodape so com
                 * diagnostico ligado (L3+R3); desligado, menu
                 * limpo (so a dica de botoes do draw_footer). */
                const char *mdiag = diag_on() ? menu_audio_diag()
                                              : NULL;
                int diag_always =
                    menu.screen == MENU_ST_TITLE ||
                    menu.screen == MENU_ST_MAIN ||
                    menu.screen == MENU_ST_CHARACTER ||
                    menu.screen == MENU_ST_KART ||
                    menu.screen == MENU_ST_CC ||
                    menu.screen == MENU_ST_TRACK ||
                    menu.screen == MENU_ST_CUP;
                if (!diag_always &&
                    audio_ready() && !audio_music_bad() &&
                    (audio_music_playing() ||
                     menu.screen == MENU_ST_RESULTS))
                    mdiag = NULL;
                static char diag_full[448];
                if (render_frame && mdiag && diag_always) {
                    char mem[96], perf[128];
                    as_set_vram_used(g_gs->CurrentPointer);
                    as_diag_line(mem, sizeof(mem));
                    perf_overlay_line(perf, sizeof(perf));
                    snprintf(diag_full, sizeof(diag_full),
                             "%s | vol M%d/E%d | %s | %s | stage %s "
                             "f%d rd %s/%u",
                             mdiag,
                             save.options[0] * 10,
                             save.options[1] * 10, mem, perf,
                             g_sel_stage, loop_frame,
                             assets_read_busy() ? assets_read_name()
                                                : "-",
                             assets_read_progress());
                    mdiag = diag_full;
                }
                if (render_frame) {
                    if (!g_draw_begin_clocks) perf_draw_begin();
                    menu_draw(g_gs, g_font, &menu, mdiag);
                    /* Correcao2: diagnostico ACUMULADO no titulo/
                     * menu principal (2 linhas fixas no topo):
                     * argv0/familia/BDM/pasta de assets + rota e
                     * retornos do audio + vol M/E. Uma foto fecha
                     * OPL x uLaunchELF x PCSX2 sem adivinhar. */
                    if (diag_on() &&
                        (menu.screen == MENU_ST_TITLE ||
                         menu.screen == MENU_ST_MAIN)) {
                        char l1[224], l2[320], l3[192];
                        assets_diag_line(l1, sizeof(l1));
                        snprintf(l2, sizeof(l2),
                                 "audio %s | vol M%d/E%d",
                                 audio_diag_summary()[0]
                                     ? audio_diag_summary()
                                     : "not tried yet",
                                 save.options[0] * 10,
                                 save.options[1] * 10);
                        /* Blocos de memoria: bloco atual, arena
                         * do menu, portinhas e vazamento medido */
                        mb_diag_line(l3, sizeof(l3), &g_menu_arena);
                        gsKit_prim_sprite(g_gs, 0, 0, 640, 49,
                            65320,
                            GS_SETREG_RGBAQ(0x08, 0x08, 0x10,
                                            0x70, 0));
                        gsKit_fontm_print_scaled(g_gs, g_font, 6,
                            2, 65321, 0.42f,
                            GS_SETREG_RGBAQ(0xB8, 0xE8, 0xB8,
                                            0x80, 0), l1);
                        gsKit_fontm_print_scaled(g_gs, g_font, 6,
                            17, 65321, 0.42f,
                            GS_SETREG_RGBAQ(0xFF, 0xE8, 0x60,
                                            0x80, 0), l2);
                        gsKit_fontm_print_scaled(g_gs, g_font, 6,
                            32, 65321, 0.42f,
                            GS_SETREG_RGBAQ(0xA8, 0xD8, 0xFF,
                                            0x80, 0), l3);
                    }
                    /* Etapa numerada GRANDE + contador de frames
                     * nas telas de selecao: se congelar, a foto
                     * mostra etapa e contador parados; se so
                     * estiver lento, o contador anda. */
                    if (diag_on() &&
                        (menu.screen == MENU_ST_CHARACTER ||
                         menu.screen == MENU_ST_KART ||
                         menu.screen == MENU_ST_CC ||
                         menu.screen == MENU_ST_CUP ||
                         menu.screen == MENU_ST_TRACK)) {
                        char ov[160];
                        snprintf(ov, sizeof(ov),
                                 "E%d %s f%d bst%d pv%d blk%d rd%s/%u",
                                 g_sel_stage_num, g_sel_stage,
                                 loop_frame,
                                 menu_ui_screen_bundle_state(
                                     menu.screen),
                                 preview_ok,
                                 menu_ui_block_active(),
                                 assets_read_busy()
                                     ? assets_read_name() : "-",
                                 assets_read_progress());
                        gsKit_prim_sprite(g_gs, 6, 6, 634, 38, 65320,
                            GS_SETREG_RGBAQ(0x08, 0x08, 0x10,
                                            0x70, 0));
                        gsKit_fontm_print_scaled(g_gs, g_font, 12,
                            10, 65321, 0.95f,
                            GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF,
                                            0x80, 0), ov);
                        if (g_preview_disabled || g_art_disabled) {
                            snprintf(ov, sizeof(ov),
                                     "%s%s off (watchdog) - "
                                     "selection navigable",
                                     g_preview_disabled
                                         ? "preview 3D" : "",
                                     g_art_disabled
                                         ? (g_preview_disabled
                                                ? " + UI art"
                                                : "UI art")
                                         : "");
                            gsKit_prim_sprite(g_gs, 6, 40, 520, 62,
                                65320, GS_SETREG_RGBAQ(0x40, 0x20,
                                                       0x00, 0x70, 0));
                            gsKit_fontm_print_scaled(g_gs, g_font,
                                12, 43, 65321, 0.62f,
                                GS_SETREG_RGBAQ(0xFF, 0xC8, 0x20,
                                                0x80, 0), ov);
                        }
                    }
                    /* Diagnostico FPS/RAM/VRAM/CPU (topo-centro,
                     * abaixo da barra do titulo e do marcador E
                     * da selecao, que fica a esquerda). */
                    diag_overlay_draw(52);
                }
                if (menu.screen == MENU_ST_CHARACTER ||
                    menu.screen == MENU_ST_KART ||
                    menu.screen == MENU_ST_CUP)
                    sel_stage_num(5, "draw ok");
            }
            present_frame(render_frame);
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
        /* FOV vertical original: half-fov 0x157c (~30,2 degrees) */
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
                (pad.pressed & (PAD_CIRCLE | PAD_START))) {
                app = ST_RACE;
                /* Frente 15: vista inicial da opcao salva
                 * (0=cabecinhas, 1=tracado limpo; legado
                 * zoom/oculto migrado em minimap.h). Mapa sempre
                 * visivel ao largar; SELECT alterna na corrida. */
                st.minimap_mode =
                    minimap_view_from_option(save.options[2]);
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
            /* Fase 19F: camera anti-chicote (RaceCamera em
             * race.c): yaw_camera separado do yaw visual,
             * deadzone de snaking, offset de drift, re suave,
             * olho encurtado por parede KCL, look-ahead.
             * Enquadramento atual mantido (dist 11, altura 5);
             * loop fixo 60 Hz => dt_frames=1. */
            if (!cam_state_ok) {
                race_camera_init(&race_cam, kart_pos, kart_yaw,
                                 11.0f, 5.0f);
                cam_state_ok = 1;
            }
            /* Pausa (frente 11): START abre o menu e congela a
             * corrida NESTE tick (sem race_step, sem camera,
             * sem timers de modo/fim). Antes o START chamava a
             * portinha direto p/ o titulo -- "START reinicia o
             * jogo". Agora sair/reiniciar so com X na opcao;
             * START/Triangulo/Circulo retomam. Analogico
             * cima/baixo tambem move o cursor (borda). */
            {
                unsigned ppressed = pad.pressed;
                if (pad.ly < -0.5f && g_pause_prev_ly >= -0.5f)
                    ppressed |= PAD_UP;
                if (pad.ly > 0.5f && g_pause_prev_ly <= 0.5f)
                    ppressed |= PAD_DOWN;
                g_pause_prev_ly = pad.ly;
                PauseAction pa = pause_menu_update(&g_pause,
                                                   ppressed);
                if (g_pause.open) {
                    /* Frente 26: bordas nao vazam da pausa --
                     * soltar item/drift ou mudar a direcao com
                     * o painel aberto nao lanca item, nao pula
                     * nem conta toque de snaking ao retomar. */
                    PadMapRace pm = pad_map_race(pad.buttons,
                                                 pad.lx, pad.ly,
                                                 pad.lx, pad.ry);
                    prev_lx = pad.lx;
                    race.player_prev_item = pm.item_use;
                    race.karts[0].prev_drift = pm.drift;
                }
                if (pa == PAUSE_ACTION_OPENED) {
                    pad_input_rumble_stop();
                    audio_engine(0, 0);
                    audio_sfx_loop(AUDIO_CH_DRIFT,
                                   "sfx_drift_ready", 0, 0);
                } else if (pa == PAUSE_ACTION_RESTART ||
                           pa == PAUSE_ACTION_QUIT) {
                    /* Same cleanup of sound do race_finished. */
                    audio_music_stop(); audio_engine(0, 0);
                    audio_sfx_loop(AUDIO_CH_STAR,
                                   "sfx_star_music", 0, 0);
                    audio_sfx_loop(AUDIO_CH_BLOOPER,
                                   "sfx_blooper_loop", 0, 0);
                    audio_sfx_loop(AUDIO_CH_SHELL,
                                   "sfx_shell_green", 0, 0);
                    audio_sfx_loop(AUDIO_CH_ORBIT, "sfx_orbit1",
                                   0, 0);
                    audio_sfx_loop(AUDIO_CH_DRIFT,
                                   "sfx_drift_ready", 0, 0);
                    want_music = 0;
                    final_lap_timer = 0;
                    if (pa == PAUSE_ACTION_RESTART) {
                        /* Reinicia ESTA corrida pela mesma
                         * portinha corrida->corrida dos
                         * resultados (GP/VS mantem pontos). */
                        if (!start_race(race_kind, race_track)) {
                            /* Failure nomeada already mostrada e menu
                             * recarregado by the start_race. */
                            menu_reset_to_title(&menu);
                            app = ST_MENU;
                            preview_kart = -1; preview_cancel();
                        }
                    } else {
                        gp_active = 0;
                        vs_active = 0;
                        vs_choose_pending = 0;
                        /* loading simetrico: limpa bloco da
                         * corrida, recarrega bloco do menu,
                         * so entao o titulo (portinha antiga) */
                        menu_block_reload_after_race();
                        menu_reset_to_title(&menu);
                        app = ST_MENU;
                        preview_kart = -1; preview_cancel();
                    }
                    present_frame(render_frame);
                    continue;
                }
            }
            if (!g_pause.open)
                race_camera_step(&race_cam, &rd, kart_pos, kart_yaw,
                                 FXF(p->move_yaw), FXF(p->speed),
                                 p->drifting, p->drift_dir,
                                 11.0f, 5.0f, 1.0f);
            {
                const float up[3] = { 0.0f, 1.0f, 0.0f };
                /* Frente 26: olhar p/ tras (segurar Triangulo
                 * ou R3; extra DualShock -- o DS nao tem).
                 * Espelha olho e alvo pelo kart: a camera chase
                 * continua avancando por baixo, soltar volta na
                 * hora sem chicote. Na pausa nao (Triangulo
                 * retoma). So visual: fisica/HUD intactos. */
                if (!g_pause.open &&
                    (pad.buttons & (PAD_TRIANGLE | PAD_R3))) {
                    float eye[3] = {
                        2.0f * kart_pos[0] - race_cam.eye[0],
                        race_cam.eye[1],
                        2.0f * kart_pos[2] - race_cam.eye[2] };
                    float look[3] = {
                        2.0f * kart_pos[0] - race_cam.look[0],
                        race_cam.look[1],
                        2.0f * kart_pos[2] - race_cam.look[2] };
                    mesh_camera_look_at(&cam, eye, look, up);
                } else
                    mesh_camera_look_at(&cam, race_cam.eye,
                                        race_cam.look, up);
            }
            /* Frente 15: SELECT = Y do DS, duas vistas
             * (cabecinhas+itens <-> tracado limpo). So na borda
             * (pad.pressed): segurar nao repete; na pausa nao
             * alterna atras do painel. */
            if (!g_pause.open && (pad.pressed & (PAD_SELECT | PAD_SQUARE)))
                st.minimap_mode = minimap_toggle(st.minimap_mode);
            /* Congelado na pausa: pula race_step, eventos de
             * audio, modos (battle/mission/TT) e finish_wait.
             * O desenho abaixo segue com a cena parada +
             * painel de pausa. Sem reindentar o bloco. */
            if (!g_pause.open) {
            RaceInput2 in;
            memset(&in, 0, sizeof(in));
            /* Frente 26: mapeamento num lugar so (pad_map.h,
             * host test). Item e' ESTADO (nao borda):
             * arremessavel segura atras e lanca na soltura;
             * race.c deriva as bordas p/ roleta/efeitos.
             * Tilt = cima/baixo (arremesso + ar), so pelo ly
             * mesclado com o D-Pad (opostos se anulam). */
            PadMapRace pm = pad_map_race(pad.buttons, pad.lx,
                                         pad.ly, prev_lx, pad.ry);
            prev_lx = pad.lx;
            in.steer = (fx32)(pm.steer * 4096.0f);
            in.steer_pressed = (s8)pm.steer_pressed;
            in.accel = (u8)pm.accel;
            in.brake = (u8)pm.brake;
            in.drift = (u8)pm.drift;
            in.item_use = (u8)pm.item_use;
            in.tilt = (s8)pm.tilt;
            int prev_lap = p->lap;
            /* snapshot p/ atribuir som/voz of item (quem usou o that) */
            int prev_held[RACE_KARTS], prev_held_n[RACE_KARTS];
            for (int i = 0; i < RACE_KARTS; i++) {
                prev_held[i] = race.items.karts[i].held;
                prev_held_n[i] = race.items.karts[i].held_count;
            }
            int prev_star = race.items.karts[0].star_timer;
            int prev_finished = race.player_finished;
            /* snapshots p/ eventos de audio por transicao
             * (analise-audio-eventos): fim do bullet, carga do
             * drift nivel 2 e respawn/queda do jogador. */
            int prev_bullet = race.items.karts[0].bullet_timer;
            int prev_drift_charge = p->drift_charge;
            int prev_respawns = race.score_respawns;
            int prev_respawn_fall = p->respawn_fall;
            drift_fx_snapshot_ready(); /* front 4: MT in the soltura */
            race_step(&race, &in);
            drift_fx_update_tick();    /* front 4: faiscas */
            /* frente 18: Lakitu (1 tick/frame de logica) + fumaca
             * do heading swing (efeitos 0x72/0x73 do original) */
            {
                LakituInput li; memset(&li, 0, sizeof li);
                li.countdown = race.countdown;
                li.lap = p->lap;
                li.laps_total = race.laps;
                li.finished = race.player_finished;
                li.respawn_wait = p->respawn_fall ? p->respawn_wait
                                                  : 0;
                li.respawn_landing = p->respawn_landing;
                li.cc = race.cc;
                lakitu_tick(&g_lakitu, &li);
                for (int i = 0; i < race.active_karts &&
                                i < RACE_KARTS; i++) {
                    int sw = race.karts[i].swing_timer > 0;
                    if (sw && !g_swing_prev[i]) {
                        float bp[3] = {
                            FXF(race.karts[i].pos[0]),
                            FXF(race.karts[i].pos[1]) + 0.5f,
                            FXF(race.karts[i].pos[2]) };
                        drift_fx_burst(&g_drift_fx, DRIFT_FX_EXHAUST,
                                       bp, 8, 0.10f);
                    }
                    g_swing_prev[i] = sw;
                }
            }
            mesh_fade_fog_tick(); /* phase 8: flash do trovao */

            /* eventos of audio */
            if (p->events & RACE_EV_HOP) audio_sfx("sfx_hop", 70);
            /* Drift (original): sfx_drift_charge (0xd2) one-shot
             * ao atingir a carga nivel 2; sfx_drift_ready (0xd1)
             * e' loop while-requested enquanto drifta com carga
             * maxima -- antes era one-shot de amostra em loop em
             * voz automatica sem stop (voz imortal). Canal
             * dedicado AUDIO_CH_DRIFT, atualizado por frame
             * (fila coalesce; RPC so na mudanca). */
            if (prev_drift_charge < 2 && p->drift_charge >= 2)
                audio_sfx("sfx_drift_charge", 80);
            audio_sfx_loop(AUDIO_CH_DRIFT, "sfx_drift_ready",
                           p->drifting && p->drift_charge >= 4,
                           80);
            /* Boost do jogador NAO tem som no original (MT/
             * painel/item/canhao: so camera/FOV); 0x9f e' dos
             * outros karts. RACE_EV_BOOST nao distingue origem
             * e nao ha boost de respawn na fisica (respawn_drop
             * zera boost_timer), entao sfx_boost_respaw (0xa2)
             * fica sem evento p/ disparar -- nao inventar. */
            /* Fim do Bullet Bill: 0xfd proprio (antes caia no
             * sfx_effect_end generico via tabela de itens). */
            if (prev_bullet > 0 &&
                race.items.karts[0].bullet_timer == 0)
                audio_sfx("sfx_bullet_end", 90);
            /* Estouro visual entrada/saida do Bullet (qualquer
             * kart; o som de entrada nao existe no original, o
             * de saida e o 0xfd acima p/ o jogador). */
            for (int i = 0; i < race.active_karts && i < RACE_KARTS;
                 i++) {
                int now_b = race.items.karts[i].bullet_timer > 0;
                int was_b = (i == 0) ? prev_bullet > 0
                                     : g_bullet_was[i];
                if (now_b != was_b) {
                    g_bullet_fx_timer = 18;
                    g_bullet_fx_pos[0] = FXF(race.karts[i].pos[0]);
                    g_bullet_fx_pos[1] = FXF(race.karts[i].pos[1]) +
                                         0.7f;
                    g_bullet_fx_pos[2] = FXF(race.karts[i].pos[2]);
                }
                g_bullet_was[i] = now_b;
            }
            if (g_bullet_fx_timer > 0) g_bullet_fx_timer--;
            if (g_thunder_fx_timer > 0) g_thunder_fx_timer--;
            /* Respawn/queda do jogador: sfx_removal (0xd3) na
             * queda (respawn_fall sobe, kind10/11) ou no drop
             * do respawn (score_respawns sobe nos caminhos
             * need_respawn); guarda evita tiro duplo quando os
             * dois marcam o mesmo episodio. */
            if ((p->respawn_fall && !prev_respawn_fall) ||
                (race.score_respawns > prev_respawns &&
                 !prev_respawn_fall && !p->respawn_fall))
                audio_sfx("sfx_removal", 90);
            if (p->events & RACE_EV_COLLISION) {
                audio_sfx("sfx_collision", 80);
                if (save.options[3])
                    pad_input_rumble_pulse(150, 8);
            }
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
                        /* Casco/espinhoso: amostra em loop, so o
                         * loop dedicado AUDIO_CH_SHELL toca (o
                         * one-shot duplicava e prendia voz
                         * automatica sem stop). Cogumelo/dourado
                         * do jogador: sem sfx_boost (original so
                         * da 0x9f aos outros karts; bots mantem). */
                        if (prev_held[i] != ITEM_BULLET_BILL &&
                            prev_held[i] != ITEM_STAR &&
                            prev_held[i] != ITEM_GREEN_SHELL &&
                            prev_held[i] != ITEM_RED_SHELL &&
                            prev_held[i] != ITEM_SPINY_SHELL &&
                            prev_held[i] != ITEM_GREEN_SHELL3 &&
                            prev_held[i] != ITEM_RED_SHELL3 &&
                            !(i == 0 &&
                              (prev_held[i] == ITEM_MUSHROOM ||
                               prev_held[i] == ITEM_MUSHROOM3 ||
                               prev_held[i] == ITEM_GOLD_MUSHROOM)))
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
                    /* raios about quem encolheu (effect in the
                     * vitimas do original) by ~24f */
                    g_thunder_fx_timer = 24;
                    g_thunder_victims = 0;
                    for (int i = 0; i < race.active_karts &&
                                    i < RACE_KARTS; i++)
                        if (race.items.karts[i].shrink_timer > 0)
                            g_thunder_victims |= 1u << i;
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
                        if (v == 0 && save.options[3])
                            pad_input_rumble_pulse(220, 14);
                        if (a >= 0 && a < RACE_KARTS && a != v)
                            voice_at_kart(a, 8);
                        if (a == 0 && v != 0)
                            driver_celebrate_until =
                                (int)race.frame + 90;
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
                    /* star still active: it lap, music not */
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
                /* GO (0x28) 5 frames antes do inicio, como o
                 * original (frame 175 de 180); voz de boost de
                 * largada mantida no countdown==0. */
                if (race.countdown == 5)
                    audio_sfx("sfx_go", 100);
                if (race.countdown == 0 && in.accel)
                    audio_voice(chars[0], 5, 100);
                prev_countdown = race.countdown;
            }
            /* Motor ligado ja na contagem (rev do original):
             * volume pelo acelerador enquanto countdown > 0.
             * Sem pitch ao vivo: audsrv.h do ps2dev so expoe
             * pitch no start (audsrv_adpcm_t.pitch) e
             * audsrv_adpcm_set_volume_and_pan -- nenhuma funcao
             * de pitch em voz tocando; nao inventar. */
            int eng_vol = 25 + (int)(FXF(p->speed) * 110.0f);
            if (eng_vol > 85) eng_vol = 85;
            if (race.countdown > 0)
                eng_vol = in.accel ? 75 : 30;
            audio_engine(1, eng_vol);

            /* modes: eventos by frame */
            if (p->drifting && !prev_drifting) mission_drifts++;
            prev_drifting = p->drifting;
            if (cfg.mode == MENU_MODE_TIME_TRIAL) {
                if (p->lap != prev_lap)
                    tt_on_lap_crossed(&tt, race.frame);
                ghost_writer_push(&ghost_w, race.frame, p->pos, p->yaw);
            } else if (cfg.mode == MENU_MODE_BATTLE &&
                       race.countdown == 0) {
                /* Frente 27: relogio/periodo so depois do GO
                 * (antes queimava os 3 s da contagem). */
                for (int h = 0; h < race.items.hit_count; h++) {
                    int before = battle.shines_ground;
                    battle_hit(&battle, race.items.hit_victim[h],
                               race.items.hit_attacker[h]);
                    if (battle.shines_ground > before)
                        shine_slots_reactivate(
                            battle.shines_ground - before);
                }
                if (battle.kind == BATTLE_SHINE) {
                    /* Pegar Shine: proximidade de um ponto ativo
                     * da arena (OBJI 107), qualquer kart vivo. */
                    for (int sl = 0; sl < shine_slot_count; sl++) {
                        if (!shine_slot_active[sl]) continue;
                        const RaceObj *o =
                            &rd.obji[shine_slot_obji[sl]];
                        for (int i = 0; i < race.active_karts; i++) {
                            if (!battle.alive[i]) continue;
                            float dx = FXF(race.karts[i].pos[0] -
                                           o->pos[0]);
                            float dy = FXF(race.karts[i].pos[1] -
                                           o->pos[1]);
                            float dz = FXF(race.karts[i].pos[2] -
                                           o->pos[2]);
                            if (dx * dx + dz * dz < 6.25f &&
                                dy > -6.0f && dy < 6.0f &&
                                battle_shine_pickup(&battle, i)) {
                                shine_slot_active[sl] = 0;
                                shine_slots_sync_visible();
                                break;
                            }
                        }
                    }
                }
                /* Frente 26: so L2 enche (Circulo e' item;
                 * encher com ele disparava o item junto). */
                battle_inflate_hold(&battle, 0, pm.balloon);
                /* Bots tambem enchem (meta 1..3 por kart, como o
                 * balloonCountGoal da IA original): antes so o
                 * jogador enchia e bot caia tendo reserva. */
                for (int i = 1; i < battle.kart_count; i++)
                    battle_inflate_hold(&battle, i,
                        battle.alive[i] &&
                        battle.balloons[i] < 1 + (i % 3));
                int before_ground = battle.shines_ground;
                int ev = battle_tick(&battle);
                if (battle.shines_ground > before_ground)
                    shine_slots_reactivate(
                        battle.shines_ground - before_ground);
                /* battle.over tambem: eliminacao por hit fecha a
                 * batalha fora do tick (que nao repete EV_OVER);
                 * sem relogio total, era batalha sem fim. */
                if ((ev & BATTLE_EV_OVER) || battle.over)
                    race_finished();
            } else if (cfg.mode == MENU_MODE_MISSION &&
                       race.countdown == 0) {
                /* Frente 27: tempo/objetivo/chefe so depois do
                 * GO (antes o limite queimava na contagem). */
                /* phase 6: objects no world + contadores of score */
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
                    /* casco/bomba do player acertando near do boss */
                    int hit_item = 0;
                    if (race.shell_hit_kart > 0) hit_item = 1;
                    /* phase 9: alimenta roteiro do boss */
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
                        /* startup (1o frame do boss) */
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
                        if (bev & F6_BEV_BOMB_EXPLODED) {
                            audio_sfx_at("sfx_explosion", 12,
                                         fwd, side, 100);
                            /* mesmo burst da bob-omb, na
                             * posicao/raio reais da bomba do
                             * chefe (fase6.h) */
                            float ep[3] = {
                                FXF(boss.explosion_pos[0]),
                                FXF(boss.explosion_pos[1]),
                                FXF(boss.explosion_pos[2]) };
                            explosion_fx_spawn(
                                ep,
                                FXF(F6_BOMB_EXPLOSION_RADIUS_FX32),
                                0);
                        }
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
                        /* transicoes of script */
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
            } else if (app == ST_RACE && race.race_over &&
                       (cfg.mode == MENU_MODE_GRAND_PRIX ||
                        cfg.mode == MENU_MODE_VS)) {
                /* Frente 19: bots terminaram/classificacao
                 * resolvida (ou timeout) e o jogador virou DNF:
                 * espera curta e resultados com a posicao do
                 * progresso (pontos da frente 12 pela ordem).
                 * Volta da vitoria (player_finished, 240f)
                 * intocada. */
                if (++finish_wait > 120) race_finished();
            }
            if (app != ST_RACE) { /* race_finished trocou p/ menu */
                present_frame(render_frame);
                continue;
            }
            } /* !g_pause.open: logic of the race */
        }

        if (render_frame) { /* fps30: desenho 30 Hz; logica acima
            * (race_step/camera/audio/modos) rodou neste tick e no
            * anterior sem desenho -- 60 updates/s, fisica igual */
        perf_draw_begin();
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
            /* Fase 19B: luzes 2/3 do Init3dEngine (decompilacao
             * race.c): 2 = de cima vermelha (cor 31), 3 = de
             * baixo amarela (0x3ff); na pista Koopa
             * (COURSE_ID_KOOPA=0x20) SetKoopaCourseLight2 troca
             * a 2 p/ branca de cima. Antes ficavam zeradas --
             * so afetava material com mascara bit2/bit3 (1 nos
             * assets medidos: MissionGate, mascara 15). */
            env.light_dir[2][1] = -1.0f;
            env.light_dir[3][1] = 1.0f;
            if (rd.course_id == 0x20) {
                env.light_color[2][0] = env.light_color[2][1] =
                    env.light_color[2][2] = 128;
            } else {
                env.light_color[2][0] = 128; /* red */
            }
            env.light_color[3][0] = 128;     /* yellow */
            env.light_color[3][1] = 128;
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
                        v = i * 4; /* mode0 GX (phase 7) */
                    if (v > 127) v = 127;
                    if (v < 0) v = 0;
                    env.fog_table[i] = (u8)v;
                }
            }
            env.fog_force = mesh_fog_force_course(&fog_force_state, 0);
            mesh_set_env(&env);
        }
        /* Animacoes of material of the track (NSBTA/NSBTP assadas).
         * poo_pat (kind 423) is excluded: its 2 frames are the
         * short/tall mole faces chosen by state in
         * draw_state_mapobjs, not a free-running cycle (cycling it
         * flipped the face every other frame). */
        for (int ai = 0; ai < track_scene.mat_anim_count; ai++) {
            int frames = track_scene.mat_anims[ai].frames;
            if (frames > 0 &&
                strcmp(track_scene.mat_anims[ai].name,
                       "poo_pat") != 0)
                scene_set_mat_anim(&track_scene, ai,
                                   (int)(race.frame % (u32)frames));
        }
        scene_draw(&track_scene, g_gs, &ident, &cam, &stats);
        draw_mapobj_shadows(&cam); /* phase 18: before of the models */
        env.fog_force = MESH_FOG_MATERIAL; mesh_set_env(&env);
        for (int ki = 0; ki < STATIC_MAPOBJ_KINDS && ki < 128; ki++)
            if (mapobj_count[ki] > 0)
                scene_draw_mapobj_exact(
                    &track_scene, g_gs, &cam, &stats,
                    static_mapobj[ki].model,
                    &mapobj_pos[mapobj_start[ki] * 3],
                    &mapobj_scale[mapobj_start[ki] * 3],
                    mapobj_count[ki]);
        /* Phase 16 front B: MapObj animados/especiais. */
        for (int ki = 0; ki < scene_mapobj_anim_kind_count &&
                         ki < 128; ki++)
            if (anim_count[ki] > 0)
                scene_draw_mapobj_kind(
                    &track_scene, g_gs, &cam, &stats,
                    scene_mapobj_anim_kinds[ki].kind,
                    &anim_inst[anim_start[ki]], anim_count[ki],
                    (int)race.frame);
        /* Phase 17: MapObj moveis do state + pools. */
        draw_state_mapobjs(&cam, &stats);
        g_bullet_drawn = 0; /* frente 42 diag */
        env.fog_force = mesh_fog_force_current_kart();
        mesh_set_env(&env);
        for (int i = 0; i < race.active_karts; i++) {
            float dx = FXF(race.karts[i].pos[0]) - cam.pos[0];
            float dz = FXF(race.karts[i].pos[2]) - cam.pos[2];
            /* Frente6: 260 = mesmo corte do modelo
             * (scene_draw_kart_ex); 260-300 desenhava sombra orfa
             * sem kart. */
            if (dx * dx + dz * dz < 260.0f * 260.0f)
                draw_kart_shadow(&cam, &race.karts[i], i);
        }
        for (int i = 0; i < race.active_karts; i++) {
            if (!kart_scene_ok[i]) continue;
            RaceKart *k = &race.karts[i];
            float pos[3] = { FXF(k->pos[0]), FXF(k->pos[1]),
                             FXF(k->pos[2]) };
            /* front 18: tremida do rev in the start */
            if (race.countdown > 0) {
                float rev = i == 0 ? k->rev_level / 4096.0f
                    : (180 - race.countdown > 55
                       ? (180 - race.countdown - 55) / 90.0f *
                             (0.65f + 0.07f * (i % 5))
                       : 0.0f);
                if (rev > 0.05f)
                    pos[1] += rev * 0.035f *
                        sinf((180 - race.countdown) * 2.1f + i * 1.7f);
            }
            if (i != 0) {
                float dx = pos[0] - cam.pos[0];
                float dz = pos[2] - cam.pos[2];
                /* 260: scene_draw_kart_ex ja cortava ai; poupa
                 * matriz+sqrt do kart 260-300 (visual identico). */
                if (dx * dx + dz * dz > 260.0f * 260.0f) continue;
            }
            MeshMat34 km;
            /* Frente 41: orientacao completa da fisica
             * (rot_row = tilt suavizado rumo a normal do chao
             * KCL x heading, como a mDrawMatrix do original).
             * Antes era so mesh_mat_yaw_pos(pi-yaw): kart reto
             * em rampa/banking, so subia o Y. No plano as linhas
             * reproduzem pi-yaw exatamente (nariz +Z local na
             * frente fisica (-sin,-cos); analise-modelos-
             * direcao.md). Mesma matriz p/ kart, E_* dos bots e
             * P_* do jogador (driver_offset_matrix deriva dela),
             * entao piloto e rodas inclinam juntos. */
            {
                float vrow[3][3];
                race_kart_visual_rows(k, vrow);
                mesh_mat_rows_pos(&km, vrow, pos);
            }
            {
                /* Raio: escala do modelo desce ate 0,5 e volta
                 * pela tabela com bounce (items_shrink_scale_xyz).
                 * Bullet (frente 42): raio 1,0->1,4->1,0 scales the
                 * KillerItem that replaces kart+driver below
                 * (without the asset, scales the kart as before).
                 * Colunas da matriz = eixos locais x/y/z. */
                s32 ss[3];
                float axis[3];
                items_shrink_scale_xyz(&race.items, i, ss);
                axis[0] = ss[0] / 4096.0f;
                axis[1] = ss[1] / 4096.0f;
                axis[2] = ss[2] / 4096.0f;
                if (race.items.karts[i].bullet_timer > 0) {
                    float br = race.items.karts[i].bullet_radius /
                               4096.0f;
                    if (br < 1.0f) br = 1.0f;
                    axis[0] *= br; axis[1] *= br; axis[2] *= br;
                }
                for (int r = 0; r < 3; r++)
                    for (int c = 0; c < 3; c++)
                        km.m[r][c] *= KART_SCALE * axis[c];
            }
            /* Frente 29: reacao visual por kind de dano no kart
             * inteiro (kart + E_* do bot / P_* do jogador juntos,
             * como o original: o piloto nao tem NSBCA por item,
             * quem tomba/gira e o kart). Pitch = cambalhota
             * (casco/fake, launch da explosao), roll = tombamento
             * (estrela/bullet) ou balanco (spin banana/raio, cujo
             * yaw ja e da fisica), hop = pulinho. Pivo a 0,35
             * unid. local p/ nao enterrar o modelo no chao. */
            if (k->spin_timer > 0 && k->hit_reaction != 0 &&
                !(bullet_ok &&
                  race.items.karts[i].bullet_timer > 0)) {
                float pitch_deg, roll_deg, hop;
                items_hit_reaction_visual(
                    k->hit_reaction,
                    k->hit_reaction_total - k->spin_timer,
                    k->hit_reaction_total,
                    &pitch_deg, &roll_deg, &hop);
                if (pitch_deg != 0.0f || roll_deg != 0.0f) {
                    float col[3][3], old_pivot[3];
                    for (int r = 0; r < 3; r++) {
                        for (int c = 0; c < 3; c++)
                            col[r][c] = km.m[r][c];
                        old_pivot[r] = 0.35f * col[r][1];
                    }
                    float pa = pitch_deg * 0.01745329252f;
                    float ra = roll_deg * 0.01745329252f;
                    float cp = cosf(pa), sp = sinf(pa);
                    float cr = cosf(ra), sr = sinf(ra);
                    /* pitch no axis X local, after roll no Z */
                    float mid[3][3];
                    for (int r = 0; r < 3; r++) {
                        mid[r][0] = col[r][0];
                        mid[r][1] = cp * col[r][1] + sp * col[r][2];
                        mid[r][2] = -sp * col[r][1] + cp * col[r][2];
                    }
                    for (int r = 0; r < 3; r++) {
                        km.m[r][0] = cr * mid[r][0] + sr * mid[r][1];
                        km.m[r][1] = -sr * mid[r][0] + cr * mid[r][1];
                        km.m[r][2] = mid[r][2];
                        km.m[r][3] += old_pivot[r] - 0.35f * km.m[r][1];
                    }
                }
                km.m[1][3] += hop;
            }
            if (bullet_ok && race.items.karts[i].bullet_timer > 0) {
                /* Frente 42: Bullet Bill replaces kart+driver
                 * (player and bots). Same km matrix as the kart:
                 * nose +Z local like the kart, scale KART_SCALE x
                 * radius 1.0->1.4->1.0 (grows on entry, shrinks on
                 * exit). KillerItem origin is the body center
                 * (local y -0.447..0.483): lift 0.447 x Y scale so
                 * the base sits on the kart plane, flying low over
                 * the ground. Sway = original 200-frame NSBCA,
                 * per-kart phase (bullet_frames). Smoke trail
                 * (drift_fx) and blob shadow stay as they were. */
                MeshMat34 bm = km;
                float br = race.items.karts[i].bullet_radius /
                           4096.0f;
                if (br < 1.0f) br = 1.0f;
                bm.m[1][3] += 0.447f * KART_SCALE * br;
                mesh_env_set_tint(0, 0, 0);
                scene_draw_node_anim(
                    &bullet_scene, g_gs, 0, bullet_anim_idx,
                    bullet_anim_frames > 0
                        ? race.items.karts[i].bullet_frames %
                              bullet_anim_frames
                        : 0,
                    &bm, &cam, &stats);
                g_bullet_drawn++;
            } else {
                float dx = pos[0] - cam.pos[0];
                float dz = pos[2] - cam.pos[2];
                float dist = sqrtf(dx * dx + dz * dz);
                int use_driver = i == 0 && driver_ok;
                /* Frente 10: pneu redondo girando/esterçando.
                 * Giro = formula do original (kart_draw_state.c):
                 * passo/tick = razao de velocidade x 0xfa0/65536
                 * volta (teto 0,384 rad/tick), sinal da re; aqui
                 * 2 ticks por desenho (fps30). Esterco =
                 * mTurnRatio x 0xce4/65536 volta (0,316 rad). */
                {
                    static float tire_spin[RACE_KARTS];
                    RaceKart *kk = &race.karts[i];
                    float ratio = kk->speed_limit > 0
                        ? FXF(kk->vel_len) / FXF(kk->speed_limit) : 0.0f;
                    if (ratio > 1.0f) ratio = 1.0f;
                    float step = ratio * 0.3835f * 2.0f;
                    if (kk->speed < 0) step = -step;
                    tire_spin[i] += step;
                    if (tire_spin[i] > 6.2831853f)
                        tire_spin[i] -= 6.2831853f;
                    if (tire_spin[i] < 0.0f)
                        tire_spin[i] += 6.2831853f;
                    /* Frente 17: estrela arco-iris. Antes so o
                     * brilho amarelo da frente 7 marcava a
                     * estrela: o modelo ficava normal. Original
                     * pinta os 3 modelos (kart/piloto/extra) via
                     * toon sem textura, ciclando 8 cores a cada
                     * 3 frames; aqui o tinte de modulacao por
                     * vertice pinta kart (com E_* dos bots) e o
                     * P_* do jogador desenhado logo abaixo,
                     * mesma cor/ritmo (drift_fx_star_tint).
                     * Sem estrela: neutro. */
                    if (race.items.karts[i].star_timer > 0) {
                        unsigned char tint[3];
                        drift_fx_star_tint((unsigned)race.frame,
                                           tint);
                        mesh_env_set_tint(tint[0], tint[1], tint[2]);
                    } else if (race.items.karts[i].ink_timer > 0)
                        /* frente 29: tinta escurece o modelo
                         * (StartKartGesso: blend p/ difuso 0),
                         * alem do overlay na tela do jogador */
                        mesh_env_set_tint(56, 56, 72);
                    else
                        mesh_env_set_tint(0, 0, 0);
                    scene_draw_kart_ex2(&kart_scenes[i], g_gs, &km, &cam,
                                        &stats, dist, use_driver,
                                        tire_spin[i],
                                        FXF(kk->turn_ratio) * 0.3164f);
                }
                if (use_driver) {
                    /* Piloto P_* animado (NSBCA): drive = varredura de
                     * direcao (frame do meio neutro, 1 f/frame virando,
                     * 2 no drift, volta ao centro ao soltar); spin ao
                     * girar por impacto (qualquer kind: StartKartState
                     * poe anim 1) e no comeco da tinta (StartKartGesso
                     * spin 1x); win ao acertar um hit (1x) e ao
                     * terminar bem, lose ao terminar mal -- tabela
                     * gFinishResultByRank por n. de karts (8 karts:
                     * 1o-3o win, 4o-6o drive, 7o-8o lose; frente 29,
                     * antes era 1o win / 4o+ lose). Battle/Mission
                     * nao tem win/lose no original. */
                    RaceKart *pk = &race.karts[0];
                    int state = 0;
                    if (pk->spin_timer > 0 ||
                        race.items.karts[0].ink_timer > 390)
                        state = 1;
                    else if (race.player_finished &&
                             cfg.mode != MENU_MODE_BATTLE &&
                             cfg.mode != MENU_MODE_MISSION) {
                        int fr = items_finish_result(
                            race.active_karts, pk->position);
                        state = fr == 0 ? 2 : fr == 2 ? 3 : 0;
                    } else if ((int)race.frame <
                               driver_celebrate_until)
                        state = 2;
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
                            float rate = pk->drifting ? 4.0f : 2.0f; /* fps30: 2 ticks/render */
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
                            driver_anim_frame += 2; /* fps30 */
                        }
                    }
                    int face = scene_find_mat_anim(&driver_scene, "face");
                    if (face >= 0) {
                        /* frente 29: face 1 (dano) so no spin e no
                         * lose, como SetKartCharacterAnimation;
                         * win/drive = face 0 (antes win tambem
                         * mostrava a face de dano + piscada) */
                        int ff = (state == 1 || state == 3) ? 1 : 0;
                        scene_set_mat_anim(&driver_scene, face, ff);
                    }
                    MeshMat34 dkm;
                    driver_offset_matrix(&km, cfg.character,
                                         cfg.kart % 3, &dkm);
                    scene_draw_node_anim(&driver_scene, g_gs, 0, ai, frame,
                                         &dkm, &cam, &stats);
                }
            }
        }
        /* Frente 27: fantasma do jogador no TT. O reader existia
         * mas nunca era desenhado (e dividia buffer com a
         * gravacao). Kart do jogador tingido de azul-palido na
         * posicao/yaw gravados; some quando esta colado no kart
         * (largada) p/ nao brigar no z-buffer. */
        if (cfg.mode == MENU_MODE_TIME_TRIAL && ghost_play_ok &&
            kart_scene_ok[0]) {
            s32 gpos[3], gyaw;
            if (ghost_reader_at(&ghost_r, race.frame, gpos,
                                &gyaw) == 0) {
                float pos[3] = { FXF(gpos[0]), FXF(gpos[1]),
                                 FXF(gpos[2]) };
                float dx = pos[0] - FXF(race.karts[0].pos[0]);
                float dz = pos[2] - FXF(race.karts[0].pos[2]);
                float dcx = pos[0] - cam.pos[0];
                float dcz = pos[2] - cam.pos[2];
                if (dx * dx + dz * dz > 2.25f &&
                    dcx * dcx + dcz * dcz < 260.0f * 260.0f) {
                    MeshMat34 km;
                    /* Frente 41: fantasma tambem inclina --
                     * normal KCL sob ele, suavizada entre
                     * desenhos (0,25/render ~ blend 0,12/tick da
                     * fisica a 2 ticks/render); salto de normal
                     * (respawn/teleporte) ancora direto. */
                    {
                        static float gn_smooth[3] = {0, 1, 0};
                        float gn[3], vrow[3][3];
                        fx32 gy2;
                        if (race_ground_normal(&rd, gpos[0],
                                               gpos[2],
                                               gpos[1] + FX(2.0f),
                                               &gy2, gn)) {
                            float dot = gn[0] * gn_smooth[0] +
                                        gn[1] * gn_smooth[1] +
                                        gn[2] * gn_smooth[2];
                            if (dot < 0.5f) {
                                gn_smooth[0] = gn[0];
                                gn_smooth[1] = gn[1];
                                gn_smooth[2] = gn[2];
                            } else {
                                float l;
                                for (int a = 0; a < 3; a++)
                                    gn_smooth[a] +=
                                        (gn[a] - gn_smooth[a]) *
                                        0.25f;
                                l = sqrtf(gn_smooth[0] * gn_smooth[0] +
                                          gn_smooth[1] * gn_smooth[1] +
                                          gn_smooth[2] * gn_smooth[2]);
                                if (l > 0.001f)
                                    for (int a = 0; a < 3; a++)
                                        gn_smooth[a] /= l;
                            }
                        }
                        race_rows_from_yaw_normal(FXF(gyaw),
                                                  gn_smooth, vrow);
                        mesh_mat_rows_pos(&km, vrow, pos);
                    }
                    for (int r = 0; r < 3; r++)
                        for (int c = 0; c < 3; c++)
                            km.m[r][c] *= KART_SCALE;
                    mesh_env_set_tint(120, 180, 255);
                    scene_draw_kart_ex2(&kart_scenes[0], g_gs, &km,
                                        &cam, &stats,
                                        sqrtf(dcx * dcx + dcz * dcz),
                                        0, 0.0f, 0.0f);
                }
            }
        }
        mesh_env_set_tint(0, 0, 0); /* front 17: tinte only do kart */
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
                if (o->kind == 104) /* coin turns */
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
                        boss_anim_frame += 2; /* fps30 */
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
                    extra[n_extra].kind = 604; /* shadow */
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
         * focal errado -- "boxes out of place/unframed".
         * Sem o asset, sprite de fallback nas posicoes certas. */
        g_box_drawn = 0;
        if (app == ST_RACE && race.items_enabled) {
            float box_yaw = race.frame * (6.2831853f / 300.0f);
            float q_yaw = race.frame * (6.2831853f / 130.0f);
            /* frente 1: flutuacao suave da caixa (sobe/desce
             * +-0,06 unid., periodo ~75f) somada ao giro box+?. */
            float box_bob = sinf(race.frame * (6.2831853f / 75.0f))
                          * 0.06f;
            for (int i = 0; i < rd.itembox_count; i++) {
                int timer = i < RACE_MAX_IPOI ? race.ipoi_timer[i] : 0;
                if (timer > 64) continue; /* sumida (original) */
                float fade = timer > 0 ? (64 - timer) / 64.0f : 1.0f;
                float sc = FXF(rd.itembox[i].radius);
                if (sc <= 0.0f) sc = 1.0f;
                float wp[3] = { FXF(rd.itembox[i].pos[0]),
                                FXF(rd.itembox[i].pos[1]) +
                                    (0.75f + box_bob) * sc,
                                FXF(rd.itembox[i].pos[2]) };
                /* fase 17: posicao viva (201 anda por path; o
                 * estado ja inclui o +0xc000/+0x10000 do DS) */
                if (rd.itembox_obji) {
                    int oi = rd.itembox_obji[i];
                    if (oi >= 0 && oi < race.mapobj_count) {
                        wp[0] = race.mapobj[oi].pos[0] / 65536.0f;
                        wp[1] = race.mapobj[oi].pos[1] / 65536.0f
                              + box_bob * sc;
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
                g_box_drawn++;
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
                    scene_draw_model(itembox_ok == 2 ? &items_scene
                                     : &itembox_scene, g_gs,
                                     itembox_ok == 2
                                         ? items_model_idx[ITM_BOX] : 0,
                                     &mm, &cam, &stats);
                    mesh_mat_yaw_pos(&mm, q_yaw, wp);
                    for (int r = 0; r < 3; r++)
                        for (int c = 0; c < 3; c++)
                            mm.m[r][c] *= sc;
                    benv.alpha_scale = (20.0f / 31.0f) * fade;
                    mesh_set_env(&benv);
                    scene_draw_model(itembox_ok == 2 ? &items_scene
                                     : &itembox_scene, g_gs,
                                     itembox_ok == 2
                                         ? items_model_idx[ITM_QUESTION]
                                         : 1,
                                     &mm, &cam, &stats);
                    mesh_set_env(NULL);
                } else {
                    float cyv = dx * cam.up[0] + dy * cam.up[1] +
                                dz * cam.up[2];
                    float sx = cam.width * 0.5f +
                        mesh_focal_x(&cam) * cx / cz;
                    float syv = cam.height * 0.5f -
                        mesh_focal_y(&cam) * cyv / cz;
                    float sz = mesh_focal_y(&cam) * 0.47f * sc / cz;
                    float szx = sz * mesh_focal_x(&cam) /
                                mesh_focal_y(&cam);
                    if (sz < 2.0f) continue;
                    int iz = (int)(65000.0f / cz);
                    if (iz < 1) iz = 1;
                    if (iz > 65000) iz = 65000;
                    /* frente 1: sem o modelo, icone de caixa
                     * com ? da roleta (nunca quadrado liso);
                     * quadrado azul so se faltar o hud.mk2u. */
                    if (!hud_draw_item_icon(g_gs, ITEM_FAKE_BOX,
                                            sx, syv, szx, sz, iz)) {
                        int a = (int)(0x80 * fade);
                        gsKit_prim_sprite(g_gs, sx - szx, syv - sz,
                                          sx + szx, syv + sz, iz,
                                          GS_SETREG_RGBAQ(0x30, 0xB8,
                                                          0xFF, a, 0));
                    }
                }
            }
        }
        mesh_set_env(NULL);

        /* Objetos arremessados/parados + segurado/orbita + tinta
         * do blooper (analise-itens linhas 1-2). Antes nada disso
         * era desenhado: banana/casco/bomba invisiveis no mundo e
         * tinta so tinha som. */
        g_obj_drawn = 0;
        g_obj_active = 0;
        g_item3d_drawn = 0;
        if (app == ST_RACE && race.items_enabled) {
            float q_yaw2 = race.frame * (6.2831853f / 130.0f);
            for (int i = 0; i < ITEM_MAX_OBJECTS; i++) {
                const ItemObject *o = &race.items.objects[i];
                float wp[3];
                float radius;
                if (o->kind == OBJ_NONE) continue;
                g_obj_active++;
                wp[0] = FXF(o->pos[0]);
                /* Centro do icone sobre o chao: banana pousada
                 * (icone encosta na pista), casco/bomba um pouco
                 * acima; blooper/boo voam. */
                wp[1] = FXF(o->pos[1])
                      + (o->kind == OBJ_BANANA ? 0.42f
                         : o->kind == OBJ_BLOOPER ||
                           o->kind == OBJ_BOO ? 0.85f : 0.52f);
                wp[2] = FXF(o->pos[2]);
                if (o->kind == OBJ_FAKE_BOX && items_ok) {
                    /* Frente 16: fake real do original e' o quad
                     * it_f_box (xadrez com ? vermelho, distinto da
                     * caixa verdadeira), flutuando igual a caixa. */
                    wp[1] = FXF(o->pos[1]) + 0.62f
                          + sinf(race.frame * (6.2831853f / 75.0f))
                            * 0.06f;
                    draw_blob_shadow(&cam, wp[0], wp[2],
                                     FXF(o->pos[1]), 0.62f, 0.0f,
                                     0.45f, 0.45f);
                    if (draw_item_model_3d(&cam, &stats, ITM_F_BOX,
                                           wp, 1.05f, 0.0f)) {
                        g_obj_drawn++;
                        continue;
                    }
                }
                if (o->kind == OBJ_FAKE_BOX && itembox_ok) {
                    /* without items.mk2m: fake imita a box
                     * (box+question do model_itembox) */
                    float dx = wp[0] - cam.pos[0];
                    float dy = wp[1] - cam.pos[1];
                    float dz = wp[2] - cam.pos[2];
                    float cz = dx * cam.fwd[0] + dy * cam.fwd[1] +
                               dz * cam.fwd[2];
                    MeshMat34 mm;
                    MeshEnv benv;
                    if (cz < 1.5f || cz > 260.0f) continue;
                    wp[1] = FXF(o->pos[1]) + 0.75f
                          + sinf(race.frame * (6.2831853f / 75.0f))
                            * 0.06f; /* flutua equal a box */
                    memset(&benv, 0, sizeof(benv));
                    mesh_mat_yaw_pos(&mm, q_yaw2, wp);
                    benv.alpha_scale = 26.0f / 31.0f;
                    mesh_set_env(&benv);
                    scene_draw_model(itembox_ok == 2 ? &items_scene
                                     : &itembox_scene, g_gs,
                                     itembox_ok == 2
                                         ? items_model_idx[ITM_BOX] : 0,
                                     &mm, &cam, &stats);
                    benv.alpha_scale = 20.0f / 31.0f;
                    mesh_set_env(&benv);
                    scene_draw_model(itembox_ok == 2 ? &items_scene
                                     : &itembox_scene, g_gs,
                                     itembox_ok == 2
                                         ? items_model_idx[ITM_QUESTION]
                                         : 1,
                                     &mm, &cam, &stats);
                    mesh_set_env(NULL);
                    g_obj_drawn++;
                    continue;
                }
                /* Raio = meia-altura do icone 32x32 (a arte tem
                 * margem transparente, entao um pouco maior que
                 * o quadrado antigo p/ o item ler igual). */
                radius = o->kind == OBJ_SPINY_SHELL ? 0.62f
                       : o->kind == OBJ_BLOOPER ||
                         o->kind == OBJ_BOO ? 0.55f
                       : o->kind == OBJ_BOBOMB ? 0.52f
                       : o->kind == OBJ_BANANA ? 0.42f
                       : o->kind == OBJ_FAKE_BOX ? 0.50f : 0.48f;
                /* Frente 16: modelo/textura reais no mundo 3D.
                 * Bomba pisca trocando a textura (NSBTP it_bomb.2)
                 * no fuse final; azul gira a malha; blooper/boo
                 * flutuam (bob 0x5dc/frame do original). Sombra
                 * blob existente p/ quem esta no chao. */
                {
                    int slot = item_object_model((int)o->kind);
                    float mwp[3] = { wp[0], wp[1], wp[2] };
                    if (slot == ITM_BOMB && o->life < 90 &&
                        ((race.frame / 6) & 1))
                        slot = ITM_BOMB_B;
                    if (o->kind == OBJ_BLOOPER ||
                        o->kind == OBJ_BOO ||
                        o->kind == OBJ_SPINY_SHELL)
                        mwp[1] += sinf(race.frame * 0.144f +
                                       i * 1.7f) * 0.08f;
                    if (items_ok && o->kind != OBJ_BLOOPER &&
                        o->kind != OBJ_BOO) {
                        float sdx = wp[0] - cam.pos[0];
                        float sdz = wp[2] - cam.pos[2];
                        if (sdx * sdx + sdz * sdz < 70.0f * 70.0f)
                            draw_blob_shadow(&cam, wp[0], wp[2],
                                             FXF(o->pos[1]),
                                             wp[1] - FXF(o->pos[1]),
                                             0.0f, radius * 0.9f,
                                             radius * 0.9f);
                    }
                    if (draw_item_model_3d(&cam, &stats, slot, mwp,
                                           radius * 2.0f,
                                           race.frame * 0.30f)) {
                        g_obj_drawn++;
                        continue;
                    }
                }
                if (draw_item_sprite(&cam, wp, radius,
                                     item_object_icon((int)o->kind),
                                     item_object_color((int)o->kind,
                                                       o->life,
                                                       race.frame),
                                     o->kind == OBJ_BOBOMB &&
                                     o->life < 90 &&
                                     ((race.frame / 6) & 1)))
                    g_obj_drawn++;
            }
            /* item segurado behind (escudo) e triplo orbitando */
            for (int i = 0; i < race.active_karts &&
                            i < RACE_KARTS; i++) {
                const ItemKartState *ik = &race.items.karts[i];
                RaceKart *k = &race.karts[i];
                int triple = (ik->held == ITEM_GREEN_SHELL3 ||
                              ik->held == ITEM_BANANA3 ||
                              ik->held == ITEM_RED_SHELL3) &&
                             ik->held_count > 1;
                /* frente 41: item segurado/orbita nos eixos do
                 * kart inclinado (antes: plano horizontal, em
                 * rampa o escudo enterrava/flutuava) */
                float vrow[3][3];
                race_kart_visual_rows(k, vrow);
                if (triple) {
                    int n = ik->held_count > 3 ? 3 : ik->held_count;
                    for (int j = 0; j < n; j++) {
                        float ang = race.frame * 0.12f +
                                    j * (6.2831853f / n);
                        float ca = cosf(ang) * 1.6f;
                        float sa = sinf(ang) * 1.6f;
                        float wp[3];
                        for (int a = 0; a < 3; a++)
                            wp[a] = FXF(k->pos[a]) + vrow[0][a] * ca +
                                    vrow[2][a] * sa + vrow[1][a] * 0.5f;
                        if (!draw_item_model_3d(
                                &cam, &stats,
                                held_item_model((int)ik->held), wp,
                                0.88f, 0.0f))
                            (void)draw_item_sprite(
                                &cam, wp, 0.44f,
                                held_item_icon((int)ik->held),
                                held_item_color((int)ik->held), 0);
                    }
                } else if (ik->held_behind &&
                           items_held_is_throwable(ik->held)) {
                    float wp[3];
                    for (int a = 0; a < 3; a++)
                        wp[a] = FXF(k->pos[a]) - vrow[2][a] * 1.7f +
                                vrow[1][a] * 0.55f;
                    /* behind = -frente inclinada + up*0,55 */
                    /* escudo atras: modelo unitario (frente 16),
                     * icone de fallback sem o asset */
                    if (!draw_item_model_3d(
                            &cam, &stats,
                            held_item_model((int)ik->held), wp,
                            1.10f, 0.0f))
                        (void)draw_item_sprite(
                            &cam, wp, 0.55f,
                            held_item_icon((int)ik->held),
                            held_item_color((int)ik->held), 0);
                }
            }
            /* tinta do blooper na tela do jogador: veu escuro +
             * manchas, intensidade caindo nos ultimos 50f
             * (tinta some aos 400 de 450). z sob o HUD. */
            if (race.items.karts[0].ink_timer > 0) {
                static const float blobs[][4] = {
                    /* x, y, raio_x, raio_y (fracao of the screen) */
                    {0.22f, 0.30f, 0.20f, 0.24f},
                    {0.55f, 0.18f, 0.24f, 0.20f},
                    {0.82f, 0.42f, 0.20f, 0.28f},
                    {0.38f, 0.62f, 0.26f, 0.24f},
                    {0.70f, 0.78f, 0.22f, 0.20f},
                    {0.12f, 0.82f, 0.16f, 0.18f},
                };
                int ink = race.items.karts[0].ink_timer;
                float inten = ink >= 50 ? 1.0f : ink / 50.0f;
                int a_veil = (int)(0x28 * inten);
                int a_blob = (int)(0x55 * inten);
                gsKit_prim_sprite(g_gs, 0, 0, MKDS_SCREEN_W,
                                  MKDS_SCREEN_H, 65150,
                                  GS_SETREG_RGBAQ(0x0A, 0x0A, 0x14,
                                                  a_veil, 0));
                for (unsigned b = 0;
                     b < sizeof(blobs) / sizeof(blobs[0]); b++) {
                    float cx = blobs[b][0] * MKDS_SCREEN_W;
                    float cy = blobs[b][1] * MKDS_SCREEN_H;
                    float rx = blobs[b][2] * MKDS_SCREEN_W;
                    float ry = blobs[b][3] * MKDS_SCREEN_H;
                    gsKit_prim_sprite(g_gs, cx - rx, cy - ry,
                                      cx + rx, cy + ry, 65151,
                                      GS_SETREG_RGBAQ(0x08, 0x08,
                                                      0x10, a_blob,
                                                      0));
                }
            }
        }

        /* Estouro do Bullet + raios nas vitimas (sprite
         * projetado, z sob o HUD; sem tocar o placeholder de
         * itens). Flash branco curto no 1o frame do raio. */
        if (app == ST_RACE && g_thunder_fx_timer > 18)
            gsKit_prim_sprite(g_gs, 0, 0, MKDS_SCREEN_W,
                              MKDS_SCREEN_H, 65140,
                              GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF,
                                              0x30, 0));
        if (app == ST_RACE && g_thunder_fx_timer > 0) {
            for (int i = 0; i < race.active_karts && i < RACE_KARTS;
                 i++) {
                if (!(g_thunder_victims & (1u << i))) continue;
                /* zigzag of 5 segments above do kart */
                float bx = FXF(race.karts[i].pos[0]);
                float by = FXF(race.karts[i].pos[1]);
                float bz = FXF(race.karts[i].pos[2]);
                static const float zig[5] = {0.0f, 0.45f, -0.2f,
                                             0.35f, 0.0f};
                for (int sgm = 0; sgm < 5; sgm++) {
                    float wp[3] = {bx + zig[sgm],
                                   by + 3.2f - sgm * 0.55f, bz};
                    (void)draw_item_sprite(
                        &cam, wp, 0.22f, -1,
                        GS_SETREG_RGBAQ(0xFF, 0xF0, 0x40, 0x80, 0), 0);
                }
            }
        }
        if (app == ST_RACE && g_bullet_fx_timer > 0) {
            int age = 18 - g_bullet_fx_timer;
            float rad = 0.5f + age * 0.16f;
            int alpha = 0x80 - age * 6;
            if (alpha < 0) alpha = 0;
            for (int sgm = 0; sgm < 8; sgm++) {
                float a = sgm * 0.7853981f;
                float wp[3] = {g_bullet_fx_pos[0] + cosf(a) * rad,
                               g_bullet_fx_pos[1] +
                                   sinf(a) * rad * 0.6f,
                               g_bullet_fx_pos[2]};
                (void)draw_item_sprite(
                    &cam, wp, 0.30f, -1,
                    GS_SETREG_RGBAQ(0xFF, 0xD0, 0x40, alpha, 0), 0);
            }
            (void)draw_item_sprite(
                &cam, g_bullet_fx_pos, 0.55f, -1,
                GS_SETREG_RGBAQ(0xFF, 0xFF, 0xFF, alpha, 0), 0);
        }

        if (app == ST_RACE) draw_drift_fx(&cam); /* front 4 */
        if (app == ST_RACE) draw_lakitu(&cam, &stats); /* front 18 */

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
            /* Frente 15: cabecinhas + itens do minimapa. Mesma
             * transformada mundo->u/v do tracado EPOI. */
            st.active_karts = race.active_karts;
            for (int i = 0; i < RACE_KARTS; i++) {
                float u = 0.5f, v = 0.5f;
                minimap_world_to_uv(FXF(race.karts[i].pos[0]),
                                    FXF(race.karts[i].pos[2]),
                                    minx, maxx, minz, maxz, &u, &v);
                st.kart_x[i] = u;
                st.kart_y[i] = v;
                st.kart_char[i] = chars[i];
                st.kart_rank[i] = race.karts[i].position;
                /* Item mostrado do oponente, como a lista do DS:
                 * o da mao, senao efeito ativo (estrela/bullet),
                 * senao "?" se a roleta esta girando. */
                {
                    const ItemKartState *ik = &race.items.karts[i];
                    if (ik->held >= 0 && ik->held < ITEM_COUNT)
                        st.kart_held[i] = ik->held;
                    else if (ik->star_timer > 0)
                        st.kart_held[i] = ITEM_STAR;
                    else if (ik->bullet_timer > 0)
                        st.kart_held[i] = ITEM_BULLET_BILL;
                    else if (ik->roulette.state != ROULETTE_IDLE)
                        st.kart_held[i] = -2;
                    else
                        st.kart_held[i] = ITEM_NONE;
                }
            }
            /* Objetos de item no mundo sobre o mapa (celulas de
             * item da tela de baixo do DS). Ameaca = mirando no
             * jogador, ou casco/bomba/boo fechando nele a menos
             * de ~22 unidades de modelo (anel pulsante no HUD). */
            st.map_item_count = 0;
            for (int i = 0; i < ITEM_MAX_OBJECTS &&
                            st.map_item_count < 16; i++) {
                const ItemObject *o = &race.items.objects[i];
                float u, v, dx, dz, dist2;
                int threat = 0;
                if (o->kind == OBJ_NONE) continue;
                if (!minimap_world_to_uv(FXF(o->pos[0]),
                                         FXF(o->pos[2]),
                                         minx, maxx, minz, maxz,
                                         &u, &v))
                    continue;
                if (o->owner != 0 && o->target == 0)
                    threat = 1;
                else if (o->owner != 0 &&
                         (o->kind == OBJ_GREEN_SHELL ||
                          o->kind == OBJ_RED_SHELL ||
                          o->kind == OBJ_SPINY_SHELL ||
                          o->kind == OBJ_BOBOMB ||
                          o->kind == OBJ_BOO)) {
                    dx = FXF(race.karts[0].pos[0]) - FXF(o->pos[0]);
                    dz = FXF(race.karts[0].pos[2]) - FXF(o->pos[2]);
                    dist2 = dx * dx + dz * dz;
                    /* fechando: speed in the direction do player */
                    if (dist2 < 22.0f * 22.0f &&
                        FXF(o->vel[0]) * dx + FXF(o->vel[2]) * dz > 0)
                        threat = 1;
                }
                st.map_items[st.map_item_count].x = u;
                st.map_items[st.map_item_count].y = v;
                st.map_items[st.map_item_count].item_id =
                    item_object_icon(o->kind);
                st.map_items[st.map_item_count].threat = threat;
                st.map_item_count++;
            }
            st.extra[0] = 0;
            if (cfg.mode == MENU_MODE_BATTLE)
                battle_hud_text(&battle, 0, st.extra, sizeof(st.extra));
            else if (cfg.mode == MENU_MODE_MISSION) {
                /* Objetivo + progresso + tempo restante (kind 6
                 * nao tem countdown, como no original). */
                if (mission.def.kind_orig == 6)
                    snprintf(st.extra, sizeof(st.extra),
                             "MISSION: %s", mission_objective_name(
                                 mission.def.objective));
                else {
                    int left = mission.def.time_limit_frames -
                               (int)mission.elapsed_frames;
                    if (left < 0) left = 0;
                    snprintf(st.extra, sizeof(st.extra),
                             "MISSION %d/%d  %d:%02d",
                             mission.count, mission.def.target,
                             left / 3600, (left / 60) % 60);
                }
            }
            else if (cfg.mode == MENU_MODE_GRAND_PRIX && gp_active)
                snprintf(st.extra, sizeof(st.extra), "%s  track %d/4",
                         menu_cup_names[cfg.cup], gp.race_index + 1);
            /* Front 11: status tecnico only with diag ligado. */
            snprintf(st.status, sizeof(st.status), "%s",
                     diag_on() ? audio_diag_for_race() : "");
            hud_draw(g_gs, g_font, &st);
        }
        /* Line of performance of the corrida/intro: only with
         * diagnostic on (L3+R3). */
        if (diag_on()) {
            char perf[160];
            perf_overlay_line(perf, sizeof(perf));
            {
                int len = (int)strlen(perf);
                /* correcao2: obj ativos/desenhados separa spawn
                 * (ativos=0) de culling/z (ativos>desenhados). */
                snprintf(perf + len, sizeof(perf) - (size_t)len,
                         " box %d/%d ok%d en%d obj %d/%d 3d%d blt%d",
                         g_box_drawn, rd.itembox_count, itembox_ok,
                         race.items_enabled, g_obj_active,
                         g_obj_drawn, g_item3d_drawn, g_bullet_drawn);
            }
            gsKit_prim_sprite(g_gs, 120, 382, 530, 400, 65310,
                GS_SETREG_RGBAQ(0x08, 0x08, 0x10, 0x60, 0));
            g_font->Align = GSKIT_FALIGN_CENTER;
            gsKit_fontm_print_scaled(g_gs, g_font, 325, 384, 65311,
                0.42f, GS_SETREG_RGBAQ(0xB8, 0xE8, 0xB8, 0x80, 0),
                perf);
            g_font->Align = GSKIT_FALIGN_LEFT;
        }
        /* Diagnostico FPS/RAM/VRAM/CPU no topo-centro (so com
         * L3+R3; diag_overlay_draw ja retorna desligado). */
        diag_overlay_draw(4);
        pause_menu_draw(); /* panel about a scene frozen */
        } /* render_frame (intro/corrida) */
        present_frame(render_frame);
    }
    return 0;
}
