#ifndef SHIM_GSINLINE_H
#define SHIM_GSINLINE_H
#include <gsKit.h>
static inline gs_rgbaq color_to_RGBAQ(u8 r, u8 g, u8 b, u8 a, float q)
{ gs_rgbaq o; o.r=r; o.g=g; o.b=b; o.a=a; o.q=q; return o; }
static inline gs_stq vertex_to_STQ(float s, float t)
{ gs_stq o; o.s=s; o.t=t; return o; }
static inline gs_xyz2 vertex_to_XYZ2(const GSGLOBAL *gs, float fx, float fy, int iz)
{ gs_xyz2 o; (void)gs; o.sx=fx; o.sy=fy; o.iz=iz; return o; }
#endif
