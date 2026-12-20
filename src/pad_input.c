/* DualShock 2 via libpad (porta 0, slot 0).
 * Botoes ja devolvidos "pressionado = bit ligado" (libpad usa ativo-baixo).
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
static int retry_frames = 0; /* p/ re-pedir o modo DualShock */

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
    if (!analog && ++retry_frames >= 60) {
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

    /* D-Pad tambem alimenta a direcao (digital 8 direcoes), se o
     * analogico estiver neutro/desligado - sem vies: esquerda e
     * direita juntas se anulam. */
    if (out->lx == 0.0f) {
        int l = (out->buttons & PAD_LEFT) != 0;
        int r = (out->buttons & PAD_RIGHT) != 0;
        out->lx = (float)(r - l);
    }
    if (out->ly == 0.0f) {
        int u = (out->buttons & PAD_UP) != 0;
        int d = (out->buttons & PAD_DOWN) != 0;
        out->ly = (float)(d - u);
    }
}
