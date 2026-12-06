# Claire & Alex: City Outbreak

A 2D top-down pixel-art C99 zombie survival shooter where Claire and Alex battle through quarantined city streets lined with abandoned cars, city storefronts, and trees, draft upgraded firearms between districts, and confront **Patient Zero**.

Built 100% in C99 using **raylib** with embedded pixel-art sprite atlases and procedural sound synthesis into a standalone Windows executable — just double-click `ClaireAndAlex.exe` (or `main.exe`) to play!

## Controls

| Action | Keys / Mouse |
|---|---|
| Move | `W` `A` `S` `D` |
| Aim | Mouse Cursor |
| Shoot Equipped Gun | `Left Click` |
| Heavy Burst Alt-Fire | `Right Click` |
| Select Survivor (Title Screen) | `1` / `2` or Click Card |
| Deploy / Continue | `Space` or `Enter` |
| Choose Gun / Keep Current Gun | `1`, `2`, `3`, or `4` (between levels) |
| Pause / Resume | `P` or `Esc` |
| Restart Run | `R` |
| Mute / Unmute Sound | `M` |

## Gameplay Tips

- **Two Playable Survivors:** Pick **`[1] CLAIRE`** (`225` speed, `100 HP`) for faster dodging or **`[2] ALEX`** (`205` speed, `120 HP`) for extra survivability.
- **6 Firearms + Level-Clear Draft:** Fight with the **Pistol** (`26` dmg), **Revolver** (`44` dmg), **Tommy SMG** (`16` dmg rapid fire), **Pump Shotgun** (`15x6` spread), **Scoped Rifle** (`72` precision dmg), and **Rocket Launcher** (`74` AoE explosive dmg with a slow `2.15s` reload). Between districts, pick 1 of 3 random gun upgrades or press **`[4] KEEP ACTUAL GUN`**.
- **Heavy Burst (`Right Click`):** Unleash a multi-shot burst when surrounded or against tough enemies, tracked by the bottom-bar `BURST READY / RECHARGING` indicator.
- **5 Zombie Types:** Watch for **Walkers** (`45 HP`), fast **Runners** (`36 HP`), ranged **Spitters** (`52 HP`, telegraphed acid shots), armored **Brutes** (`135 HP`), and **Chargers** (`90 HP`, telegraphed rush attacks).
- **4 City Stages & Patient Zero Boss:** Battle through 2 waves per district before facing the final boss:
  1. **Downtown Crosswalk** — Main street blockade with taxis, police cruisers, and jeeps
  2. **Metro Avenue** — Midtown intersection with a stalled bus, burnt taxi, Spitters & Brutes
  3. **Hospital Quarantine** — Blackout bio-hazard street with an ambulance, barrels, and Chargers
  4. **City Hall Plaza (Final Boss)** — **Patient Zero** (`920 HP`) with a skull boss bar, volley/charge/slam attacks, and an enraged Phase 2 at `<= 50% HP`
- **Survivor Rank (`S` / `A` / `B`):** Minimize damage taken (`<= 30` for `S`, `<= 70` for `A`) and grab medkits (`+25 HP`) dropped in the streets.

## Building & Running on Windows

All sprites, vehicles, buildings, trees, HUD frames, and audio are embedded directly in headers (`pack_assets.h` and `zombie_pack.h`) so the compiled binary requires no external assets folder.

- Double-click `build.bat` (or run `build.bat` in terminal) to compile `ClaireAndAlex.exe` with `C:\raylib\w64devkit\bin\gcc.exe`.
- Or open `main.c` in Notepad++ and press **F6** (`gcc -std=c99 -Wall -Wshadow -Wunused-parameter ...`) to compile `main.exe`.
- You can also build with `mingw32-make` (`Makefile`) or `cmake` (`CMakeLists.txt`).

## Project Structure

```text
AegisAndBladeRaylib/
├── ClaireAndAlex.exe        # Standalone Windows executable (raylib + static C99)
├── main.exe                 # Notepad++ F6 build target (identical binary)
├── main.c                   # Root C99 game entry & full engine (synced with src/main.c)
├── pack_assets.h            # Embedded adventurers, vehicles, city buildings/props & trees
├── zombie_pack.h            # Embedded ZombiePack 256x256 (8x8) spritesheet
├── build.bat                # One-click Windows build script
├── Makefile                 # MinGW Make build configuration
├── CMakeLists.txt           # CMake build configuration
├── README.md                # Project documentation
└── src/
    ├── main.c               # Core game loop, AI, weapons, city renderer, HUD & audio synth
    ├── pack_assets.h        # Embedded PNG byte arrays for characters & city scenery
    └── zombie_pack.h        # Embedded PNG byte array for zombie spritesheet
```
