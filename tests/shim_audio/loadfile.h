#ifndef SHIM_LOAD_H
#define SHIM_LOAD_H
#include "kernel.h"
int SifLoadModule(const char *path, int argc, const char *argv);
int SifExecModuleBuffer(void *buf, u32 size, int argc, const char *argv, int *res);
#endif
