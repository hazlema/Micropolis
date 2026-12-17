/*
 * micropolis.h - the public face of the headless Micropolis engine.
 *
 * The simulation is Will Wright's original C code (Micropolis, GPLv3,
 * Copyright (C) 1989-2007 Electronic Arts Inc.). Everything that used to go
 * through Tcl/Tk now goes through the MicropolisHost callbacks below, so a
 * frontend (raylib, a terminal, a web page, an AI agent) can drive it.
 *
 * The world is 120 x 100 tiles. Map[x][y] holds a 16-bit cell:
 *   low 10 bits  (LOMASK)  tile index into the 960-tile atlas
 *   high 6 bits  (ALLBITS) flags: PWRBIT CONDBIT BURNBIT BULLBIT ANIMBIT ZONEBIT
 * Include "sim.h" if you want direct access to every global.
 */
#ifndef MICROPOLIS_H
#define MICROPOLIS_H

#include "sim.h"

typedef struct MicropolisHost {
  void *user;
  /* A news ticker message ("Brownouts, build another power plant."). x,y are
     tile coords when the message points at a place, otherwise -1. */
  void (*message)(void *user, const char *text, int x, int y);
  /* A sound cue, e.g. channel "city", sound "Siren". */
  void (*sound)(void *user, const char *channel, const char *sound);
  /* Every other UI notification the old Tcl front end received, verbatim,
     e.g. "UIDidLoadCity", "UIWinGame", "UISetDate {Jan 1900} 0 1900". */
  void (*ui_event)(void *user, const char *event);
  /* The screen should shake (earthquake). */
  void (*earthquake)(void *user);
} MicropolisHost;

/* Tool ids (same order as the original wand states). */
enum {
  MP_TOOL_RESIDENTIAL = residentialState,
  MP_TOOL_COMMERCIAL  = commercialState,
  MP_TOOL_INDUSTRIAL  = industrialState,
  MP_TOOL_FIRE        = fireState,
  MP_TOOL_QUERY       = queryState,
  MP_TOOL_POLICE      = policeState,
  MP_TOOL_WIRE        = wireState,
  MP_TOOL_BULLDOZER   = dozeState,
  MP_TOOL_RAIL        = rrState,
  MP_TOOL_ROAD        = roadState,
  MP_TOOL_STADIUM     = stadiumState,
  MP_TOOL_PARK        = parkState,
  MP_TOOL_SEAPORT     = seaportState,
  MP_TOOL_COAL        = powerState,
  MP_TOOL_NUCLEAR     = nuclearState,
  MP_TOOL_AIRPORT     = airportState,
};

/* Results from mp_tool_apply */
#define MP_TOOL_OK        1
#define MP_TOOL_BLOCKED   0   /* something in the way */
#define MP_TOOL_NO_FUNDS -2
#define MP_TOOL_BAD_SPOT -1

void mp_set_host(const MicropolisHost *host);

/* resource_dir is the folder holding the stri.* / snro.* files (legacy/res). */
int  mp_init(const char *resource_dir);

int  mp_load_city(const char *path);        /* a .cty file; 1 on success */
int  mp_save_city(const char *path);
void mp_generate_city(int seed);            /* random terrain, empty city */
int  mp_load_scenario(int id);              /* 1..8: Dullsville..Rio */

/* Advance one frame: simulation step (respecting speed), sprites, tile
   animation and UI bookkeeping. Call it ~30-60 times a second. */
void mp_tick(void);

void mp_set_speed(int speed);               /* 0 paused, 1 slow .. 3 fast */
int  mp_get_speed(void);

/* Tile coordinates. mp_tool_drag paints a line from the last point, like
   dragging the mouse; call mp_tool_apply first for the starting point. */
int  mp_tool_apply(int tool, int tx, int ty);
void mp_tool_drag(int tool, int tx, int ty);

/* Disasters */
void mp_disaster_fire(void);
void mp_disaster_flood(void);
void mp_disaster_tornado(void);
void mp_disaster_earthquake(void);
void mp_disaster_monster(void);
void mp_disaster_meltdown(void);

/* Readouts */
static inline int mp_tile(int x, int y) { return Map[x][y] & LOMASK; }
static inline int mp_cell(int x, int y) { return Map[x][y]; }
int  mp_year(void);
int  mp_month(void);                        /* 0..11 */
int  mp_funds(void);
int  mp_population(void);
const char *mp_city_class(void);

/* Sprites (trains, planes, copters, ships, monster, tornado, explosions).
   Iterate sim->sprite; skip any with frame == 0. Positions are world pixels. */

#endif
