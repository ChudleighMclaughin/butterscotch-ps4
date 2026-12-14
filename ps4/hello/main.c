// Phase 2 PS4 smoke test: SDL2 window, pad input and a log file under /data.
// Each pad button press changes the screen colour and is logged, which also records the
// PS4 SDL2 port's button/axis/hat numbering for the Phase 3 input layer.
#include <SDL2/SDL.h>
#include <stdio.h>
#include <sys/stat.h>

static FILE* logFile;

#define LOG(...) do { \
    printf(__VA_ARGS__); printf("\n"); \
    if (logFile) { fprintf(logFile, __VA_ARGS__); fputc('\n', logFile); fflush(logFile); } \
} while (0)

static void idleForever(void) {
    for (;;) SDL_Delay(1000);
}

int main(void) {
    setvbuf(stdout, NULL, _IONBF, 0);
    mkdir("/data/butterscotch", 0777);
    logFile = fopen("/data/butterscotch/log.txt", "a");
    LOG("hello: start (log file %s)", logFile ? "open" : "FAILED to open");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
        LOG("SDL_Init failed: %s", SDL_GetError());
        idleForever();
    }
    SDL_Window* window = SDL_CreateWindow("Butterscotch hello", 0, 0, 1920, 1080, 0);
    SDL_Surface* surface = window ? SDL_GetWindowSurface(window) : NULL;
    if (!surface) {
        LOG("window/surface failed: %s", SDL_GetError());
        idleForever();
    }
    LOG("window %dx%d, %d joystick(s)", surface->w, surface->h, SDL_NumJoysticks());

    // The OpenOrbis SDL2 port sends no SDL_JOYDEVICEADDED for a pad that is already connected, so open it now.
    SDL_Joystick* pad = SDL_NumJoysticks() > 0 ? SDL_JoystickOpen(0) : NULL;
    if (pad) LOG("pad: %s, %d buttons, %d axes, %d hats", SDL_JoystickName(pad),
                 SDL_JoystickNumButtons(pad), SDL_JoystickNumAxes(pad), SDL_JoystickNumHats(pad));
    const Uint8 colours[][3] = {{32, 96, 192}, {192, 128, 32}, {32, 160, 64}, {160, 32, 64}};
    int colour = 0;
    int axisPushed[16] = {0};

    for (;;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_JOYDEVICEADDED:
                    if (!pad) {
                        pad = SDL_JoystickOpen(e.jdevice.which);
                        if (pad) LOG("pad: %s, %d buttons, %d axes, %d hats", SDL_JoystickName(pad),
                                     SDL_JoystickNumButtons(pad), SDL_JoystickNumAxes(pad), SDL_JoystickNumHats(pad));
                    }
                    break;
                case SDL_JOYBUTTONDOWN:
                    LOG("button %d down", e.jbutton.button);
                    colour = (colour + 1) % 4;
                    break;
                case SDL_JOYHATMOTION:
                    LOG("hat %d = %d", e.jhat.hat, e.jhat.value);
                    break;
                case SDL_JOYAXISMOTION: {
                    // Log only when a stick or trigger crosses the halfway mark, not every tiny move.
                    int pushed = e.jaxis.value > 16000 ? 1 : (e.jaxis.value < -16000 ? -1 : 0);
                    if (16 > e.jaxis.axis && pushed != axisPushed[e.jaxis.axis]) {
                        axisPushed[e.jaxis.axis] = pushed;
                        if (pushed) LOG("axis %d %s", e.jaxis.axis, pushed > 0 ? "+" : "-");
                    }
                } break;
            }
        }
        SDL_FillRect(surface, NULL, SDL_MapRGB(surface->format, colours[colour][0], colours[colour][1], colours[colour][2]));
        SDL_UpdateWindowSurface(window);
        SDL_Delay(16);
    }
}
