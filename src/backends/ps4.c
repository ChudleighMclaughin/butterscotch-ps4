// PS4 backend: video through Piglet (Sony's OpenGL ES 2.0) and EGL, the DualShock 4 through scePad.
// SDL only for audio (mojoAL plays through it); OpenOrbis' SDL2 has no GL, and its joystick init hung (Phase 3 notes).
#include <stdbool.h>
#include <orbis/libkernel.h>
#include <orbis/Pigletv2VSH.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <SDL2/SDL.h>
#include <stdio.h>
#include <string.h>

#include "common.h"
#include "log.h"
#include "platformdefs.h"
#include "gettime.h"
#include "runner.h"
#include "runner_keyboard.h"

#define SCREEN_W 1920
#define SCREEN_H 1080

static Runner* g_runner;
static int32_t pigletModule = -1;
static EGLDisplay display = EGL_NO_DISPLAY;
static EGLSurface surface = EGL_NO_SURFACE;
void ps4GlStatsInstall(void);
void ps4GlStatsFormat(char* out, size_t size, int frames);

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

static int32_t audioOutModule = -1;

// OpenOrbis' SDL audio driver plays each block with sceAudioOutOutput(port, block), then calls
// sceAudioOutOutput(port, NULL) to wait until that block has finished, so the port sits empty while the next block
// is mixed: choppy, crackly sound. sceAudioOutOutput(port, block) already waits for the previous block, so
// defining it here (SDL links to ours) and skipping the NULL waits keeps one block queued. Nothing else calls it.
int32_t sceAudioOutOutput(int32_t port, const void* block) {
    static int32_t (*realOutput)(int32_t, const void*);
    if (!block) return 0;
    if (!realOutput && sceKernelDlsym(audioOutModule, "sceAudioOutOutput", (void**) &realOutput) != 0) {
        static bool logged;
        if (!logged) logError("PS4: sceAudioOutOutput not found, no sound\n");
        logged = true;
        return -1;
    }
    return realOutput(port, block);
}

static int32_t pad = -1;

static void initPad(void) {
    int32_t user = -1;
    logInfo("PS4: user service 0x%08X\n", (uint32_t) sceUserServiceInitialize(NULL));
    logInfo("PS4: initial user 0x%08X (%d)\n", (uint32_t) sceUserServiceGetInitialUser(&user), user);
    logInfo("PS4: scePadInit 0x%08X\n", (uint32_t) scePadInit());
    pad = scePadOpen(user, 0, 0, NULL);
    logInfo("PS4: pad handle 0x%08X\n", (uint32_t) pad);
}

bool platformInit(MAYBE_UNUSED int32_t reqW, MAYBE_UNUSED int32_t reqH, MAYBE_UNUSED const char* title,
                  MAYBE_UNUSED bool headless, MAYBE_UNUSED bool fullscreen) {
    // The game select menu starts the platform before the runner does.
    static bool started;
    if (started) return true;
    started = true;
    logInfo("PS4: platformInit\n");
    // With Piglet's fself rights these system libraries are not loaded for us (Ship of Harkinian's PS4 port does
    // the same), and calling into one that isn't loaded hangs.
    static const char* const systemModules[] = {"libSceSysCore", "libSceMbus", "libSceIpmi", "libSceSystemService",
                                                "libSceUserService", "libSceAudioOut", "libScePad"};
    for (size_t i = 0; i < sizeof(systemModules) / sizeof(systemModules[0]); i++) {
        char path[128];
        snprintf(path, sizeof(path), "/%s/common/lib/%s.sprx", sceKernelGetFsSandboxRandomWord(), systemModules[i]);
        int32_t handle = loadModule(path);
        if (strcmp(systemModules[i], "libSceAudioOut") == 0) audioOutModule = handle;
    }
    initPad();
    // mojoAL starts and stops SDL audio for every data.win; on the PS4 a second start of the audio driver hangs
    // (game_change to a chapter froze). Holding it open from here makes mojoAL only reopen the device.
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) logError("PS4: SDL audio failed to start: %s\n", SDL_GetError());
    logInfo("PS4: SDL audio started\n");
    logInfo("PS4: loading Piglet\n");
    if (!initGraphics()) {
        logError("PS4: could not create the OpenGL ES context\n");
        return false;
    }
    return true;
}

// Leaving a game returns to the game select menu, and restarting SDL audio hung (Phase 3), so the platform stays up
// until the app closes.
void platformExit(void) {}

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

// ===[ Performance line, once a second in log.txt ]===
// fps below room speed = the game is too slow. Then: cpu = game logic + draw calls per frame, waiting for gpu = GPU
// work plus the wait for a free display buffer, swap = time blocked presenting, idle = time left over for sleeping.
// (Not EXT_disjoint_timer_query: on Piglet it spans the display wait too and read 33.3 ms every frame.)
static uint64_t sleptNanos;

