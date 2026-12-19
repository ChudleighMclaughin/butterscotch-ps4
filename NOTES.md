# butterscotch-ps4 notes

Running log for the DELTARUNE PS4 port (GoldHEN homebrew). Newest entries at the top.

## Status

| Phase | State |
|---|---|
| 0 Repo + data | Done (2026-12-13) |
| 1 Run on PC | Done (2026-12-13): both games playable on Linux; Castle Town not reached |
| 2 PS4 hello world | Done (2026-12-13): .pkg installs, draws, reads the pad, logs to /data |
| 3 PS4 platform layer | Done (2026-12-14): DELTARUNE boots on the PS4 (v1.04); Chapter 1 runs at full speed (v1.09) |
| 4 Chapter 1 playable | Not started |
| 5 All chapters | Not started |
| 6 Polish + package | Not started |

## Design: one app, game folders (decided 2026-12-13)

The .pkg is a game-agnostic launcher, like the Orange Box SP homebrew: it contains only the runner.
The player copies each game's Steam folder to the PS4, picks a game from a menu, and plays.
Supported games: **DELTARUNE** and **UNDERTALE** (Steam PC versions).

```
/data/butterscotch/
  deltarune/        whole Steam DELTARUNE folder (data.win = chapter select, chapterN_windows/data.win, audio)
  undertale/        whole Steam UNDERTALE folder (data.win, mus_*.ogg)
  saves/deltarune/  save files, one folder per game so they never collide
  saves/undertale/
  log.txt
```

- **Picker** (a basic version shipped in 1.13, see Phase 3 notes; this is the full plan): at launch, `src/ps4/main.c` scans `/data/butterscotch/*/data.win` (later also `/mnt/usb0/butterscotch/`).
  It shows a pad-driven list; one game found means it launches straight away, and none found shows the
  "copy your files here" screen (Phase 6). Then it sets `args.dataWinPath` and `args.saveFolder` and calls
  `loop()`, the same way the Vita/Switch ports do.
- **Switching games:** when `loop()` returns (the game quits), `main` shows the picker again instead of exiting.
- **Deltarune chapters** use GameMaker's `game_change`, which the shared `src/loop.c` already supports.
  The picker only ever launches Deltarune's top-level chapter-select `data.win`.
- The scan is generic, so any folder with a `data.win` will appear, but only DELTARUNE and UNDERTALE are tested.
- The picker is drawn with Butterscotch's own renderer and default font (`src/default_font`), not a new UI library.
- The app title is "Butterscotch" (no DELTARUNE/UNDERTALE names or art), so it doesn't pose as an official port.

Plan changes from the handoff doc: paths move from `/data/deltarune/` to `/data/butterscotch/<game>/`.
Phase 1 also boots UNDERTALE on PC, Phase 5 adds the picker and game switching, and Phase 6's setup screen lists both folders.

## 2026-12-14: Phase 3 (done)

DELTARUNE opens on the PS4 (CUH-2115B, 12.52, GoldHEN) with `Butterscotch-1.04.pkg`. Code: `cmake/ps4.cmake`,
`cmake/ps4_fixups.h`, `src/backends/ps4.c`, `src/ps4/`, `ps4/Makefile`, `.github/workflows/ps4.yml`.

- **Build.** `cmake -DPLATFORM=ps4` with the OpenOrbis toolchain file; `make -C ps4` makes the .pkg. PkgTool.Core needs
  OpenSSL 1.1, so the .pkg is only built in CI (artifact `butterscotch-ps4-<version>`, file `Butterscotch-<version>.pkg`).
  Bump `VERSION` in `ps4/Makefile` every test build: twice an old same-named .pkg got installed instead of the new one.
- **Video.** OpenOrbis' SDL2 has no GL, so `ps4.c` makes a GLES2 context with EGL on Piglet by hand and Butterscotch's
  MODERN_GL renderer runs on it via glad. Depth renderbuffers are 16-bit on GLES2 (`surfaceDepthFormat` in gl_renderer.c).
  Piglet accepted the first config tried: 128 MB system, 512 MB video, 0 flexible.
