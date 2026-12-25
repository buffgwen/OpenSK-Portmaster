/* Minimal SceDisplay API for the PortMaster platform shim. */
#ifndef OSK_PM_PSP2_DISPLAY_H
#define OSK_PM_PSP2_DISPLAY_H

#include "psp2/types.h"

typedef enum SceDisplaySetBufSync {
    SCE_DISPLAY_SETBUF_IMMEDIATE = 0,
    SCE_DISPLAY_SETBUF_NEXTFRAME = 1
} SceDisplaySetBufSync;

#define SCE_DISPLAY_PIXELFORMAT_A8B8G8R8 0

typedef struct SceDisplayFrameBuf {
    SceSize size;
    void *base;
    SceUInt32 pitch;
    SceUInt32 pixelformat;
    SceUInt32 width;
    SceUInt32 height;
} SceDisplayFrameBuf;

int sceDisplaySetFrameBuf(const SceDisplayFrameBuf *pParam, SceDisplaySetBufSync sync);
int sceDisplayWaitSetFrameBufMulti(SceUInt32 vcount);
int sceDisplayGetVcount(void);

#endif
