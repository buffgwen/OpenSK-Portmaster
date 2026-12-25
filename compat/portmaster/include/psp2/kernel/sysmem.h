/* Minimal SceKernelMemBlock API for the PortMaster platform shim. */
#ifndef OSK_PM_PSP2_SYSMEM_H
#define OSK_PM_PSP2_SYSMEM_H

#include "psp2/types.h"

typedef enum SceKernelMemBlockType {
    SCE_KERNEL_MEMBLOCK_TYPE_USER_RW = 0,
    SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE = 1,
    SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW = 2,
    SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW = 3
} SceKernelMemBlockType;

typedef struct SceKernelFreeMemorySizeInfo {
    SceSize size;
    SceUInt32 size_user;
    SceUInt32 size_cdram;
    SceUInt32 size_phycont;
} SceKernelFreeMemorySizeInfo;

#define SCE_UID_INVALID_UID (-1)

SceUID sceKernelAllocMemBlock(const char *name, SceKernelMemBlockType type, SceSize size, void *opt);
int sceKernelGetMemBlockBase(SceUID uid, void **basep);
int sceKernelFreeMemBlock(SceUID uid);
int sceKernelGetFreeMemorySize(SceKernelFreeMemorySizeInfo *info);

#endif