void platformSwapBuffers(void) {
    static uint64_t windowStart, lastSwapEnd, slowestFrame, swapNanos, finishNanos, lowestFreeMemory = UINT64_MAX;
    static int32_t frames;
    ps4GlStatsInstall();
    // Waiting for the GPU keeps at most one frame queued, so a button press shows on the next frame.
    uint64_t finishStart = nowNanos();
    glFinish();
    uint64_t swapStart = nowNanos();
    finishNanos += swapStart - finishStart;
    eglSwapBuffers(display, surface);
    uint64_t swapEnd = nowNanos();
    if (lastSwapEnd && swapEnd - lastSwapEnd > slowestFrame) slowestFrame = swapEnd - lastSwapEnd;
    swapNanos += swapEnd - swapStart;
    lastSwapEnd = swapEnd;
    frames++;
    if (!windowStart) windowStart = swapEnd;
    uint64_t window = swapEnd - windowStart;
    if (window < 1000000000) return;

    size_t freeMemory = 0;
    // OpenOrbis declares the argument as size_t; the kernel takes a size_t* to write into.
    sceKernelAvailableFlexibleMemorySize((size_t) &freeMemory);
    if (freeMemory < lowestFreeMemory) lowestFreeMemory = freeMemory;
    double cpu = (double) (window - sleptNanos - swapNanos - finishNanos) / 1e6 / frames;
    logInfo("PS4: %d fps (room speed %.0f) | cpu %.1f ms/frame | waiting for gpu %.1f ms | swap %.1f ms | "
            "idle %.0f%% | slowest frame %.1f ms | free memory %zu MB (lowest %zu MB)\n",
            frames, Runner_getEffectiveGameSpeed(g_runner), cpu,
            finishNanos / 1e6 / frames, swapNanos / 1e6 / frames, 100.0 * sleptNanos / window,
            slowestFrame / 1e6, freeMemory >> 20, (size_t) (lowestFreeMemory >> 20));
    char glCalls[256];
    ps4GlStatsFormat(glCalls, sizeof(glCalls), frames);
    logInfo("PS4: %s\n", glCalls);
    windowStart = swapEnd;
    slowestFrame = swapNanos = finishNanos = sleptNanos = 0;
    frames = 0;
}

void* platformGetProcAddress(const char* name) {
    // Core ES 2.0 functions are plain exports of the Piglet module; extensions come from eglGetProcAddress.
    void* address = NULL;
    if (sceKernelDlsym(pigletModule, name, &address) == 0 && address) return address;
    return (void*) eglGetProcAddress(name);
}

// DualShock 4 -> the keys DELTARUNE and UNDERTALE read on PC. The left stick counts as the d-pad.
static const struct { int32_t key; uint32_t buttons; } padKeys[] = {
    {'Z', ORBIS_PAD_BUTTON_CROSS},
    {'X', ORBIS_PAD_BUTTON_CIRCLE},
    {'C', ORBIS_PAD_BUTTON_TRIANGLE | ORBIS_PAD_BUTTON_OPTIONS},
    {VK_UP, ORBIS_PAD_BUTTON_UP},
    {VK_DOWN, ORBIS_PAD_BUTTON_DOWN},
    {VK_LEFT, ORBIS_PAD_BUTTON_LEFT},
    {VK_RIGHT, ORBIS_PAD_BUTTON_RIGHT},
};

static void openPauseMenu(void);

bool platformHandleEvents(void) {
    static bool keyHeld[sizeof(padKeys) / sizeof(padKeys[0])];
    static bool touchpadHeld;
    OrbisPadData data;
    if (pad < 0 || scePadReadState(pad, &data) != 0) return false;

    bool touchpad = (data.buttons & ORBIS_PAD_BUTTON_TOUCH_PAD) != 0;
    if (touchpad && !touchpadHeld) {
        openPauseMenu();
        if (scePadReadState(pad, &data) != 0) return false; // the menu took a while: read the pad fresh
        touchpad = (data.buttons & ORBIS_PAD_BUTTON_TOUCH_PAD) != 0;
    }
    touchpadHeld = touchpad;

    uint32_t buttons = data.buttons;
    if (data.leftStick.x < 64) buttons |= ORBIS_PAD_BUTTON_LEFT;
    if (data.leftStick.x > 192) buttons |= ORBIS_PAD_BUTTON_RIGHT;
    if (data.leftStick.y < 64) buttons |= ORBIS_PAD_BUTTON_UP;
    if (data.leftStick.y > 192) buttons |= ORBIS_PAD_BUTTON_DOWN;

    for (size_t i = 0; i < sizeof(padKeys) / sizeof(padKeys[0]); i++) {
        bool held = (buttons & padKeys[i].buttons) != 0;
        if (held == keyHeld[i]) continue;
        if (held) RunnerKeyboard_onKeyDown(g_runner->keyboard, padKeys[i].key);
        else RunnerKeyboard_onKeyUp(g_runner->keyboard, padKeys[i].key);
        keyHeld[i] = held;
    }
    return false;
}

// ===[ Menus: game select before the runner starts, and the touchpad pause menu ]===
// shortcut: blocky 5x7 letters drawn as scissored clears, no textures or shaders; replace when the menu gets styled.
static const char fontLetters[] = "ACDEGLMNRSTU";
static const uint8_t font[][7] = {
    {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}, // A
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}, // C
    {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E}, // D
    {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}, // E
    {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}, // G
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}, // L
    {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}, // M
    {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}, // N
    {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}, // R
    {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}, // S
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}, // T
    {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}, // U
};

