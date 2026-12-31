# Raven Keep

A two-level pinball game for the Game Boy Color, built in the spirit of early
1980s solid-state tables such as Williams' *Black Knight*. The name, table
layout, art, music and text are original. It is not affiliated with or
endorsed by any pinball maker.

![Title screen, the Yard and the Keep](docs/screens.png)

## Play

**In a browser:** <https://bendtu.github.io/black-knight-gbc/> works with a
keyboard (the keys are listed on the page) or with touch buttons on a phone.

**On a Game Boy Color or an emulator:** load `ravenkeep.gbc` in a Game Boy Color emulator or on a flash cart. The
cartridge type is MBC5 with battery RAM, which holds the high score.

| Button        | Action                                   |
|---------------|------------------------------------------|
| D-pad Left    | left flippers                            |
| A             | right flippers                           |
| D-pad Up      | left ward (hold)                         |
| B             | right ward (hold)                        |
| D-pad Down, A | hold and release to plunge               |
| Select        | nudge (too often and you tilt)           |
| Start         | start, pause                             |

Goals, in short:

- Knock down all three shields in a bank within 9 seconds to charge a ward.
- Take a **stair** to reach the Keep. Clear a Keep bank, or shoot the
  **Barbican** loop, to light the **Dungeon**.
- Lock balls in the Dungeon. Lock three, or lock one or two and then drop into
  **The Well**, to start a **Siege** (multiball).
- The Barbican also raises the bonus multiplier.

The full rules, and how they relate to the reference machine, are in
[docs/DESIGN.md](docs/DESIGN.md).

The browser version is a static page in `docs/`, served by GitHub Pages. It
runs the same ROM on the [Boytacean](https://github.com/joamag/boytacean)
emulator (Apache 2.0, copied into `docs/vendor/`). `make` refreshes
`docs/ravenkeep.gbc`. To try the page locally:

```bash
python3 -m http.server --directory docs
```

## Build

Needs SDCC (with `sdasgb` and `sdldgb`), Python 3 and Pillow. GBDK is not
needed.

```bash
make
```

```bash
make test
```

`make test` also needs PyBoy (`pip install pyboy`). It drives the real ROM and
checks the rules one by one.

## How it fits the hardware

- 256 KB ROM; CPU in double-speed mode.
- The table is one 160 x 256 background map. The screen shows 144 lines: 136
  of table, scrolling to follow the lowest ball, and an 8-line status bar in
  the window layer.
- Collisions are baked on the host into a per-pixel map (64 KB), so the ball
  needs no trigonometry or distance maths against walls at run time. Each
  flipper angle has its own small map.
- Positions and speeds are 8.8 fixed point, with up to four substeps a frame.
  Three balls in play still update at full frame rate in the emulator.
- Balls and flippers are 8 x 16 sprites. Drop targets and lamps are background
  tile and palette swaps made during vblank.

| Path           | Contents                                         |
|----------------|--------------------------------------------------|
| `tools/gen.py` | table geometry, art, collision and flipper maps  |
| `src/`         | startup code, physics, rules, sound, video       |
| `tests/`       | emulator harness and rule tests                  |
| `docs/`        | design notes and the browser version             |

The header includes the standard boot logo bytes, which the console requires
before it will start any cartridge.

**Not yet tried on real hardware.** Everything has been checked in PyBoy only,
and the feel (gravity, flipper strength, sound balance) has not been tuned by a
human player.
