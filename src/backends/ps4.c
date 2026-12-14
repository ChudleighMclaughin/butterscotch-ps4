// PS4 backend: video through Piglet (Sony's OpenGL ES 2.0) and EGL, SDL2 only for the DualShock 4.
// OpenOrbis' SDL2 has no GL support, so the context is made by hand as in OpenOrbis' piglet sample.
#include <stdbool.h>
#include <orbis/libkernel.h>
#include <orbis/Pigletv2VSH.h>
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "log.h"
#include "platformdefs.h"
#include "gettime.h"
#include "runner_keyboard.h"

#define SCREEN_W 1920
#define SCREEN_H 1080

static Runner* g_runner;
static int32_t pigletModule = -1;
static EGLDisplay display = EGL_NO_DISPLAY;
static EGLSurface surface = EGL_NO_SURFACE;

static int32_t loadModule(const char* path) {
    int32_t handle = (int32_t) sceKernelLoadStartModule(path, 0, NULL, 0, NULL, NULL);
    logInfo("PS4: loading %s: %s (0x%08X)\n", path, handle >= 0 ? "ok" : "failed", (uint32_t) handle);
    return handle;
}

static void loadGraphicsModules(void) {
    // Retail firmware ships Piglet without its GLSL compiler, which Butterscotch needs. Like other GLES homebrew we
    // load a matching Piglet + libSceShaccVSH pair that the player copies to this folder (they are not ours to ship).
    pigletModule = loadModule("/data/self/system/common/lib/libScePigletv2VSH.sprx");
    if (pigletModule >= 0) {
        loadModule("/data/self/system/common/lib/libSceShaccVSH.sprx");
        return;
    }
    logError("PS4: libScePigletv2VSH.sprx and libSceShaccVSH.sprx are missing from /data/self/system/common/lib, "
             "shaders will not compile\n");
    char path[128];
    snprintf(path, sizeof(path), "/%s/common/lib/libScePigletv2VSH.sprx", sceKernelGetFsSandboxRandomWord());
    pigletModule = loadModule(path);
}

// A bad Piglet configuration is only reported by eglGetDisplay, so try a few, most texture memory first.
// Textures go to direct memory unless a flexible size is given; malloc lives in flexible memory.
static const struct { uint32_t systemMB, videoMB, flexibleMB; } pigletConfigs[] = {
    {128, 512, 0}, {128, 512, 64}, {250, 512, 170}, {64, 128, 64},
};

static bool configurePiglet(int i) {
    OrbisPglConfig config;
    memset(&config, 0, sizeof(config));
    config.size = sizeof(config);
    config.flags = ORBIS_PGL_FLAGS_USE_COMPOSITE_EXT | 0x60;
    if (pigletConfigs[i].flexibleMB) config.flags |= ORBIS_PGL_FLAGS_USE_FLEXIBLE_MEMORY;
    config.processOrder = 1;
    config.systemSharedMemorySize = (uint64_t) pigletConfigs[i].systemMB << 20;
    config.videoSharedMemorySize = (uint64_t) pigletConfigs[i].videoMB << 20;
    config.maxMappedFlexibleMemory = (uint64_t) pigletConfigs[i].flexibleMB << 20;
    config.drawCommandBufferSize = 1 << 20;
    config.lcueResourceBufferSize = 1 << 20;
    config.dbgPosCmd_0x40 = SCREEN_W;
    config.dbgPosCmd_0x44 = SCREEN_H;
    config.unk_0x5C = 2;
    return scePigletSetConfigurationVSH(&config);
}

static bool initGraphics(void) {
    loadGraphicsModules();
    if (pigletModule < 0) return false;

    for (int i = 0; i < (int) (sizeof(pigletConfigs) / sizeof(pigletConfigs[0])) && display == EGL_NO_DISPLAY; i++) {
        if (!configurePiglet(i)) continue;
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        logInfo("PS4: Piglet %u MB system, %u MB video, %u MB flexible: %s\n", pigletConfigs[i].systemMB,
                pigletConfigs[i].videoMB, pigletConfigs[i].flexibleMB, display != EGL_NO_DISPLAY ? "ok" : "failed");
    }
    if (display == EGL_NO_DISPLAY) return false;

    EGLint major, minor;
    if (!eglInitialize(display, &major, &minor) || !eglBindAPI(EGL_OPENGL_ES_API)) return false;
    // Frames are paced by the runner; a swap interval of 1 is known to hang eglSwapBuffers on some setups.
    eglSwapInterval(display, 0);

    static const EGLint depthStencil[][2] = {{24, 8}, {24, 0}, {16, 0}, {0, 0}};
    EGLConfig config = NULL;
    EGLint count = 0;
    for (int i = 0; i < 4 && count < 1; i++) {
        const EGLint attribs[] = {
            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
            EGL_DEPTH_SIZE, depthStencil[i][0], EGL_STENCIL_SIZE, depthStencil[i][1],
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE,
        };
        if (!eglChooseConfig(display, attribs, &config, 1, &count)) count = 0;
    }
    if (count < 1) return false;

    static OrbisPglWindow window = {.uID = 0, .uWidth = SCREEN_W, .uHeight = SCREEN_H};
    surface = eglCreateWindowSurface(display, config, &window, NULL);
    const EGLint contextAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, contextAttribs);
    if (surface == EGL_NO_SURFACE || context == EGL_NO_CONTEXT || !eglMakeCurrent(display, surface, surface, context)) {
        logError("PS4: EGL setup failed: 0x%04X\n", (unsigned) eglGetError());
        return false;
    }
    logInfo("PS4: EGL %d.%d, %s\n", major, minor, (const char*) glGetString(GL_VERSION));
    logInfo("PS4: GL extensions: %s\n", (const char*) glGetString(GL_EXTENSIONS));
    return true;
}

