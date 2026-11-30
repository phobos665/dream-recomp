# Seaman

Per-game project for Seaman (USA), MK-51048 V1.001. Nothing from the disc is committed. See
`.gitignore`.

## What you need

- Your own dump of the disc at `games/seaman/disc/Seaman (USA).gdi`, with its track files next to
  it.
- The disc extracted into `games/seaman/extracted`:

  ```
  dcdisc extract "games/seaman/disc/Seaman (USA).gdi" games/seaman/extracted
  ```

- A microphone, for talking to Seaman. The game will not start without one plugged in: run with
  `--mic`, which plugs the guest's microphone into socket 2 of the port A controller, where the
  game looks for it, and feeds it from the host's recording device.

## Local layout (gitignored)

```
games/seaman/disc/       your dump: Seaman (USA).gdi and its tracks
games/seaman/extracted/  output of `dcdisc extract` (IP.BIN, fs/, the boot binary)
games/seaman/cache/      memory cards, screenshots and captures from your runs
```

## Committed here

- `seaman.toml`: the per-game config (`docs/game-config.md`): load 0x8C010000 / link 0x0C010000,
  sixteen discovery seeds for the startup initialisers, and the four exception and interrupt
  handlers that the startup code copies to VBR
- `symbols.tsv`: 1,352 Katana SDK function names from `tools/symbols/match_libs.py` against the R9
  libraries. Seaman was built with a later release, so Ninja is named well, Shinobi partly, and
  Kamui not at all; a later SDK added with a second `--sdk` fills the gaps
- `checklist-report.md`: the disc verification report from `dcdisc inspect`
- `CMakeLists.txt`: `dream_add_game(seaman TITLE "Seaman")`
- `native/seaman_extension.cpp`: Seaman's own C++, compiled into this launcher only
  (`docs/game-config.md`): the renderer's tie rule for this title, and the enhancements on F5

## Running

```
cmake --build build --target seaman_boot --parallel
cd games/seaman/cache
../../../build/games/seaman/seaman_boot --config ../seaman.toml --window --mic --vmu seaman.vmu
```

`--vmu` creates a blank, formatted memory card if the file does not exist, and the game offers to
create a habitat on it. Without `--window`, the launcher runs headless and prints a report.

The microphone:

- `--list-mics` lists the host's recording devices, and `--mic-device NAME` picks one by any part
  of its name. `--mic-silent` plugs the microphone in but feeds it nothing, for runs that must
  repeat exactly.
- **F2** in the window chooses the device while the game runs, with a level meter. The choice is
  saved beside the controller bindings and used by later runs with `--mic`.
- The game runs its own speech recogniser (`ASR16V2_AEV200_FLOAT_4B.LNG`) on what it is sent, so
  nothing in the game is replaced: the runtime only has to deliver sound the way the hardware did.

Enhancements (**F5**), each off until switched on there and saved for later runs:

- **Mouse or trackpad moves the hand.** The hand goes straight to the pointer, without the stick's
  speed limit; the left button is A and the right is B, and the host's arrow hides over the
  picture. The stick still works whenever the mouse is still. The hand is one object at
  `0x0C2B4CC4` (X and Y floats at +0x12C, the state at +0x188 where 6 is hidden, the
  frames-until-hidden counter at +0x18C), found by diffing `--dump-ram` from runs with the stick
  still and held right, then `DREAM_WATCH_WRITE` on the position. The enhancement writes what the
  game's own move code writes. It checks the object first and does nothing on a screen without it;
  the inventory screen has not been checked.

Seaman lives in real time: the creature ages between sessions by the console clock, which the
launcher takes from the host. `--rtc-seed SECONDS` fixes it, which also fixes the game's random
choices, since it seeds them from the clock.

## Status

- Boots, creates and loads a habitat on the memory card, runs the tank with sound, and polls the
  microphone with host audio reaching it.
- Not yet confirmed: that the recogniser understands speech. The byte order of the samples follows
  Flycast and has not been checked against a conversation with a grown Seaman.
- The tank draws as on the console: a teal floor with the gravel faint over it, and teal-tinted
  rocks. The floor and rocks are two translucent passes over identical vertices (a faint teal
  layer, then the opaque gravel), which a per-strip sort drew in bands; the renderer now sorts per
  triangle. Seaman's extension adds a tie rule for the GEQUAL comparison it uses, kept out of the
  shared renderer until it is shown to hold elsewhere (`docs/runtime-render.md`).
- Gravel, rocks and side walls are solid but sent as translucent. The renderer draws such solid
  pixels first, as if opaque, so rocks no longer sink into the gravel and the walls no longer cut
  the floor and the water.
- The inventory backdrop reuses the tank wall texture's address in video memory; the texture cache
  now notices the rewrite, where it used to keep drawing the old texture (black).
- Not yet working: placing the egg from the inventory (right trigger and X). The game says it is
  saving, then the egg is back in the inventory.
