# doomcpp

**English** · [简体中文](README.zh-CN.md)

doomcpp is a C++17 implementation of the classic DOOM (1993) engine. It uses SDL2 for display, input and audio. The CPU renderer draws textured walls, floors, ceilings and sprites from WAD data.

The project supports all 36 maps of **Freedoom Phase 1**. The simulation runs at 35 Hz, with camera interpolation between ticks. The [implementation guide](docs/guide/00-目录.md) is available in Chinese.

## Quick start on Windows

Install Git, Visual Studio 2022 with **Desktop development with C++**, and CMake 3.20 or later. Run the following commands in PowerShell. The first build downloads doctest.

```powershell
git clone https://github.com/foXerw/doomcpp.git
cd doomcpp
New-Item -ItemType Directory -Force assets
```

### Game data

Download [Freedoom Phase 1](https://freedoom.github.io/download.html) and extract **`freedoom1.wad`** to `assets/freedoom1.wad`. The repository does not include game data. Place the file there before configuring CMake so it registers the map and runtime tests. If you add it later, rerun the configure command.

### Build and run

Install SDL2 with [vcpkg](https://github.com/microsoft/vcpkg). If you already use vcpkg, substitute your installation path for `C:/vcpkg` and skip the clone and bootstrap steps.

```powershell
git clone https://github.com/microsoft/vcpkg.git C:/vcpkg
C:/vcpkg/bootstrap-vcpkg.bat
C:/vcpkg/vcpkg.exe install sdl2:x64-windows
```

Run from the repository root so the executable can find `assets/`.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build build --config Release
./build/Release/doomcpp.exe
```

Press **Enter** on the title screen. To start on E1M2 with audio disabled, run

```powershell
./build/Release/doomcpp.exe --warp E1M2 --nosound
```

## Controls

| Key | Action |
| --- | --- |
| W / S or ↑ / ↓ | Move forward / backward |
| A / D | Strafe left / right |
| ← / → | Turn left / right |
| Shift | Run |
| F2 | Toggle mouse capture and horizontal turning |
| F11 | Toggle borderless desktop fullscreen |
| F12 | Save a gameplay screenshot and camera details in `screenshots/` (.bmp and .txt) |
| Space | Use doors, switches and exits |
| Ctrl | Fire |
| 1–8 | Select weapon |
| G | Toss a barrel for physics testing |
| F5 / F9 | Quick save / load `doomcpp-quicksave.dat` |
| Enter | Start, continue or restart after death |
| Esc | Quit |

Resize the window freely. The 320×200 image and HUD stay centered at 8:5 with black bars as needed. Switching away pauses the simulation and releases the mouse. Press F2 again after returning to recapture it.

`--warp E#M#` selects the starting map. If the WAD has a title screen, press Enter as usual. `--nosound` disables audio. `--no-interpolation` displays the current simulation pose directly. Default camera smoothing can add up to one tick of latency (about 29 ms).

## Features and milestones

| Phase | Completed work |
| --- | --- |
| P0 | Project setup, fixed-point math, random numbers and SDL2 window |
| P1 | WAD header, lump directory and cache |
| P2a | Map loading and 2D automap |
| P2b | BSP traversal and 3D wall projection |
| P3a | Wall textures assembled from PLAYPAL, PNAMES, patches and TEXTURE1/2 |
| P3b | Visplanes, animated surfaces, sky and distance shading |
| P3c | BLOCKMAP collision and eye height |
| P3d | Horizon seams, sky coverage, stairs and diagnostics |
| P3.5 | BAM trigonometry and fixed-point collision |
| P3.5d | Upper walls, vertical texture orientation and plane gaps |
| P4 | Sprite caching, projection, masking, rotation and mirroring |
| P5a | Thinkers, moving objects and physics |
| P5b | Combat, damage, pickups and status bar |
| P6a | Doors, lifts, moving floors and ceilings, teleporters, switches and triggers |
| P6b | Enemy sight, pursuit, attacks, infighting and boss events |
| P7 | Campaign progression, intermissions, sound, MIDI and save files |
| P8 | Rendering, collision and asset audits, hazards, lighting and item coverage |
| P9 | Later maps, unified line actions, specials 61/112 and reachability diagnostics |

### Implementation notes

- **Rendering.** `r_bsp`, `r_plane` and `r_things` use floating point. Movement and collision use 16.16 fixed point. The renderer composites multi-patch textures, draws the SKY1 sky, tests sprite visibility per pixel and reuses depth and plane buffers across frames.
- **Movement and maps.** Momentum, friction, sliding, view bob and knockback affect movement. Moving floors update support height. Crushers, line teleports (125/126), damaging floors and animated lights are implemented. A radiation suit slows damage from toxic surfaces.
- **Enemies.** `src/play/p_enemy.cpp` handles visibility, wake-up, pursuit, detours, attacks, damage retargeting and boss events. The final boss death lowers tag-666 floors on E1M8 and E4M8 and ends E2M8 and E3M8 directly.
- **Progression.** Normal and secret exits, inventory carryover, keycards, backpacks, armour and power-ups are supported. M9 returns to M4, M8 advances the episode and E4M8 ends the campaign. Intermissions show kills, items and secrets. Quick saves preserve inventory, active objects, targets, movers, sector heights and secrets.
- **Audio.** An eight-channel SDL mixer handles 67 Freedoom effects with DMX headers. The built-in synthesizer plays MIDI music during levels, intermissions and victory screens.

## Tests

Unit tests use generated data and run without a WAD. With `assets/freedoom1.wad` present at configure time, CTest also registers runtime, AI, campaign and sound checks plus the map audits.

```powershell
ctest --test-dir build -C Release --output-on-failure
```

### Renderer regression checks

```powershell
ctest --test-dir build -C Release --output-on-failure -R 'Splitting a wall|moving opening|single convex room|Floor texels|Moving sprites|Reused view buffers|Recycled plane columns'
```

These checks compare continuous and split walls across 81 views and whole and segmented floor spans across 72 rotations. They also cover moving openings, sprite occlusion, rooms without partition nodes, viewport resizing, lighting changes and cache reuse.

With Freedoom installed, run the moving-camera check separately with

```powershell
ctest --test-dir build -C Release --output-on-failure -R motion_audit
```

`--motionaudit` runs 150 simulation steps on each of 36 maps with transparency enabled and seam repair disabled. It fails on uncovered pixels or incomplete routes and reports the map and worst step, counted from zero. `--renderaudit` forces transparent texels opaque to isolate geometry gaps. Neither check verifies a full playthrough.

## Diagnostics

Run these examples from the repository root. Each image command writes to the named path. Change the filename to keep earlier captures.

### Runtime, AI, campaign and audio smoke tests

```powershell
./build/Release/doomcpp.exe --smoketest assets/freedoom1.wad
./build/Release/doomcpp.exe --aittest assets/freedoom1.wad
./build/Release/doomcpp.exe --campaigntest assets/freedoom1.wad
./build/Release/doomcpp.exe --soundtest assets/freedoom1.wad
```

### Title, map, sprite and intermission captures

```powershell
./build/Release/doomcpp.exe --dumptitle assets/freedoom1.wad dumptitle.bmp
./build/Release/doomcpp.exe --dumpframe-map assets/freedoom1.wad E1M2 dumpframe-map.bmp
./build/Release/doomcpp.exe --dumpmobs assets/freedoom1.wad prefix_ 150
./build/Release/doomcpp.exe --dumpintermission assets/freedoom1.wad dumpintermission.bmp
```

### Coverage, collision and asset checks

```powershell
./build/Release/doomcpp.exe --gapscan assets/freedoom1.wad
./build/Release/doomcpp.exe --gapscan-map assets/freedoom1.wad E3M7 240 -1280 -64 gapscan-map.bmp
./build/Release/doomcpp.exe --motionaudit assets/freedoom1.wad
./build/Release/doomcpp.exe --renderaudit assets/freedoom1.wad --poses 40 --angles 6
./build/Release/doomcpp.exe --clipaudit assets/freedoom1.wad --seeds 25 --steps 150
./build/Release/doomcpp.exe --assetaudit assets/freedoom1.wad
```

### Column trace, composite wall texture and source patch

```powershell
./build/Release/doomcpp.exe --colprobe assets/freedoom1.wad E1M6 120 960 -512 187
./build/Release/doomcpp.exe --dumptex assets/freedoom1.wad AQTRIM05 dumptex.bmp
./build/Release/doomcpp.exe --dumppatch assets/freedoom1.wad STBAR dumppatch.bmp
```

`--dumpframe-map` and `--gapscan` accept an optional angle in degrees, followed by optional X and Y coordinates. `--colprobe` takes a map, angle, X, Y and screen column. Use `--reachtest` and `--solvetest` as exploratory diagnostics.

## Implementation guide

The [18-chapter Chinese guide](docs/guide/00-目录.md) explains the subsystems through pseudocode, design trade-offs and examples from the project. See [Chapter 16](docs/guide/16-验证方法论.md) for verification methods and [Chapter 18](docs/guide/18-开发流程.md) for the development workflow.

## Known limitations

- The MIDI synthesizer approximates instrument timbres. It does not emulate OPL/DMX.
- The title screen has no episode, difficulty, options or load menus. The status face is static. Intermissions use a black background and status font.
- Enemy pursuit uses direct movement with ±45° and ±90° detours. Blocked monsters can open doors.
- Some line actions remain incomplete, including silent crushers, stair builders, light tags and door-linked sector lights (1/2/4/15/16). Stairs raise tagged sectors by 8 units each. Actions 48 and 123 are unresolved and are excluded from teleport handling.
- Animated decorations display their first frame. Teleport fog is absent. Hazard damage and lighting periods use project-specific values.
- Vertical aiming is automatic. Mouse input controls horizontal turning only.

## License

GPL-3.0. This engine is a derivative work of the GPL'd DOOM source released by
id Software in 1997. See [LICENSE](LICENSE).
