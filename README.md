# Gradius V recomp

A static recompilation of Gradius V (PS2) for Windows and Linux. The game's code is translated to C++ and compiled into a normal PC program. Built with [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp).

Current version: **beta 1.0.3**

## Lower input lag

This is the main reason the project exists. The original game reacts to a button press 4 frames later. This version reacts after **1 frame** (measured inside the program; your screen and controller add their own delay on top, as with any game). It is on by default.

## Features

- Input lag cut from 4 frames to 1
- The latest direction wins: pressing left and right together moves you to the one pressed last instead of stopping the ship
- Replays, saved at every game over, with their own menu (F4)
- 100 save states with names (F5) and a load button for practice (F8, or right stick click on a controller)
- Fast forward (hold Right Shift)
- Rank meter: shows the game's hidden dynamic difficulty (F3)
- Visible hitbox with colour settings (F6)
- Yellow bullets: the small grey shots are easier to see
- Every stage open in Stage Select
- Background music on/off
- Higher resolutions, controller support, and every key can be changed in the menu (F1)

## What you need

A disc image of **your own** copy of the US version:

- Gradius V (USA), **SLUS-20712**
- the image is one `.iso` file (`.chd`, `.7z` or `.zip` works too)
- the program on the disc is `SLUS_207.12`, with the PCSX2 checksum `E939D95E`

The European and Japanese versions do not work. The build checks the disc and tells you if it is the wrong one.

No part of the game is included here, and please don't ask for it. The program is a translation of the game's own code, so it is built on your PC from your disc instead of being offered as a download.

## Windows

1. Download the Windows zip from [Releases](https://github.com/Chvddling/Gradius-V-recomp/releases) and unpack it into a short folder, such as `C:\GradiusV`.
2. Double-click `Start.cmd`.
3. Press *Add a game*, choose your disc image, press *Build*, then *Play*.

The first build downloads the build tools it needs (about 312 MB) into that folder and takes several minutes. You need about 2 GB of free space. *Make desktop shortcut* puts the game on the desktop.

## Linux

1. Download the Linux archive from [Releases](https://github.com/Chvddling/Gradius-V-recomp/releases) and unpack it.
2. Install clang, CMake, Ninja, Python 3, git, curl, unzip, the SDL2 development files and a Vulkan driver. `bash scripts/setup.sh --native-only --install-deps` can do it with apt, pacman or dnf (all but the Vulkan driver).
3. Run `./gradiusv.sh "/path/to/Gradius V (USA).iso"`

The first run builds the game. After that, `./gradiusv.sh` just starts it.

## Notes

- To play with the original lag, set the environment variable `PS2_LOW_LAG=0`.
- Settings, replays and save states are in `games/<name>`. Back up that folder to keep them.
- Replays and save states from one version may not work in another.

Known problems:

- the intro film is glitched
- two players and the ending have not been tested yet

## Credits and license

- [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) by exoteric33: the recompiler and the runtime, based on [ps2-web-recomp](https://github.com/snuri00/ps2-web-recomp) by Samir Nuri. This repo is a changed copy of it (commit 8e7b63b).
- [PCSX2](https://github.com/PCSX2/pcsx2): parts of the graphics code.

GPL-3.0-or-later, see [LICENSE](LICENSE) and [NOTICE.txt](NOTICE.txt). Not affiliated with or endorsed by Konami, Treasure or Sony.
