# butterscotch-ps4 notes

Running log for the DELTARUNE PS4 port (GoldHEN homebrew). Newest entries at the top.

## Status

| Phase | State |
|---|---|
| 0 Repo + data | Done (2026-12-13) |
| 1 Run on PC | Not started |
| 2 PS4 hello world | Not started |
| 3 PS4 platform layer | Not started |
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

- **Picker:** at launch, `src/ps4/main.c` scans `/data/butterscotch/*/data.win` (later also `/mnt/usb0/butterscotch/`).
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

## Open problems

- Deltarune's and Undertale's Steam folders haven't been found on this PC yet (they're not in the default Steam paths).
- OpenOrbis toolchain is not installed. Plan: install it in CI (Linux) for Phase 2.
