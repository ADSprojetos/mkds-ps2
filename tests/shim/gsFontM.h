/* Shim de host p/ FontM (menu.c/hud.c). NAO usar no EE. */
#ifndef SHIM_GSFONTM_H
#define SHIM_GSFONTM_H
#include <tamtypes.h>
#include <gsKit.h>
typedef struct { float Spacing; } GSFONTM;
void gsKit_fontm_print_scaled(GSGLOBAL *gs, GSFONTM *font, float x,
                              float y, int z, float scale, u64 color,
                              const char *string);
#endif
