# Changes

## 0.3.0

- A USB gamepad in the USB-A port plays the game, with two analogue sticks. It
  works in the list of add-ons, in every menu and for the questions too. The
  README has its buttons. A game that you save with it gets the level's name.

Saved games, settings and keys stay as they are. Played by hand with
a gamepad, and checked by script with a made-up one.

## 0.2.2 (2027-01-01)

- Reading or writing the SD card could fail when the badge's fast memory was
  full, in the earlier versions too. The buffers for it are now in the large
  memory.
- The game starts at the volume that you set in the launcher, for the speaker
  or for headphones. Before, it always started at the loudest, so the game can
  be a lot softer than it was. The volume keys change it while you play; the next
  start takes the launcher's again.

Saved games and settings stay as they are. Checked on the badge by script, not by
hand.

## 0.2.1

- The pictures in the list of saved games are whole.

Versions 0.1.0 and 0.2.0 are on the
[releases page](https://github.com/annejan/tanmatsu-duke3d/releases).
