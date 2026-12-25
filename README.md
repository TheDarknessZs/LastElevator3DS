# The Last Elevator 3DS

A Nintendo 3DS port of **The Last Elevator** (a browser horror game by **tesaguridesu**), made with permission from the original creator.

You ride an elevator from floor 50 down to floor 1. On some floors the doors open: let in the people who run toward you, and **close the doors before whatever is chasing them gets in**. Rescue all 15 people. Some "people" are mimics.

Original game: https://tesaguridesu.com/games/fiftieth-floor/

## Features

- Full run from floor 50 to floor 1 with a random route every game
- 10 kinds of people, 12 monsters + the runner, mimics, the chainsaw giant and the door breaker
- Touch screen buttons (Close, menus), FPS counter (SELECT to hide it)
- **Stereoscopic 3D** (use the 3D slider), screen shake and lights going out
- Sound (needs the DSP firmware, see below), 13 achievements saved to the SD card
- Menus in English, logo in 5 languages (EN / JA / KO / ZH-Hans / ZH-Hant)

## Controls

| Input | Action |
| --- | --- |
| Touch **CLOSE** or **A** | Close the doors |
| Touch menu buttons, or A / B / X / Y | Menus |
| SELECT | Show / hide FPS |
| L | Sound on / off |
| START | Quit |

## Requirements

- A Nintendo 3DS family console with custom firmware (e.g. Luma3DS) to run `.3dsx` (Homebrew Launcher) or `.cia` (FBI)
- For sound: `sdmc:/3ds/dspfirm.cdc` (dump it once with the DSP1 app). Without it the game runs normally, just silent

## Building

The game's art and sound are **not** in this repository (they belong to tesaguridesu). The scripts below download them from his public page and convert them for the 3DS.

1. Install [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the `3ds-dev` group: `pacman -S 3ds-dev`
2. Install Python 3 with Pillow and NumPy: `pip install pillow numpy`
3. Get and convert the assets:
   ```
   python scripts/download_assets.py game_files
   python scripts/prepare_assets.py game_files .
   ```
4. Build (the first build takes several minutes because of the many textures):
   ```
   make -j2
   ```
   This creates `LastElevator3DS.3dsx`. Copy it to `sdmc:/3ds/`.
5. Optional, Windows only: run `build_cia.bat` to create an installable `LastElevator3DS.cia` (it downloads makerom and bannertool for you).

## Technical notes

- Written in C with libctru + citro2d. The browser version's 3D renderer was replaced by its 2D one.
- Textures are shrunk and stored as RGBA4444 to fit the 3DS memory; sheets for people, monsters and mimics are loaded from the SD only when a floor needs them.
- Movement curves, timings and hit windows were copied from the original game's code so it plays the same.
- Simplified on purpose: the splinters of the door the "three faces" breaks, and some side rooms of the original.

## Credits and license

- Original game, art and sound: **tesaguridesu**. The port is made with his permission. If he asks, it will be taken down.
- 3DS port: **ThedarknessZs**
- The source code in this repository is under the MIT license (see `LICENSE`). **The game's art and sound are NOT covered by it.**
- Tools: devkitPro / libctru / citro2d / tex3ds, makerom (Project_CTR), bannertool (carstene1ns), RSF template adapted from Steveice10/buildtools
- Built with the help of an AI assistant (Claude, by Anthropic)
