#include <loop.h>
#include <signal.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"

// The player's own game files and our saves live here, copied over FTP (see NOTES.md).
#define ROOT "/data/butterscotch"

extern FILE* ps4LogFile;
int main(int argc, char* argv[]);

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

int main(int argc, char* argv[]) {
    (void) argc;
    mkdir(ROOT, 0777);
    // There is no console: the runner's log goes to a file that can be read over FTP.
    ps4LogFile = fopen(ROOT "/log.txt", "w");

    struct sigaction action = {0};
    action.__sa_handler.__sa_sigaction = onCrash; // OpenOrbis' sa_sigaction macro names a member that does not exist
    action.sa_flags = SA_SIGINFO;
    const int fatal[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    for (int i = 0; i < 5; i++) sigaction(fatal[i], &action, NULL);

    // shortcut: DELTARUNE wins when both games are present, until the Phase 5 picker exists.
    const char* game = access(ROOT "/deltarune/data.win", F_OK) == 0 ? "deltarune" : "undertale";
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

    int ret = loop(args, argv[0]);
    logInfo("PS4: loop returned %d\n", ret);
    freeCommandLineArgs(&args);
    return ret;
}
