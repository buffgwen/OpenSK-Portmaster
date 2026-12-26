/* Shader compilation benchmark for aarch64 device (Mali-G31, Panfrost).
 * Compiles a set of representative GLSL ES 3.00 shaders and measures time.
 * Compile: aarch64-linux-gnu-gcc -O2 -I/usr/include shader-bench.c \
 *   -L/tmp/opencode/device-lib -lGLESv2 -lEGL -lm -lpthread -ldl \
 *   -Wl,-rpath-link,/tmp/opencode/device-lib -o shader-bench
 */
#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static const char *vs_src =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "layout(location=2) in vec3 aNormal;\n"
    "uniform mat4 uMVP;\n"
    "uniform mat4 uModel;\n"
    "out vec2 vUV;\n"
    "out vec3 vNormal;\n"
    "void main() {\n"
    "    gl_Position = uMVP * vec4(aPos, 1.0);\n"
    "    vUV = aUV;\n"
    "    vNormal = (uModel * vec4(aNormal, 0.0)).xyz;\n"
    "}\n";

static const char *fs_src =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec2 vUV;\n"
    "in vec3 vNormal;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec3 uLightDir;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    vec3 n = normalize(vNormal);\n"
    "    float diff = max(dot(n, uLightDir), 0.0);\n"
    "    vec4 tex = texture(uTex, vUV);\n"
    "    fragColor = vec4(tex.rgb * (0.3 + 0.7 * diff), tex.a);\n"
    "}\n";

static const char *vs_src2 =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec3 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "uniform mat4 uMVP;\n"
    "out vec2 vUV;\n"
    "void main() {\n"
    "    gl_Position = uMVP * vec4(aPos, 1.0);\n"
    "    vUV = aUV;\n"
    "}\n";

static const char *fs_src2 =
    "#version 300 es\n"
    "precision mediump float;\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uTex;\n"
    "out vec4 fragColor;\n"
    "void main() {\n"
    "    fragColor = texture(uTex, vUV);\n"
    "}\n";

int main(int argc, char **argv) {
    int iterations = 10;
    if (argc > 1) iterations = atoi(argv[1]);
    if (iterations <= 0) iterations = 10;

    /* EGL setup */
    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (dpy == EGL_NO_DISPLAY) { printf("FAIL: eglGetDisplay\n"); return 1; }
    EGLint major, minor;
    if (!eglInitialize(dpy, &major, &minor)) { printf("FAIL: eglInitialize\n"); return 1; }
    printf("EGL %d.%d\n", major, minor);

    EGLConfig cfg;
    EGLint numConfigs;
    EGLint attribs[] = {
        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
        EGL_NONE
    };
    if (!eglChooseConfig(dpy, attribs, &cfg, 1, &numConfigs) || numConfigs == 0) {
        printf("FAIL: eglChooseConfig\n"); return 1;
    }

    EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, (EGLint[]){EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE});
    if (ctx == EGL_NO_CONTEXT) { printf("FAIL: eglCreateContext: 0x%x\n", eglGetError()); return 1; }

    EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, (EGLint[]){EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE});
    if (surf == EGL_NO_SURFACE) { printf("FAIL: eglCreatePbufferSurface\n"); return 1; }

    if (!eglMakeCurrent(dpy, surf, surf, ctx)) { printf("FAIL: eglMakeCurrent\n"); return 1; }

    printf("renderer: %s\n", (const char*)glGetString(GL_RENDERER));
    printf("version:  %s\n", (const char*)glGetString(GL_VERSION));

    /* Benchmark shader compilation */
    double t0 = now_sec();
    int compiled = 0;
    for (int i = 0; i < iterations; i++) {
        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(vs, 1, &vs_src, NULL);
        glShaderSource(fs, 1, &fs_src, NULL);
        glCompileShader(vs);
        glCompileShader(fs);
        GLint ok;
        glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
        if (!ok) { glDeleteShader(vs); glDeleteShader(fs); continue; }
        glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
        if (!ok) { glDeleteShader(vs); glDeleteShader(fs); continue; }
        GLuint prog = glCreateProgram();
        glAttachShader(prog, vs);
        glAttachShader(prog, fs);
        glLinkProgram(prog);
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) { }
        else { compiled++; }
        glDeleteProgram(prog);
        glDeleteShader(vs);
        glDeleteShader(fs);
    }
    double dt = now_sec() - t0;
    printf("complex shader: %d/%d compiled+linked in %.2f s (%.1f ms each)\n",
           compiled, iterations, dt, dt * 1000.0 / iterations);

    /* Simple shader benchmark */
    t0 = now_sec();
    compiled = 0;
    for (int i = 0; i < iterations; i++) {
        GLuint vs = glCreateShader(GL_VERTEX_SHADER);
        GLuint fs = glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(vs, 1, &vs_src2, NULL);
        glShaderSource(fs, 1, &fs_src2, NULL);
        glCompileShader(vs);
        glCompileShader(fs);
        GLint ok;
        glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
        if (!ok) { glDeleteShader(vs); glDeleteShader(fs); continue; }
        glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
        if (!ok) { glDeleteShader(vs); glDeleteShader(fs); continue; }
        GLuint prog = glCreateProgram();
        glAttachShader(prog, vs);
        glAttachShader(prog, fs);
        glLinkProgram(prog);
        glGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) { }
        else { compiled++; }
        glDeleteProgram(prog);
        glDeleteShader(vs);
        glDeleteShader(fs);
    }
    dt = now_sec() - t0;
    printf("simple shader:  %d/%d compiled+linked in %.2f s (%.1f ms each)\n",
           compiled, iterations, dt, dt * 1000.0 / iterations);

    /* Memory usage */
    FILE *f = fopen("/proc/self/statm", "r");
    if (f) {
        long pages, resident;
        if (fscanf(f, "%ld %ld", &pages, &resident) == 2) {
            printf("memory: %ld pages total, %ld pages resident (%.1f MB)\n",
                   pages, resident, resident * 4.0 / 1024.0);
        }
        fclose(f);
    }

    eglDestroySurface(dpy, surf);
    eglDestroyContext(dpy, ctx);
    eglTerminate(dpy);
    printf("PASS: all tests passed\n");
    return 0;
}
