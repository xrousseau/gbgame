# HOP RACER

A jump-and-smash racer for the original Game Boy (DMG), written in C with GBDK-2020.

[Download Hop Racer v1.0 for Game Boy](https://github.com/xrousseau/gbgame/releases/download/v1.0/hopracer.gb)

The cartridge is 32 KiB. Load the ROM in a Game Boy emulator or copy it to a flash cartridge.
Each round opens with a short musical cue before the bonus clock starts.

## Circuit

The 12 circuits follow the section sequences from the supplied Commodore 64
tape. After Round 12 the layouts cycle through Rounds 5–12. The stage number
keeps increasing up to 99. Each round starts on a fresh course with your score
and remaining lives intact. Read the decoded C64 maps for [Round 1](c64/round1.png)
and [Round 2](c64/round2.png) from bottom to top.

The ROM stores 11 shared sections and a short sequence for each round.
Game Boy laps range from 1,584 to 2,640 pixels. Steep descents are stretched
to keep cars on the road, and broken paths are adapted to the jump distance.
Water beside the road is scenery. Jump water across a lane or choose another
branch. Round 2 introduces a broken spur and Round 4 has a full bridge gap.

Collect **all ten flags** on the branching roads. The pennants above your score match road
signs **0–9** from left to right. Each fills in when collected, and the counter shows
your total for the round. Drive over a flag on the ground for 100 points. If you jump over
one or take the other branch, it will turn up again. Clear the stage for 100 points per second
left on the 90-second bonus clock. You can keep racing at zero.

## Driving
- **Left / Right** — Hold a direction as the roads meet to choose an exit. Between junctions the buggy follows the road.
- **Up / Down** — Hold Up to accelerate forward. Hold Down to brake and then reverse. Releasing the pad on level ground preserves your speed and direction. Hold Up to come out of reverse. You can back through a whole lap.
- **A** — Jump while driving forward. Release A after landing before jumping again. The flight lasts about 1.5 seconds. Launch just before a corner to jump straight onto another road, even if it leads uphill. Keep your throttle steady to reach the predicted landing. Hill starts follow the lane, as do approaches where the projected jump would miss every road on the slope. Watch the shadow to judge touchdown.
- **Start** — Pause or resume.
- **Select** — Toggle music on the title screen or during a race. The engine and effects stay audible.

## Music
The two voices follow the 64-step phrase from the supplied C64 tape.
The title plays it at twice the opening race tempo. The Game Boy wave
channel plays a triangle melody. A quiet pulse channel plays the harmony
and gives way to jumps, flag pickups and warnings. The engine has its
own pulse channel, and impacts use the noise channel.

With PyBoy installed, run `python scripts/test_music.py` after building the ROM.

## Hills and traffic

White climbs slow the buggy and grey descents with white edge stripes speed it up.
The rock walls below raised roads show their height. Keep accelerating uphill
or the buggy can roll back. Hold **Up** to brake the rollback and climb
again in low gear. This hill-start assist is specific to the Game Boy version.
Use A to launch a jump at a crest.

You start with three lives and earn another every 10,000 points, including time bonuses.
The matching pennant flashes when you collect a flag. Jump gaps and traffic, and land on a truck for 500 points.
Ground collisions, grass landings and water cost a life. Oncoming traffic starts in stage 2.
From stage 3, **flag 9 rides on a truck**. Land on that truck to claim it.

## Rear attacks

From stage 4, a striped car can approach from behind. Watch for a flashing
**!** and listen for two warning tones. **Tap A on the higher tone or as the
shot leaves the car.** Check your landing first. A dodge uses the normal jump arc.
The shot continues straight through junctions, so a turn can also save you.
A grounded hit costs one life.

From stage 7, the car fires twice. Each shot gets its own warning. Release
A between jumps. From stage 10, pursuers return more frequently.

## Driving reference

The PAL driving model advances at about 50.12 ticks per second on the
Game Boy display. Each C64 pixel of travel advances half a Game Boy pixel.
The delay starts at ten ticks per pixel and falls to one at full speed.
Road geometry, junction sampling, collisions and traffic are Game Boy adaptations.

With PyBoy installed, run `python scripts/test_drive.py` from the project root.
It builds a separate test ROM and checks the movement, speed registers, gear
and jump samples against six recorded VICE traces. The hill test forces
an uphill grade on the starting road to isolate rollback.

Run `python scripts/test_hill_jumps.py` to check landings and corner cuts.
`python scripts/test_release.py` verifies the cartridge header, scrolls a lap of
each circuit with hazards suppressed, and checks bonus lives and the layout loop.
It tests live double-shot dodges in rounds 7 and 10 separately. The emulator
tests use RAM addresses from the GBDK 4.6.0 build.

## Layout
- `src/drive.h` — PAL speed counters, direction changes, hill response and jump table
- `src/main.c` — scrolling, junctions, player, cars, flags and game screens
- `scripts/course.py` — builds the paths and scenery in `src/course.h` and the shared landscape tiles in `src/land.h`
- `scripts/decode_round1.cjs` — renders a static map from 64 KiB of C64 RAM captured during Round 1. Run `node scripts/decode_round1.cjs build/c.bin c64/round2.png 2` with Node 22. The final argument selects a round from 1 to 12. The ROM build does not need the dump or the tape.
- `art/art.txt` — sprites, landmarks and font as ASCII art (`.` `:` `+` `#` = 4 shades). Edit this, then build.
- `scripts/pack_art.py` — packs the art into `src/art_data.c` as Game Boy 2-bit tiles. The build regenerates both the art and course when Python is available.
- `src/gfx.c` — loads the precomputed terrain and sprite tiles and generates the numbered flag signs
- `src/sfx.c` — music, sound effects and engine hum
- `tools/gbdk/` — GBDK-2020 4.6.0 toolchain (docs: `gbdk_manual.pdf`, samples: `examples/gb`)
- `tools/sameboy/` — SameBoy 1.0.5 emulator

## Build and run
On Windows, unpack GBDK-2020 4.6.0 so that `tools/gbdk/bin/lcc.exe` exists.
For `run.ps1`, also unpack SameBoy 1.0.5 to `tools/sameboy/`.
The repository includes the generated C data. Python 3 regenerates it when
available. The C64 tape is unnecessary for building or playing the ROM.

```powershell
.\build.ps1      # compile to build\hopracer.gb
.\run.ps1        # build, then play in SameBoy as an original Game Boy
```
In SameBoy, hold **Up** to accelerate and tap **X** (Game Boy A) to jump.
Holding **Space** fast-forwards the whole emulator, including the bonus clock.
The project's VICE launcher uses **Space** for jump on the C64.

Other SameBoy keys are Z for B, Enter for Start, Backspace for Select and Esc for the menu.

## Real hardware
Copy `build\hopracer.gb` to the flash cartridge. The ROM is 32 KB with no mapper, so it runs on any cart.

## Notes
- GBDK's `lcc` silently produces nothing when the project path is very long; keep the project in a short path.
