#ifndef SHIM_KERNEL_H
#define SHIM_KERNEL_H
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
typedef int64_t s64; typedef uint64_t u64;
typedef struct { void *func; void *stack; int stack_size; void *gp_reg; int initial_priority; } ee_thread_t;
extern char _gp;
int CreateThread(ee_thread_t *th);
int StartThread(int tid, void *arg);
void ExitDeleteThread(void);
static inline void FlushCache(int m) { (void)m; }
#endif
