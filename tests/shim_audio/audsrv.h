#ifndef SHIM_AUDSRV_H
#define SHIM_AUDSRV_H
typedef struct { int pitch; int loop; int channels; } audsrv_adpcm_t;
int audsrv_init(void);
int audsrv_adpcm_init(void);
int audsrv_set_volume(int vol);
int audsrv_load_adpcm(audsrv_adpcm_t *a, void *buf, int size);
int audsrv_ch_play_adpcm(int ch, audsrv_adpcm_t *a);
int audsrv_adpcm_set_volume_and_pan(int ch, int vol, int pan);
const char *audsrv_get_error_string(void);
#endif
