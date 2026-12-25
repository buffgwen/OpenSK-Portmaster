/* Host audio device: SDL2 on PortMaster, silent real-time consumer for tests. */
#include "audio/device.h"
#include "platform/thread.h"

#ifdef OSK_PORTMASTER
#include <SDL.h>

static SDL_AudioDeviceID s_dev;
static u32 s_grain;

int osk_audio_device_open(u32 grain)
{
    if (s_dev)
        return 0;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
        return -1;
    SDL_AudioSpec want, got;
    SDL_zero(want);
    want.freq = 48000;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = (Uint16)(grain ? grain : 512);
    s_dev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
    if (!s_dev)
        return -1;
    s_grain = grain ? grain : 512;
    SDL_PauseAudioDevice(s_dev, 0);
    return 0;
}

int osk_audio_device_write(const s16 *buf)
{
    if (!s_dev)
        return -1;
    const Uint32 bytes = s_grain * 2u * sizeof(s16);
    /* Keep the SDL queue short: two grains is enough and avoids unbounded latency. */
    for (int i = 0; i < 2000 && SDL_GetQueuedAudioSize(s_dev) > bytes * 2u; i++)
        SDL_Delay(1);
    if (SDL_QueueAudio(s_dev, buf, bytes) != 0)
        return -1;
    return 0;
}

void osk_audio_device_close(void)
{
    if (s_dev) {
        SDL_CloseAudioDevice(s_dev);
        s_dev = 0;
    }
    s_grain = 0;
}
#else
static u32 s_grain;

int osk_audio_device_open(u32 grain)
{
    s_grain = grain;
    return 0;
}

int osk_audio_device_write(const s16 *buf)
{
    (void)buf;
    osk_thread_sleep_us((u32)((u64)s_grain * 1000000u / 48000u));
    return 0;
}

void osk_audio_device_close(void) { s_grain = 0; }
#endif