- **Shader compiler (player setup step).** Retail firmware has Piglet but not `libSceShaccVSH.sprx`, so shaders fail to
  compile. The player must copy the pair into `/data/self/system/common/lib/` (Sony files, never in our .pkg):
  - `libScePigletv2VSH.sprx` 744,208 bytes, sha256 `69d6b3adc85b6edf5208b7f18fad3b2638ae7c4648f78880877bae3aa4202efd`
  - `libSceShaccVSH.sprx` 10,394,272 bytes, sha256 `0a64982b0d7e33701745ab5180a1d314c11980215e418d14e868c75de3ca1e12`
  We took them from RetroArch PS4's `/mnt/sandbox/pfsmnt/<id>-app0/sce_module/` while it ran. GoldHEN's FTP decrypts
  SELFs on download; send the FTP command `DECRYPT` to toggle that off (and again to turn it back on) to get the raw files.
- **System libraries.** With Piglet's fself rights (paid `0x3800000000000035`) libSceSysCore, Mbus, Ipmi, SystemService,
  UserService, AudioOut and Pad aren't loaded for us. Calling scePad/sceUserService without loading them hangs (1.02 in
  SDL_Init, 1.03 in sceUserServiceInitialize). `platformInit` loads them from the sandbox `common/lib`.
- **Input.** scePad directly, no SDL in the backend. Cross=Z, Circle=X, Triangle/Options=C, d-pad and left stick=arrows.
- **Crashes.** The PS4 main thread's stack is too small for the VM (1.01 died right after "VM: Initialized"); the game
  runs on a 16 MB pthread. `src/ps4/main.c` has a SIGSEGV/BUS/ILL/FPE handler that logs rip and the stack to
  `/data/butterscotch/log.txt`; use addr2line on the CI artifact's unsigned `butterscotch` ELF.
- **Audio** goes through mojoAL on SDL2 audio. OpenOrbis' SDL PS4 driver calls `sceAudioOutOutput(port, NULL)` in
  WaitDevice, which drains the queue and left a gap every block (choppy, crackly). `ps4.c` defines its own
  `sceAudioOutOutput` that skips NULL and forwards to libSceAudioOut, so one block stays queued (fixed in 1.11).
  **Pitch (fixed in 1.14).** The vessel-creation music sounded warbly and off-key; everything at normal pitch was fine.
  mojoAL did AL_PITCH with an FFT pitch shifter that keeps the speed. GameMaker and OpenAL Soft change speed and pitch
  together, so `vendor/mojoal/mojoal.c` now feeds the source's resampler `frequency * pitch` and drops the shifter.
  Confirmed on the PS4: the vessel music now matches the PC game. Check: `tests/mojoal-pitch/pitchtest.c`. Also, mojoAL's AL_SIZE reported float32 bytes, doubling Butterscotch's track
  position and sound length on mojoAL builds; it now reports the size as given.
