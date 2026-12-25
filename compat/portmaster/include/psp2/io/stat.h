#ifndef OSK_PM_PSP2_IO_STAT_H
#define OSK_PM_PSP2_IO_STAT_H
#include "psp2/types.h"
typedef struct SceIoStat {
    unsigned int st_mode;
    long long st_size;
} SceIoStat;
int sceIoGetstat(const char *path, SceIoStat *stat);
int sceIoMkdir(const char *path, int mode);
#endif
