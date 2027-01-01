# Duke Nukem 3D for Tanmatsu

Duke Nukem 3D (1996) for the Tanmatsu badge (ESP32-P4) from Nicolai
Electronics and Badge.Team. The game runs on
[Chocolate Duke3D](https://github.com/fabiensanglard/chocolate_duke3D), a
portable version of the source code that 3D Realms released in 2003, with the
Build engine's software renderer.

> **Status: work in progress.** The game plays on the Tanmatsu, with sound,
> music, a USB mouse and a USB gamepad, at about 45 frames per second. It is little tested:
> only the first levels, with the Atomic Edition and its three add-ons.
> [CHANGELOG.md](CHANGELOG.md) has what is new in version 0.3.0.

The app also builds for the Konsool, which is the same hardware.

## Game data

This repository and the app do not include game data. Copy `DUKE3D.GRP` to
`/duke3d` on the SD card.

The Atomic Edition is tested. The app also knows the other versions, but
they are not tested yet:

- The Atomic Edition (version 1.5). Steam's "Megaton Edition" keeps the file
  in `steamapps/common/Duke Nukem 3D/gameroot/classic`. It does not have to
  be installed in DOSBox first.
- The 20th Anniversary World Tour from Steam, which keeps the file in
  `steamapps/common/Duke Nukem 3D Twentieth Anniversary World Tour`. The app
  plays it as the Atomic Edition: the fifth episode is not in this file.
- The full version 1.3D and the Plutonium Pak (version 1.4).
- The shareware version 1.3D, which has the first episode.

The add-ons of the Atomic Edition work too: copy their GRP files next to
`DUKE3D.GRP`. Then the app asks which game to start: choose with the up and
down arrow keys and press Enter, or with a gamepad and A.

| File | Add-on |
|---|---|
| `DUKEDC.GRP` | Duke It Out in D.C. |
| `NWINTER.GRP` | Nuclear Winter |
| `VACATION.GRP` | Caribbean: Life's a Beach |

Steam's Megaton Edition keeps them in `gameroot/addons`. The app knows the
original files by their size, so a file can have another name. The add-ons
need the `DUKE3D.GRP` of the Atomic Edition.

The music plays on an emulated OPL3 FM chip, as on a Sound Blaster, with the
instruments of the DOS game.

The game keeps its settings (`duke3d.cfg`) and saved games in `/duke3d`.
Each add-on keeps its saved games in a folder of its own: `/duke3d/dukedc`,
`/duke3d/nwinter` and `/duke3d/vacation`.

## Controls

The keys are Duke Nukem 3D's own. These are the defaults. You can change the
keys in Options, Keyboard Setup, and the mouse in Options, Mouse Setup. The
buttons of the gamepad are fixed.

| Badge or USB keyboard | USB gamepad | USB mouse | Action |
|---|---|---|---|
| Up, down arrow | Left stick | Forward, back | Walk |
| Left, right arrow | Right stick | Left, right | Turn |
| Comma, period; or right space bar (left Alt) with the left, right arrow | Left stick | | Step sideways |
| Left space bar (left Ctrl) | Right trigger | Left button | Fire |
| Middle space bar (space) | X | Middle button | Open doors, use switches |
| A, Z | A, B | Right button to jump | Jump, crouch |
| Apostrophe, semicolon | Right, left shoulder | Wheel | Next, previous weapon |
| 1 to 0 | | | Weapons |
| C | Left trigger | | Quick kick |
| Enter | Y | | Use the inventory item |
| [ and ] | D-pad left, right | | Previous, next inventory item |
| J, M | D-pad up, down | | Jetpack, medkit |
| Shift | | | Run or walk, while you hold it |
| Fn + C (Caps Lock) | Press the left stick | | Auto run on or off |
| Fn + up, down arrow (Page Up, Page Down) | Right stick | | Look up, down |
| Fn + left, right arrow (Home, End) | Right stick | | Aim up, down |
| Fn + Tab, Fn + Backspace (Insert, Delete) | | | Look left, right |
| Fn + Enter (keypad 5) | Press the right stick | | Centre the view |
| Tab | Back | | Map |
| - and = | D-pad down, up on the map | | Smaller, larger picture or map |
| Fn + H (Scroll Lock) | | | Holster the weapon |
| Fn + P | | | Pause |
| Esc | Start | | Menu |
| F1 to F6 | | | The game's F1 to F6: help, save, load, and so on |
| Fn + F1 to F6 | | | The game's F7 to F12 |
| Volume keys | | | Volume; the game starts at the launcher's |
| Fn + F | | | Show or hide the frame rate |

The gamepad goes in the USB-A port, before the start or later. In the menus,
the left stick or the d-pad moves, A chooses and says yes, and B goes back and
says no. A also passes the films and the screens that wait for a key. When Duke
is dead, A starts the level again, although the game asks for the space bar. A
game that you save with the gamepad gets the name of the level.

The game starts in 320×200, the resolution it was made for. Options, Video
Setup has more: 320×240, 640×350, 640×400 and 640×480. Choose one with the
left and right arrow keys and press Enter. The high resolutions are sharp
and slow: 640×480 gives about 12 frames per second in a level. The engine
draws for a 4:3 monitor, so the picture is 640 pixels wide on the 800×480
panel in every resolution.

To stop playing, choose Quit Game in the main menu, or press the power
button: the game saves its settings and the badge returns to the launcher.
If the game hangs, press the power button a second time.

## Building

Install ESP-IDF v6.0.2 (`make prepare`), or put the path of an existing copy
in a file called `.IDF_PATH`. Then:

```sh
git clone --recursive https://github.com/annejan/tanmatsu-duke3d.git
cd tanmatsu-duke3d
make build DEVICE=tanmatsu
make badgelink                      # once, gets the upload tool
make install DEVICE=tanmatsu        # upload the app over USB
make run DEVICE=tanmatsu            # start it
```

Use `DEVICE=konsool` for the Konsool.

When the badge's app storage (AppFS) is full, use `make install-sd` in place
of `make install`. It puts the app in `/sd/apps/com.annejan.duke3d` on the
SD card. The launcher lists it from there and copies it into AppFS when it
starts. Start it from the launcher: `make run` only starts an app that is in
AppFS.

This is the debug build. It writes a log to `/sd/duke3d/log.txt` and the
game's messages to `/sd/duke3d/stdout.txt`. After a crash, it writes a
report to the log of the next run. It also plays a script of key presses,
`/sd/duke3d/keys.txt`, with nobody at the badge: see
`components/duke3d/port/autorun.h`. The script can also use a made-up gamepad.
The same script runs on a PC, see `tools/host`. Add `RELEASE=1` to `make build` and
`make install` for the release build, which leaves all that out.

## How it works

- `components/duke3d/chocolate` is Chocolate Duke3D as a git submodule,
  without changes. Upstream builds with automake.
  `components/duke3d/CMakeLists.txt` lists the sources instead. It also
  makes patched copies of a few of them at configure time: each patch is a
  text to find and a text to put in its place, and the configure step stops
  when upstream no longer has the text.
- Chocolate Duke3D uses SDL 1.2. `shim/` has the SDL 1.2 headers from
  [sdl12-compat](https://github.com/libsdl-org/sdl12-compat), and
  `port/sdl12_*.c` implements the part of SDL 1.2 that the engine uses:
  - `sdl12_video.c` converts the game's 8-bit picture to RGB565 through
    the palette. `display.c` (from tanmatsu-lara, with the fractional
    scale of tanmatsu-redalert) then uses the P4's Pixel Processing
    Accelerator (PPA) on the second core to scale and rotate the picture
    onto the 800×480 panel.
  - `sdl12_events.c` converts the BSP's PC scancodes into SDL 1.2 key
    events, and the USB mouse (`usb_mouse.c`, `components/badge_hid`) into
    SDL 1.2 mouse events. A USB gamepad (`usb_pad.c`) is keys in the menus.
    In the game its buttons and sticks go to the game's own actions
    (`duke_pad.c`).
  - `sdl12_audio.c` converts the game's 22050 Hz sound to the codec's
    44100 Hz 16-bit stereo. `audio.c` sends it to the codec.
- The game's sound library (the Apogee Sound System's MultiVoc) mixes into a
  buffer that a sound card driver plays. `port/dsl_tanmatsu.c` is that
  driver, in place of upstream's SDL_mixer one. The mixer calculates in
  `double`, and the P4 only has a single-precision FPU:
  `port/duke_audio_prefix.h` makes it calculate in `float`.
- Upstream plays the music through SDL_mixer. `port/duke_engine_tanmatsu.c`
  has the game's music functions instead, and `port/music_tanmatsu.cpp`
  plays each song on [libADLMIDI](https://github.com/Wohlstand/libADLMIDI).
  The audio task on the second core adds the music to the game's sound.
  The OPL3 runs at 22050 Hz.
- `components/adlmidi` builds libADLMIDI (a git submodule) as an ESP-IDF
  component that other badge apps can use. It has only the DOSBox OPL3
  emulator, which runs from IRAM, and only the instrument banks that the app
  asks for. Its `CMakeLists.txt` lists the options.
- The game tells its versions apart by the checksum of the whole GRP file,
  which takes long to read from an SD card. `port/duke_engine_tanmatsu.c`
  knows the original files by their size. It also reads from the GRP file
  through a buffer that suits the SD card driver.
- `main/main.c` brings the badge up, looks which GRP files are on the card,
  and shows the list when there are add-ons. The game loads an add-on on
  top of `DUKE3D.GRP` (its `/g` and `/x` options).
- ESP-IDF has no working directory. `port/duke_tanmatsu.c` puts
  `/sd/duke3d` in front of the game's relative paths. It also starts the
  game on a task with a 256 KB stack in PSRAM. When the game exits, the
  badge returns to the launcher.
- `port/duke_prefix.h` is included before every game source. The toolchain
  makes `int32_t` a `long`, and the game expects an `int`.
- `linker.lf` puts the game's static data in PSRAM.

## Licence

Duke Nukem 3D for Tanmatsu has two licences, like Chocolate Duke3D:

- The Build engine is copyright (c) 1993-1997 Ken Silverman, and is under
  his BUILD licence. It permits distribution free of charge only: no
  commercial use.
- The game is under the GNU General Public License, version 2 or later. The
  port and libADLMIDI are under version 3 or later, so that is the licence
  of the app as a whole.

[LICENSE](LICENSE) has both texts.

| Part | Licence |
|---|---|
| Build engine (`components/duke3d/chocolate/Engine`) | BUILD licence (`LICENSES/LicenseRef-BUILD.txt`) |
| Duke Nukem 3D (`components/duke3d/chocolate/Game`) | GPL-2.0-or-later |
| Tanmatsu port (`main/`, `components/duke3d/port/`) | GPL-3.0-or-later |
| `port/display.c`, `port/display.h` (from tanmatsu-lara) | MIT |
| `port/sdlog.c`, `port/sdlog.h`, `port/audio.c`, `port/audio.h` (from tanmatsu-lara) | BSD-2-Clause |
| `port/tpk_audio_launcher.c`, `port/tpk_audio_launcher.h` (from tanmatsu-port-kit) | BSD-2-Clause |
| `port/cardtest.c`, `port/cardtest.h` (from tanmatsu-jazz2) | MIT |
| SDL 1.2 headers (`components/duke3d/shim/`) | Zlib |
| libADLMIDI (`components/adlmidi/libADLMIDI`) | GPL-3.0-or-later, with parts under GPL-2.0-or-later, LGPL-2.1-or-later, MIT and BSL-1.0 |
| libADLMIDI component glue (`components/adlmidi`) | MIT |
| USB HID host (`components/badge_hid`) | MIT, and Unlicense or CC0-1.0 |
| Build scaffolding from tanmatsu-template | CC0-1.0 |

The project follows the [REUSE](https://reuse.software/) specification. Run
`reuse --include-submodules lint` to check.

Duke Nukem is a trademark of Gearbox Software. This project is not
affiliated with or endorsed by Gearbox Software, 3D Realms or Ken Silverman.
