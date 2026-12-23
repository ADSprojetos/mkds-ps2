/* DualShock 2 via libpad (porta 0, slot 0).
 * Botoes ja devolvidos "pressed = bit set" (libpad usa ativo-baixo).
 * Analogicos normalizados -1..1 com deadzone larga (pad_axis.h).
 *
 * FASE 3.3 (video do Rhuan): "o analogico desligado fica puxando
 * pra esquerda". Causa: com o analogico desligado (modo digital)
 * os bytes ljoy/rjoy nao valem -- no PCSX2 vem 0, que normalizado
 * e' -1 (esquerda total). Correcoes:
 *  1. pede o modo DualShock travado (padSetMainMode, igual aos
 *     samples do ps2sdk), tentando de novo a cada ~1 s enquanto
 *     o pad estiver em modo digital;
 *  2. se mesmo assim estiver digital, IGNORA os bytes do
 *     analogico (eixo 0) e quem dirige e' o D-Pad;
 *  3. deadzone central larga (92..164) com reescala: analogico
 *     solto/descalibrado nao puxa o kart. */
#include <libpad.h>
#include <string.h>
#include "mkds_ps2.h"
#include "pad_axis.h"

static char pad_buf[256] __attribute__((aligned(64)));
static u16 prev_buttons = 0;
static int retry_frames = 0; /* p/ re-pedir o mode DualShock */
static int rpc_allowed = 1; /* phase 21: main pause RPC extra no load audio */
void pad_input_set_rpc_allowed(int allowed) { rpc_allowed = allowed; }

/* Frente 26: vibracao (a opcao "Rumble" do menu/save existia
 * mas nenhum actuator era acionado -- opcao morta). Pulso curto
 * por evento (colisao/acerto de item no jogador, main.c), nunca
 * RPC por frame: padSetActDirect so no inicio e no fim do
 * pulso, e so com rpc_allowed (fase 21) e pad estavel analogico.
 * Align uma vez (samples ps2sdk: actAlign[0]=0 motor pequeno,
 * [1]=1 motor grande, resto 0xff); sem actuator/falha = mudo,
 * sem retry infinito. O DS nao tem vibracao de fabrica: isto e'
 * extra do DualShock, desligavel na opcao (save.options[3]). */
static int act_ready = 0;   /* align done with sucesso */
static int act_tries = 0;   /* attempts of align (cap) */
static int act_wait = 0;    /* espacamento between attempts */
static int rumble_frames = 0;
static unsigned char rumble_big = 0;

static void rumble_send(unsigned char big)
{
    char act[6] = { 0, (char)big, 0, 0, 0, 0 };
    padSetActDirect(0, 0, act);
}

void pad_input_rumble_pulse(int big, int frames)
{
    if (!act_ready || !rpc_allowed || frames <= 0)
        return;
    if (big < 0) big = 0;
    if (big > 255) big = 255;
    /* Pulso em andamento mais forte/longo nao e' cortado por
     * evento menor (colisao repetida nao vira RPC repetido). */
    if (rumble_frames > 0 && big <= rumble_big &&
        frames <= rumble_frames)
        return;
    rumble_big = (unsigned char)big;
    rumble_frames = frames;
    rumble_send(rumble_big);
}

void pad_input_rumble_stop(void)
{
    if (rumble_frames > 0 && act_ready && rpc_allowed)
        rumble_send(0);
    rumble_frames = 0;
    rumble_big = 0;
}

int pad_input_init(void)
{
    padInit(0);
    return padPortOpen(0, 0, pad_buf);
}

/* st.mode: nibble alto = tipo (0x73 DualShock analogico,
 * 0x53 analogico, 0x41 digital). So nesses dois os bytes dos
 * analogicos sao validos. */
static int analog_on(const struct padButtonStatus *st)
{
    int type = (st->mode >> 4) & 0xF;
    if (type != PAD_TYPE_DUALSHOCK && type != PAD_TYPE_ANALOG)
        return 0;
    /* PCSX2 com analogico desligado as vezes reporta o tipo mas
     * zera os 4 bytes: isso e' neutro, nao esquerda/cima total. */
    if (st->ljoy_h == 0 && st->ljoy_v == 0 &&
        st->rjoy_h == 0 && st->rjoy_v == 0)
        return 0;
    return 1;
}

void pad_input_poll(MkdsPad *out)
{
    struct padButtonStatus st;
    memset(out, 0, sizeof(*out));
    memset(&st, 0, sizeof(st));

    int state = padGetState(0, 0);
    if (state != PAD_STATE_STABLE && state != PAD_STATE_FINDCTP1) {
        /* NAO resetar prev_buttons: resetar fazia a borda "pressed"
         * repetir a cada frame instavel com o botao segurado -- era
         * o SELECT ciclando o minimapa ate sumir (video fase 2.1). */
        return;
    }
    if (!padRead(0, 0, &st))
        return; /* idem: mantem prev_buttons */
    out->connected = 1;
    out->buttons = (u16)~st.btns;
    out->pressed = (u16)(out->buttons & ~prev_buttons);
    prev_buttons = out->buttons;

    int analog = analog_on(&st);
    /* Fase 20: no maximo 5 pedidos de modo DualShock. Repetir
     * RPC ao padman p/ sempre no loop do titulo e' risco de
     * prender input; sem analogico o D-Pad dirige igual. */
    static int mode_tries = 0;
    if (!analog && rpc_allowed && mode_tries < 5 && ++retry_frames >= 60) {
        mode_tries++;
        /* Pede o DualShock travado (o usuario nao precisa apertar
         * o botao ANALOG). Se o pad nao tiver esse modo, a chamada
         * falha em silencio e o D-Pad continua dirigindo. */
        retry_frames = 0;
        padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
    }
    out->lx = pad_axis_normalize(st.ljoy_h, analog);
    out->ly = pad_axis_normalize(st.ljoy_v, analog);
    out->rx = pad_axis_normalize(st.rjoy_h, analog);
    out->ry = pad_axis_normalize(st.rjoy_v, analog);

    /* Frente 26: D-Pad tem prioridade sobre o analogico (antes
     * so entrava com o analogico exatamente neutro -- stick
     * levemente fora do centro anulava o digital, inclusive a
     * correcao de snaking). Opostos juntos se anulam. Ver
     * pad_axis_merge_dpad. */
    out->lx = pad_axis_merge_dpad(out->lx,
        (out->buttons & PAD_LEFT) != 0,
        (out->buttons & PAD_RIGHT) != 0);
    out->ly = pad_axis_merge_dpad(out->ly,
        (out->buttons & PAD_UP) != 0,
        (out->buttons & PAD_DOWN) != 0);

    /* Vibracao: align 1x quando o pad esta estavel/analogico
     * (teto de tentativas, igual ao pedido de modo DualShock) e
     * contagem do pulso p/ desligar sem RPC por frame. */
    if (analog && rpc_allowed && !act_ready && act_tries < 5 &&
        ++act_wait >= 60) {
        act_wait = 0;
        act_tries++;
        if (padInfoAct(0, 0, -1, 0) != 0) {
            char align[6] = { 0, 1, (char)0xff, (char)0xff,
                              (char)0xff, (char)0xff };
            if (padSetActAlign(0, 0, align))
                act_ready = 1;
        }
    }
    if (rumble_frames > 0 && --rumble_frames == 0) {
        rumble_big = 0;
        if (act_ready && rpc_allowed)
            rumble_send(0);
    }
}