static void drawRect(int x, int y, int w, int h, float r, float g, float b) {
    glScissor(x, SCREEN_H - y - h, w, h); // GL counts y from the bottom
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void drawText(const char* text, int centerY, int scale, float r, float g, float b) {
    int x = (SCREEN_W - (int) strlen(text) * 6 * scale) / 2;
    for (; *text; text++, x += 6 * scale) {
        const char* letter = strchr(fontLetters, *text);
        if (!letter) continue;
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (font[letter - fontLetters][row] & (0x10 >> col))
                    drawRect(x + col * scale, centerY - 7 * scale / 2 + row * scale, scale, scale, r, g, b);
    }
}

// Returns the chosen item, or -1 when cancelButtons close the menu (or nothing can be chosen). Cross and cancel act
// on release, so the game never sees them still held as a new press.
static int runMenu(const char* const labels[], const bool enabled[], int count, uint32_t cancelButtons) {
    int selected = 0;
    while (selected < count && !enabled[selected]) selected++;
    if (selected == count) return -1;

    uint32_t lastButtons = UINT32_MAX; // ignore whatever is held when the menu opens
    uint32_t armed = 0;
    for (;;) {
        OrbisPadData data;
        uint32_t buttons = 0;
        if (pad >= 0 && scePadReadState(pad, &data) == 0) {
            buttons = data.buttons;
            if (data.leftStick.y < 64) buttons |= ORBIS_PAD_BUTTON_UP;
            if (data.leftStick.y > 192) buttons |= ORBIS_PAD_BUTTON_DOWN;
        }
        uint32_t pressed = buttons & ~lastButtons;
        lastButtons = buttons;
        int step = (pressed & ORBIS_PAD_BUTTON_DOWN) ? 1 : (pressed & ORBIS_PAD_BUTTON_UP) ? count - 1 : 0;
        for (int i = (selected + step) % count; step && i != selected; i = (i + step) % count)
            if (enabled[i]) { selected = i; break; }
        armed |= pressed & (ORBIS_PAD_BUTTON_CROSS | cancelButtons);
        uint32_t released = armed & ~buttons;
        if (released & ORBIS_PAD_BUTTON_CROSS) return selected;
        if (released) return -1;

        glDisable(GL_SCISSOR_TEST);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        for (int i = 0; i < count; i++) {
            int y = SCREEN_H / 2 + (2 * i - count + 1) * 90;
            if (!enabled[i]) drawText(labels[i], y, 10, 0.25f, 0.25f, 0.25f);
            else if (i == selected) drawText(labels[i], y, 10, 1.0f, 1.0f, 0.0f);
            else drawText(labels[i], y, 10, 1.0f, 1.0f, 1.0f);
        }
        glDisable(GL_SCISSOR_TEST);
        eglSwapBuffers(display, surface);
        sceKernelUsleep(16000);
    }
}

int ps4PickGame(const char* const labels[], const bool present[], int count) {
    if (!platformInit(SCREEN_W, SCREEN_H, "", false, true)) return -1;
    return runMenu(labels, present, count, 0);
}

// Touchpad in game: the game and its sound stop until the menu closes. Circle or the touchpad resumes.
static void openPauseMenu(void) {
    // SDL device ids are small numbers; mojoAL opens one. Pausing the device leaves the game's own paused sounds alone.
    bool paused[8] = {0};
    for (SDL_AudioDeviceID id = 1; id < 8; id++)
        if ((paused[id] = SDL_GetAudioDeviceStatus(id) == SDL_AUDIO_PLAYING)) SDL_PauseAudioDevice(id, 1);

    // The renderer's GL state, put back before it draws the next frame.
    GLint framebuffer, scissorBox[4];
    GLfloat clearColor[4];
    GLboolean colorMask[4], scissorTest = glIsEnabled(GL_SCISSOR_TEST);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
    glGetIntegerv(GL_SCISSOR_BOX, scissorBox);
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clearColor);
    glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    static const char* const labels[] = {"RESUME", "GAME SELECT"};
    static const bool enabled[] = {true, true};
    int choice = runMenu(labels, enabled, 2, ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_TOUCH_PAD);
    if (choice == 1) {
        logInfo("PS4: back to game select\n");
        g_runner->shouldExit = true; // loop() frees the game and returns to main's game select
    }

    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) framebuffer);
    glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);
    glClearColor(clearColor[0], clearColor[1], clearColor[2], clearColor[3]);
    glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
    if (scissorTest) glEnable(GL_SCISSOR_TEST);
    for (SDL_AudioDeviceID id = 1; id < 8; id++)
        if (paused[id]) SDL_PauseAudioDevice(id, 0);
}

void platformSleepUntil(uint64_t time) {
    uint64_t start = nowNanos();
    int64_t remaining = (int64_t) (time - nowNanos());
    if (remaining > 2000000) sceKernelUsleep((uint32_t) ((remaining - 1000000) / 1000));
    while (nowNanos() < time) YIELD();
    sleptNanos += nowNanos() - start;
}