bool platformInit(MAYBE_UNUSED int32_t reqW, MAYBE_UNUSED int32_t reqH, MAYBE_UNUSED const char* title,
                  MAYBE_UNUSED bool headless, MAYBE_UNUSED bool fullscreen) {
    logInfo("PS4: platformInit\n");
    if (SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_TIMER) != 0) logError("PS4: SDL_Init failed: %s\n", SDL_GetError());
    // OpenOrbis' SDL2 sends no SDL_JOYDEVICEADDED for a pad that is already connected, so open it now.
    logInfo("PS4: %d pad(s)\n", SDL_NumJoysticks());
    if (SDL_NumJoysticks() > 0) SDL_JoystickOpen(0);
    logInfo("PS4: loading Piglet\n");
    if (!initGraphics()) {
        logError("PS4: could not create the OpenGL ES context\n");
        return false;
    }
    return true;
}

void platformExit(void) {
    SDL_Quit();
}

void platformInitFunctions(Runner* runner) {
    g_runner = runner;
    runner->currentCursor = GML_CR_DEFAULT;
}

bool platformGetWindowSize(int32_t* outW, int32_t* outH) {
    if (!outW || !outH) return false;
    *outW = SCREEN_W;
    *outH = SCREEN_H;
    return true;
}

bool platformGetScaledWindowSize(int32_t* outW, int32_t* outH) {
    return platformGetWindowSize(outW, outH);
}

// The screen is always 1080p; the renderer letterboxes the game into it.
void platformSetWindowSize(MAYBE_UNUSED int32_t width, MAYBE_UNUSED int32_t height) {}

void platformSetWindowTitle(MAYBE_UNUSED const char* title) {}

void platformGetMousePos(double* xPos, double* yPos) {
    *xPos = 0.0;
    *yPos = 0.0;
}

void platformSwapBuffers(void) {
    eglSwapBuffers(display, surface);
}

void* platformGetProcAddress(const char* name) {
    // Core ES 2.0 functions are plain exports of the Piglet module; extensions come from eglGetProcAddress.
    void* address = NULL;
    if (sceKernelDlsym(pigletModule, name, &address) == 0 && address) return address;
    return (void*) eglGetProcAddress(name);
}

// SDL-PS4 joystick buttons (map in NOTES.md) -> the keys DELTARUNE and UNDERTALE read on PC.
static const int32_t buttonKeys[] = {
    [0] = 'Z', [1] = 'X', [3] = 'C', [9] = 'C', // Cross, Circle, Triangle, Options
    [13] = VK_UP, [14] = VK_DOWN, [15] = VK_LEFT, [16] = VK_RIGHT,
};

static void stickToKeys(int8_t* dir, int32_t value, int32_t negativeKey, int32_t positiveKey) {
    int8_t newDir = value < -16000 ? -1 : value > 16000 ? 1 : 0;
    if (newDir == *dir) return;
    if (*dir) RunnerKeyboard_onKeyUp(g_runner->keyboard, *dir < 0 ? negativeKey : positiveKey);
    if (newDir) RunnerKeyboard_onKeyDown(g_runner->keyboard, newDir < 0 ? negativeKey : positiveKey);
    *dir = newDir;
}

bool platformHandleEvents(void) {
    // shortcut: the stick and the d-pad share arrow keys, so releasing one while holding the other drops the key.
    static int8_t stickX, stickY;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if ((e.type == SDL_JOYBUTTONDOWN || e.type == SDL_JOYBUTTONUP) &&
            e.jbutton.button < sizeof(buttonKeys) / sizeof(buttonKeys[0]) && buttonKeys[e.jbutton.button]) {
            int32_t key = buttonKeys[e.jbutton.button];
            if (e.type == SDL_JOYBUTTONDOWN) RunnerKeyboard_onKeyDown(g_runner->keyboard, key);
            else RunnerKeyboard_onKeyUp(g_runner->keyboard, key);
        } else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis == 0) {
            stickToKeys(&stickX, e.jaxis.value, VK_LEFT, VK_RIGHT);
        } else if (e.type == SDL_JOYAXISMOTION && e.jaxis.axis == 1) {
            stickToKeys(&stickY, e.jaxis.value, VK_UP, VK_DOWN);
        }
    }
    return false;
}

void platformSleepUntil(uint64_t time) {
    int64_t remaining = (int64_t) (time - nowNanos());
    if (remaining > 2000000) SDL_Delay((uint32_t) ((remaining - 1000000) / 1000000));
    while (nowNanos() < time) YIELD();
}
