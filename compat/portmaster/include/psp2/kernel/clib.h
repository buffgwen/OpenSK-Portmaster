#ifndef OSK_PM_PSP2_KERNEL_CLIB_H
#define OSK_PM_PSP2_KERNEL_CLIB_H
int sceClibPrintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#endif
