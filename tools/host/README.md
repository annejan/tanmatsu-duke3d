# The port on a PC

The badge's own component, `main.c`, the gamepad decoder and the script player
as a 32-bit Linux program. It has no window and no sound: a script presses the
keys and the buttons, and saves pictures.

Build the app for the badge once, which gets `managed_components`. Then make a
folder that stands for the SD card, with the game's files in `duke3d`, and:

```sh
cmake -S tools/host -B /tmp/duke-host -DSD=/path/to/card
make -C /tmp/duke-host
cp script.txt /path/to/card/duke3d/keys.txt
/tmp/duke-host/duke3d_host
```

`components/duke3d/port/autorun.h` tells what a script can do. The pictures, a
`duke3d.cfg` and the saved games of the run are in `duke3d/test-save`. The
program ends when the game does. GCC needs its 32-bit libraries (`gcc-multilib`
or `gcc-32bit`).