- **Game select menu (1.13).** `ps4PickGame` in `ps4.c` shows DELTARUNE / UNDERTALE before `loop()`; d-pad or stick
  moves, Cross starts (on release, so the game doesn't see Cross held). A game without a `data.win` is grey and skipped.
  Drawn as blocky letters with scissored clears, not Butterscotch's renderer (that only exists inside `loop()`);
  restyle later.
- **Touchpad pause menu (1.15).** Pressing the touchpad in a game blocks the game thread in `openPauseMenu` (`ps4.c`):
  Resume, or Game select, which sets `runner->shouldExit`; `loop()` frees the game and `main.c` shows the game select
  again (a game quitting by itself does the same). Circle or the touchpad resumes. Sound pauses by pausing the SDL
  device, so sounds the game paused stay paused. `platformExit` is now empty: SDL audio stays up for the next game.
  Tested on the PS4: Resume works, and 5 switches (DELTARUNE twice into Chapter 1, UNDERTALE) ran with no crash, 30 fps.
- **Menus restyled (1.17), `src/ps4/menu.c`.** The game select lists every folder in `/data/butterscotch` that has a
  `data.win` (sorted, scrolling), under the pie logo (the .pkg's own `/app0/sce_sys/icon0.png`). With none it shows
  how to copy games over FTP. The touchpad menu opens at the end of a frame: it copies the finished frame to a texture
  and draws it dimmed behind a see-through panel, then puts the frame back. Text is still scissored clears (works
  without the shader compiler, and the game select then says it is missing); boxes and pictures use one small shader.
  Settings, kept in `/data/butterscotch/settings.txt`: **Confirm button** (Cross or Circle, swapped in the menus and
  the game) and **Pixel perfect** (`glCommonIntegerScale` in gl_common.c: whole-number scaling, 2x = 1280x960 for a
  640x480 game, instead of 2.25x with uneven pixels). Volume and the like are left to the TV and PS4.
- **UNDERTALE Yellow: music but black screen (1.17).** Its application surface is 1920x1440 and Piglet called that
  framebuffer incomplete with its 16-bit depth renderbuffer, so everything was drawn into nothing. 1.18 drops the
  depth attachment when a surface is incomplete and logs Piglet's size limits.
- **Clock (fixed in 1.09).** OpenOrbis' musl headers use Linux clock IDs, so `clock_gettime(CLOCK_MONOTONIC)` asked the
  FreeBSD kernel for clock 1, `CLOCK_VIRTUAL` (the app's CPU time, stopped while sleeping). The game ran several times
  slower than real time with heavy button lag while logging "30 fps". `nowNanos()` uses `sceKernelGetProcessTime()` on
  the PS4. Any other `clock_gettime` use on the PS4 has the same trap.
- **Performance line.** Once a second log.txt gets fps, cpu ms/frame, "waiting for gpu" (glFinish before the swap,
  which also keeps at most one frame queued), swap, idle, free flexible memory, and GL calls per frame
  (`src/ps4/glstats.c`). With real time: 30 fps, ~1 ms cpu, ~15 ms waiting (GPU plus display wait), ~50% idle.
  Piglet's EXT_disjoint_timer_query spans the display wait, so it read ~33 ms (and ~350 ms under the clock bug); removed.
- **Chapter switch.** Picking a chapter loads its own data.win and seven 2048x2048 texture pages; it takes a while with
  a black screen (Phase 4: make it faster or show something). SDL audio is held open from `platformInit`, so mojoAL
  only reopens the device between data.win files (added in 1.07 on a guess that the restart hung; the "hang" was
  really the slow load, but holding it is harmless).
- **Correction:** commit `0cec9c9`'s message says it added `vendor/mojoal/AL/alc.h`; that file was already tracked.
- **Correction:** commit `78b8062` (1.08) blames a ~350 ms GPU frame; that was the clock bug above, the GPU is fast.

## 2026-12-13: Phase 2 (done)

- OpenOrbis PS4 Toolchain **v0.5.4** (2026-01, `toolchain-llvm-18.tar.gz`) installed in CI only. It ships **SDL2 and
  SDL2_image** (`-lSDL2`) and its own `libc.prx`, `libSceFios2.prx` and `right.sprx` (in `samples/*/`), so a .pkg
  needs no files taken from a console.
- `ps4/hello/` is a test app: an SDL2 1920x1080 window surface that changes colour on each pad button. It logs every
  button/hat/axis event to `/data/butterscotch/log.txt` and to stdout (klog). Title ID `BTSC00099`.
- CI job `hello-pkg` in `ps4.yml` builds `IV0000-BTSC00099_00-HELLOWORLD000000.pkg` (artifact `butterscotch-ps4-hello`, ~6 MB).
- CI gotcha: `PkgTool.Core` (old .NET) aborts with "No usable version of libssl" on Ubuntu 24.04. Fixed by
  installing `libssl1.1` from `focal-security`.
- **PS4 test 1 (v1.00):** installs via GoldHEN Package Installer, launches, and fills the screen at 1920x1080 (SDL2
  window surface works). `/data/butterscotch/log.txt` was written and pulled over GoldHEN FTP (port 2121).
  The log said "1 joystick(s)", but pressing buttons did nothing: the OpenOrbis SDL2 port sends **no
  `SDL_JOYDEVICEADDED` for an already-connected pad**, and the app only opened pads on that event.
  v1.01 opens joystick 0 at startup. **Phase 3 must do the same.** Check that Butterscotch's SDL2 backend doesn't rely on the event.
- **PS4 test 2 (v1.01): done-check passed.** The colour cycles on every button. Log: `pad: Dualshock4, 20 buttons,
  6 axes, 1 hats`.
- **DualShock 4 map in the OpenOrbis SDL2 port** (from `OpenOrbis/SDL-PS4` `src/joystick/ps4/SDL_sysjoystick.c`,
  matches the PS4 log):

  | SDL joystick | DS4 |
  |---|---|
  | button 0 / 1 / 2 / 3 | Cross / Circle / Square / Triangle |
  | button 4 / 5 | L1 / R1 |
  | button 9 | Options |
  | button 11 / 12 | L3 / R3 |
  | button 13 / 14 / 15 / 16 (+ hat 0: 1 / 4 / 8 / 2) | D-pad up / down / left / right |
  | button 17 | Touchpad click |
  | button 18 / 19 | L2 / R2 (digital) |
  | axis 0 / 1 | Left stick X / Y |
  | axis 2 | L2 analog |
  | axis 4 / 5 | Right stick X / Y |
  | (none) | Share, PS button. R2 analog goes to axis 6, which is past `naxes` 6, so it's dropped |

- **Driver caveats for Phase 3:**
  - Axes are only reported outside about +-1000 (`setA`), so returning a stick to centre may never send a
    "centred" event, and a stick could look stuck. Don't map the left stick to arrow keys through SDL axis events.
    Either read `scePadReadState` directly or treat "no event this frame" as centred.
  - No hotplug event for a pad that's already connected (see test 1).
  - Butterscotch's SDL2 gamepad code expects SDL_GameController mappings. This driver is a raw joystick, so
    the PS4 platform layer should map these button numbers to GameMaker keys itself (Deltarune/Undertale read keys first).

## 2026-12-13: Phase 1 (started)

- Game files: `F:\DELTARUNE\DELTARUNE` and `F:\Undertale\Undertale` (outside the repo, never committed).
- data.win check (GEN8 header + chunk list). Every file is **bytecode, not YYC/GMRT**, so Butterscotch can run them:

  | File | WAD | GEN8 version | Size |
  |---|---|---|---|
  | UNDERTALE `data.win` | 16 | 1.0.0.1539 (GMS1) | 63 MB |
  | DELTARUNE chapter select `data.win` | 17 | 2.0.0.0 (GMS2; real version is newer, GEN8 always says 2.0) | 3 MB |
  | DELTARUNE `chapter1..5_windows/data.win` | 17 | 2.0.0.0 | 13 / 67 / 126 / 132 / 165 MB |

  All 31 chunk types in these files (incl. FEDS, ACRV, SEQN, TAGS, EMBI, TGIN, FEAT) are handled in `src/data_win.c`.
  Upstream `src/vm_builtins.c` already has DELTARUNE fixes for Chapters 2–5.
- Memory note for Phase 4/5: Chapters 3–5 are 126–165 MB each. That should fit in PS4 memory,
  but it isn't checked for homebrew apps yet, so texture pages should still load on demand.
- **MSVC can't build Butterscotch** (needs POSIX `strings.h` and GCC/Clang flags). VT-x is now on, so PC
  testing uses the Linux SDL2 build in WSL Ubuntu 26.04 (WSLg shows the window). Packages needed:
  `pkg-config libsdl2-dev libavformat-dev libavcodec-dev libavutil-dev libswscale-dev libswresample-dev`.
- **Linux build works** (WSL, `cmake -DBACKEND=sdl2`, built in `~/bs-build` rather than on `/mnt/f`, which is slow).
- **Smoke test** (unchanged runner, 900 frames each, `--screenshot-at-frame`, saves in `~/bs-saves/<game>`): no crashes.
  - UNDERTALE: intro story renders ("MT." mountain scene). 10 unknown functions, mostly Steam and texture
    prefetch (`steam_file_*`, `sprite_prefetch`, `draw_getpixel`, `sprite_replace`, `get_string_async`).
  - DELTARUNE chapter select (v23, GEN8 says GM 2022.9): "start from Chapter 1?" menu renders. 18 unknown,
    all console-only (`switch_*`, `ps4_touchpad_mouse_enable`) or `os_get_info`/`os_get_config`/`window_enable_borderless_fullscreen`.
  - DELTARUNE Chapter 1 (launched directly): opening ("ARE YOU THERE... TRULY") renders. 25 unknown, the same
    console ones plus `psn_*` trophies and `texture_prefetch`/`texture_is_ready`.
  - `FEAT` chunk logged as "Unknown chunk", which is harmless so far.
  - Chapter 1 launched *directly* looks for `chapter1_windows/mus/AUDIO_DRONE.ogg` and finds nothing. Launched through
    chapter select (`game_change`, the normal path), it loads `chapter1_windows/../mus/...` correctly.
    So the PS4 picker must always start DELTARUNE's top-level `data.win`, never a chapter's.
  - `gamecontrollerdb.txt` isn't found next to the binary, so SDL's default mappings are used (it's in `vendor/`).
- **Fixed: Z/Enter taps ignored under WSLg** (arrows worked, holding Z worked). WSLg delivers a quick tap's
  key-down and key-up in the same frame, so games that poll `keyboard_check` never saw the key held.
  `src/backends/sdl2.c` now applies a same-frame release at the start of the next frame, and also maps
  `SDLK_KP_ENTER` to `vk_enter`. Kept in the SDL2 backend, not `runner_keyboard.c`, so upstream's
  input-replay tests are untouched. The PS4 input layer must do the same if the pad reports taps the same way.
  Confirmed by playtest: taps work in both games.
- **Playtest (keyboard, WSLg):** chapter select -> Yes -> Chapter 1 loaded via `game_change` (~75 MB parsed,
  9 texture pages). The intro played with music up to vessel creation, then the user stopped. Castle Town was
  not reached; the user accepted Phase 1 as done. Revisit if later chapters or rooms break in Phase 4.
- Undertale also accepts input and plays its intro.
- On Windows, a PATH entry with parentheses breaks `vcvars64.bat` ("... was unexpected at this time").
  Run it with a minimal PATH if MSVC is ever needed.

## 2026-12-13: Phase 0

- Forked ButterscotchRunner/Butterscotch (AGPL-3.0) as `butterscotch-ps4`. Upstream base: `9aa62ca`.
  Remotes: `origin` = fork, `upstream` = Butterscotch. Work happens on `ps4/*` branches; `main` tracks upstream.
- `gamedata/` added to `.gitignore`. Never commit game files.
- Repo lives at `F:\butterscotch-ps4` on the Windows PC.
- **No local Linux build:** WSL2 Ubuntu is installed, but won't start because virtualization is off in the
  firmware (`HCS_E_HYPERV_NOT_INSTALLED`). Linux builds run on GitHub Actions instead:
  `.github/workflows/ps4.yml` runs on every push to `ps4/**` and reuses upstream's
  `build-desktop.yml` (quick matrix: Linux/FreeBSD/OpenBSD/NetBSD, amd64 + i486).
  **Done-check passed:** first run (https://github.com/ChudleighMclaughin/butterscotch-ps4/actions/runs/49192603525)
  built all 8 SDL2 jobs, Linux amd64/i486 included, with no code changes.
  Turning on virtualization (BIOS: Intel VT-x) would make local WSL builds possible.
- Visual Studio 2022 Build Tools (MSVC) are installed, so a native Windows build is a possible local
  fallback for Phase 1 testing.

### What the upstream repo gives us

- Platform folders in `src/`: `ps2`, `ps3`, `vita`, `switch`, `android`, `web`, `webos`, `cli`. There's no PS4 folder yet.
  `vita` and `switch` are the closest models for Phase 3.
- Desktop backends: GLFW 2/3, SDL 1.2, SDL2. Audio: OpenAL, miniaudio, PS2. Video: ffmpeg or none.
- Upstream already has Deltarune-specific commits (e.g. `6d72972` "one line fix for ch1 parallax").
- Upstream has a `vita-sdl2` branch, which may help with an SDL2-based console port.

## Candidate games (2026-12-18)

Taken from Butterscotch's [compatibility list](https://github.com/ButterscotchRunner/CompatibilityList) (GitHub
issues, one per game), statuses "Perfect" or "Playable" on PC. None are tested on the PS4. The player still supplies
every game's files; nothing goes in the .pkg.

What blocks a game on the PS4 today: since 1.17 the game select lists any folder with a data.win, so only input is
left: the pad only sends Z / X / C / arrows.
Toby Fox-style games read exactly those keys; most others also need Enter, Space, Shift or GameMaker's gamepad
functions (`gamepad_button_check`, already in the runner; `ps4.c` doesn't feed it yet).

**Easiest: same controls as UNDERTALE**
- **DELTARUNE Chapters 2-4.** Already in the DELTARUNE folder (Phase 5). Ch2 Playable; Ch3 and Ch4 Playable with
  shader use, so they test Piglet's GLSL. Ch5 is flagged "Native Dependency".
- **UNDERTALE Yellow** (free fan game, full release). Playable. Needs no code: copy its folder in.

**Commercial games (Steam), "Playable"**
- **Pizza Tower.** The most popular; flagged "Native Dependency" (probably its FMOD audio, the one extension Butterscotch implements). Needs
  gamepad input.
- Mable & The Wood, Beard Blade, Ultionus: A Tale of Petty Revenge, 10 Second Ninja X, Riddled Corpses,
  Mini Thief, Paradox Soul, Press Any Button, Moonrise Fall, Shade Silver, Super Star Path.

**Not recommended:** fan games built on Nintendo or Sega characters (AM2R, Super Mario 64: Really Good Edition, Kirby
and Sonic fan games); several have had takedowns. Games compiled with YYC (35 on the list) can never run on Butterscotch.

To support them generally: feed the DualShock 4 to the runner's gamepad slots like `glfw3.c` does (the folder scan and
full menu alphabet are done in 1.17).

## Open problems

