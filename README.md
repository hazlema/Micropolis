# Micropolis, raylib edition

Will Wright's original 1989 city simulator, the code EA released as GPL
"Micropolis", with the Tcl/Tk/X11 front end ripped out and replaced by a
small C API and a raylib renderer.

![The monster visits Kobe](docs/monster.png)

## Build and run (Linux)

You need a C compiler, `make`, `git`, and raylib's X11/GL headers
(on Debian/Ubuntu: `sudo apt install build-essential git libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev`).

```sh
make raylib     # one time: fetches and builds raylib 5.5 into build/raylib
make run        # builds the engine + game and starts it in haight.cty
```

Run from the repo root (it finds `assets/` and `legacy/` relative to it).
`./build/micropolis path/to/city.cty` loads a specific city.

## Controls

| | |
|---|---|
| Left mouse | use tool (drag to lay roads, rails, wire) |
| Right/middle drag, WASD/arrows | pan |
| Wheel | zoom |
| B R T W P | bulldoze, road, rail, wire, park |
| Z X C | residential, commercial, industrial |
| O F Q | police, fire dept, query |
| Space, + / - | pause, speed |
| N | new random map |
| L | cycle through the bundled cities |
| 1-8 | scenarios (Dullsville, San Francisco 1906, Hamburg, Bern, Tokyo, Detroit, Boston, Rio) |
| F1-F6 | fire, flood, tornado, earthquake, monster, meltdown |
| F9 | save to build/my.cty |

## Layout

```
core/         the engine: original s_*.c simulation + sprite/tool logic pulled
              out of the old widget files. No Tcl, no X11.
  micropolis.h  public API: mp_init, mp_load_city, mp_tick, mp_tool_apply, ...
  host.c        replaces the Tcl/Tk layer; UI notifications go to callbacks
game/main.c   raylib frontend (one file)
tools/mpcli.c headless smoke test: `./build/mpcli -scenario 2 24`
assets/       tile atlas (32x30 tiles of 16px), sprites, tool icons as PNG
legacy/       the untouched original source tree, for reference
```

The world is `Map[x][y]`, 120 x 100 shorts. Low 10 bits are the tile index,
high 6 bits are flags (powered, conductive, burnable, bulldozable, animated,
zone center). Sprites (trains, copters, planes, ships, monster, tornado,
explosions) are a linked list at `sim->sprite`, positions in world pixels.

Hooking up a new frontend is: fill in a `MicropolisHost`, call `mp_init`,
load a city, call `mp_tick()` ~30 times a second, draw `Map`.

## Changes from the original engine

- `QUAD` was `long`, which is 64-bit on modern systems and broke city file
  loading. Now `int32_t`.
- Little-endian byte swapping is on by default (city files are big-endian).
- `TickCount()` had broken arithmetic; message timeouts now work.
- `MakeMonster()` had `if (!done == 0)`, so on maps without a river the
  monster never appeared. Fixed.
- The budget window no longer blocks the sim; auto-budget applies.
- Chalk/eraser doodle tools are gone for now.

## License

GPL version 3, see `COPYING`, plus EA's additional terms in
`legacy/README`. In short: no SimCity trademark rights are granted, so this
must not be distributed as "SimCity" or as affiliated with Electronic Arts.
Original code Copyright (C) 1989-2007 Electronic Arts Inc.; Unix port and
Tcl/Tk version by Don Hopkins.
