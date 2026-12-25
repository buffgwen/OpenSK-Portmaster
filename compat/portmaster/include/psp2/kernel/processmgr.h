#ifndef OSK_PM_PSP2_KERNEL_PROCESSMGR_H
#define OSK_PM_PSP2_KERNEL_PROCESSMGR_H
#include "psp2/types.h"
int sceKernelExitProcess(int res);
SceUInt64 sceKernelGetProcessTimeWide(void);
int sceKernelPowerTick(int type);
#define SCE_KERNEL_POWER_TICK_DEFAULT 0
#endif
