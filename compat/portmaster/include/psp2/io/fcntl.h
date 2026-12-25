#ifndef OSK_PM_PSP2_IO_FCNTL_H
#define OSK_PM_PSP2_IO_FCNTL_H
#include "psp2/types.h"
#define SCE_O_RDONLY 0
#define SCE_O_WRONLY 1
#define SCE_O_CREAT 0x0200
#define SCE_O_TRUNC 0x0400
SceUID sceIoOpen(const char *file, int flags, int mode);
int sceIoRead(SceUID fd, void *data, SceSize size);
int sceIoWrite(SceUID fd, const void *data, SceSize size);
int sceIoClose(SceUID fd);
#endif
