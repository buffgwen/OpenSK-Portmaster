/* Synthetic GLES test for aarch64 device (nuubOS, Mali-G31, Panfrost).
 * Tests: SDL2 window creation, EGL/GLES 3.1 context, rendering, swap.
 * Compile: aarch64-linux-gnu-gcc -O2 -I/usr/include sdl-gles-test.c \
 *   -L/tmp/opencode/device-lib -lSDL2 -lGLESv2 -lEGL -lm -lpthread -ldl \
 *   -Wl,-rpath-link,/tmp/opencode/device-lib -o sdl-gles-test
 */
#include <SDL2/SDL.h>
#include <GLES3/gl3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

int main(int argc, char **argv) {
    int frames = 60;
    if (argc > 1) frames = atoi(argv[1]);
    if (frames <= 0) frames = 60;

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        printf("FAIL: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

    SDL_Window *win = SDL_CreateWindow("OpenSK GL Test",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        640, 480, SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!win) {
        printf("FAIL: SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        printf("FAIL: SDL_GL_CreateContext: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_GL_MakeCurrent(win, ctx);

    printf("PASS: GL context created\n");
    printf("  renderer: %s\n", (const char*)glGetString(GL_RENDERER));
    printf("  version:  %s\n", (const char*)glGetString(GL_VERSION));
    printf("  vendor:   %s\n", (const char*)glGetString(GL_VENDOR));
    printf("  shading:  %s\n", (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION));

    /* Check extensions */
    const char *exts = (const char*)glGetString(GL_EXTENSIONS);
    printf("  half_float_linear: %s\n", strstr(exts, "OES_texture_half_float_linear") ? "yes" : "no");
    printf("  s3tc: %s\n", strstr(exts, "GL_EXT_texture_compression_s3tc") ? "yes" : "no");
    printf("  rgtc: %s\n", strstr(exts, "GL_EXT_texture_compression_rgtc") ? "yes" : "no");
    printf("  discard_fb: %s\n", strstr(exts, "EXT_discard_framebuffer") ? "yes" : "no");
    printf("  program_binary: %s\n", strstr(exts, "GL_OES_get_program_binary") ? "yes" : "no");

    /* Render frames */
    double t0 = now_sec();
    for (int i = 0; i < frames; i++) {
        float r = (i % 256) / 255.0f;
        float g = ((i * 3) % 256) / 255.0f;
        float b = ((i * 7) % 256) / 255.0f;
        glClearColor(r, g, b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        SDL_GL_SwapWindow(win);
    }
    double dt = now_sec() - t0;
    printf("PASS: rendered %d frames in %.2f s (%.1f FPS)\n", frames, dt, frames / dt);

    /* Memory usage */
    FILE *f = fopen("/proc/self/statm", "r");
    if (f) {
        long pages, resident;
        if (fscanf(f, "%ld %ld", &pages, &resident) == 2) {
            printf("  memory: %ld pages total, %ld pages resident (%.1f MB)\n",
                   pages, resident, resident * 4.0 / 1024.0);
        }
        fclose(f);
    }

    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    printf("PASS: all tests passed\n");
    return 0;
}
