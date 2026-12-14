#include <loop.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

// The player's own game files and our saves live here, copied over FTP (see NOTES.md).
#define ROOT "/data/butterscotch"

int main(int argc, char* argv[]) {
    (void) argc;
    mkdir(ROOT, 0777);
    // There is no console: everything the runner prints goes to a log that can be read over FTP.
    freopen(ROOT "/log.txt", "w", stdout);
    dup2(fileno(stdout), fileno(stderr));
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    // shortcut: DELTARUNE wins when both games are present, until the Phase 5 picker exists.
    const char* game = access(ROOT "/deltarune/data.win", F_OK) == 0 ? "deltarune" : "undertale";
    static char dataWinPath[128], saveFolder[128];
    snprintf(dataWinPath, sizeof(dataWinPath), ROOT "/%s/data.win", game);
    snprintf(saveFolder, sizeof(saveFolder), ROOT "/saves/%s", game);
    mkdir(ROOT "/saves", 0777);
    mkdir(saveFolder, 0777);
    printf("PS4: running %s, saves in %s\n", dataWinPath, saveFolder);

    CommandLineArgs args = {0};
    args.exitAtFrame = -1;
    args.speedMultiplier = 1.0;
    args.osType = OS_WINDOWS;
    args.loadType = DATAWINLOADTYPE_LOAD_IN_MEMORY_AHEAD_OF_TIME;
    args.renderer = MODERN_GL;
    args.glTextureFormat = GL_TEXTURE_FORMAT_RGBA;
    args.glSurfaceFormat = GL_SURFACE_FORMAT_RGBA;
    args.dataWinPath = dataWinPath;
    args.saveFolder = saveFolder;

    int ret = loop(args, argv[0]);
    freeCommandLineArgs(&args);
    return ret;
}
