#include <loop.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"

// The player's own game files and our saves live here, copied over FTP (see NOTES.md).
#define ROOT "/data/butterscotch"

extern FILE* ps4LogFile;
int main(void);

// Logs where a crash happened. rip minus main's address, plus main's address in the ELF, is the crash site
// (llvm-addr2line on the unsigned ELF from CI).
static void onCrash(int sig, MAYBE_UNUSED siginfo_t* info, void* context) {
    // FreeBSD x86-64 ucontext_t: 16 bytes of signal mask, then mcontext_t with mc_rip at +160 and mc_rsp at +184.
    const uint64_t rip = *(const uint64_t*) ((const char*) context + 16 + 160);
    const uint64_t* rsp = *(const uint64_t* const*) ((const char*) context + 16 + 184);
    logError("PS4: crashed with signal %d at rip %p, fault address %p, main at %p, rsp %p\n", sig, (void*) rip,
             info->si_addr, (void*) main, (void*) rsp);
    for (int i = 0; i < 48; i += 4) logError("  stack %p %p %p %p\n", (void*) rsp[i], (void*) rsp[i + 1], (void*) rsp[i + 2], (void*) rsp[i + 3]);
    _exit(1);
}

static void installCrashHandler(void) {
    // Own stack for the handler, so a stack overflow is reported too.
    static char handlerStack[64 * 1024];
    stack_t altStack = {.ss_sp = handlerStack, .ss_size = sizeof(handlerStack)};
    sigaltstack(&altStack, NULL);

    struct sigaction action = {0};
    action.__sa_handler.__sa_sigaction = onCrash; // OpenOrbis' sa_sigaction macro names a member that does not exist
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    const int fatal[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    for (int i = 0; i < 5; i++) sigaction(fatal[i], &action, NULL);
}

static int runGame(void);

static void* gameThread(void* result) {
    installCrashHandler(); // the alternate stack is per thread
    *(int*) result = runGame();
    return NULL;
}

int main(void) {
    mkdir(ROOT, 0777);
    // There is no console: the runner's log goes to a file that can be read over FTP.
    ps4LogFile = fopen(ROOT "/log.txt", "w");
    installCrashHandler();

    // The PS4's main thread stack is far smaller than the 8 MB the runner gets on Linux.
    int ret = 1;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 16 * 1024 * 1024);
    pthread_t thread;
    if (pthread_create(&thread, &attr, gameThread, &ret) != 0) {
        logError("PS4: could not start the game thread\n");
        return 1;
    }
    pthread_join(thread, NULL);
    return ret;
}

int ps4PickGame(const char* const labels[], const bool present[], int count);

static int runGame(void) {
    // Each game has its own folder of the player's files and its own save folder.
    static const char* const games[] = {"deltarune", "undertale"};
    static const char* const labels[] = {"DELTARUNE", "UNDERTALE"};
    // A game that quits (its own quit, or Game select in the touchpad menu) comes back here.
    for (;;) {
        bool present[2];
        for (int i = 0; i < 2; i++) {
            char path[128];
            snprintf(path, sizeof(path), ROOT "/%s/data.win", games[i]);
            present[i] = access(path, F_OK) == 0;
        }
        int picked = ps4PickGame(labels, present, 2);
        if (picked < 0) {
            logError("PS4: no game to run: put DELTARUNE or UNDERTALE's files in " ROOT "/deltarune or /undertale\n");
            return 1;
        }
        const char* game = games[picked];
        static char dataWinPath[128], saveFolder[128];
        snprintf(dataWinPath, sizeof(dataWinPath), ROOT "/%s/data.win", game);
        snprintf(saveFolder, sizeof(saveFolder), ROOT "/saves/%s", game);
        mkdir(ROOT "/saves", 0777);
        mkdir(saveFolder, 0777);
        logInfo("PS4: running %s, saves in %s\n", dataWinPath, saveFolder);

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

        int ret = loop(args, "/app0/eboot.bin");
        logInfo("PS4: loop returned %d\n", ret);
        freeCommandLineArgs(&args);
    }
}
