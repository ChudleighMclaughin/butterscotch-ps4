// Self-check for mojoAL's AL_PITCH: a 44.1 kHz source at pitch p should advance p*44100 samples per real second.
// gcc -o pitchtest pitchtest.c ../../vendor/mojoal/mojoal.c -I../../vendor/mojoal $(sdl2-config --cflags --libs) -lm
// SDL_AUDIODRIVER=disk SDL_DISKAUDIOFILE=/tmp/pitchtest.raw ./pitchtest
#include <AL/al.h>
#include <AL/alc.h>
#include <SDL2/SDL.h>
#include <stdio.h>
#include <math.h>
static short data[44100 * 10];
static int measure(ALuint src, float pitch) {
    ALint a, b;
    alSourcef(src, AL_PITCH, pitch);
    SDL_Delay(200);
    alGetSourcei(src, AL_SAMPLE_OFFSET, &a);
    Uint32 t = SDL_GetTicks();
    SDL_Delay(1000);
    alGetSourcei(src, AL_SAMPLE_OFFSET, &b);
    double rate = (b - a) * 1000.0 / (SDL_GetTicks() - t);
    printf("pitch %.2f: %.0f samples/s (want %.0f)\n", pitch, rate, pitch * 44100);
    return fabs(rate - pitch * 44100) < pitch * 44100 * 0.05;
}
int main(void) {
    for (int i = 0; i < 44100 * 10; i++) data[i] = (short) (8000 * sin(i * 0.05));
    ALCdevice* dev = alcOpenDevice(NULL);
    ALCcontext* ctx = alcCreateContext(dev, NULL);
    alcMakeContextCurrent(ctx);
    ALuint buf, src;
    alGenBuffers(1, &buf);
    alBufferData(buf, AL_FORMAT_MONO16, data, sizeof(data), 44100);
    ALint size; alGetBufferi(buf, AL_SIZE, &size);
    printf("AL_SIZE %d (want %d)\n", size, (int) sizeof(data));
    alGenSources(1, &src);
    alSourcei(src, AL_BUFFER, buf);
    alSourcePlay(src);
    int ok = size == (int) sizeof(data) && measure(src, 1.0f) && measure(src, 2.0f) && measure(src, 0.5f) && measure(src, 1.0f);
    printf(ok ? "PASS\n" : "FAIL\n");
    return !ok;
}
