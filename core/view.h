/* Minimal replacement for the Tk-era view.h: only what the simulation needs. */
#ifndef MICROPOLIS_VIEW_H
#define MICROPOLIS_VIEW_H

typedef struct SimSprite {
  struct SimSprite *next;
  char *name;
  int type;
  int frame;
  int x, y;
  int width, height;
  int x_offset, y_offset;
  int x_hot, y_hot;
  int orig_x, orig_y;
  int dest_x, dest_y;
  int count, sound_count;
  int dir, new_dir;
  int step, flag, control;
  int turn;
  int accel;
  int speed;
} SimSprite;

/* What used to be a Tk editor widget. The tool code only needs a few fields;
   frontends own drawing entirely. Coordinates are world pixels (tile * 16). */
typedef struct SimView {
  int tool_state;
  int super_user;
  int last_x, last_y;
  int tool_x, tool_y;
  int skip, invalid;
} SimView;

typedef struct Sim {
  int sprites;
  SimSprite *sprite;
} Sim;

#endif
