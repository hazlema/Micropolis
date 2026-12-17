/*
 * Micropolis, raylib edition - frontend.
 *
 * The simulation lives in core/ (Will Wright's original engine, GPLv3,
 * Copyright (C) 1989-2007 Electronic Arts Inc.). This file only draws it and
 * feeds it input.
 *
 * Controls
 *   Left mouse          use the current tool (drag for roads, wires, rails)
 *   Right/middle drag   pan          Wheel      zoom
 *   WASD / arrows       pan
 *   Toolbar or keys     B bulldoze  R road  W wire  T rail  Z/X/C res/com/ind
 *                       P park  O police  F fire dept  Q query
 *   Space               pause / resume       + / -  speed
 *   N new random city   L load next city     1-8 scenarios
 *   F1 fire  F2 flood  F3 tornado  F4 earthquake  F5 monster  F6 meltdown
 *   F9 save to build/my.cty
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "raylib.h"
#include "micropolis.h"

extern short toolSize[];
extern short toolOffset[];
extern QUAD CostOf[];

#define TILE 16
#define ATLAS_COLS 32
#define TICK_HZ 30.0
#define HUD_H 56
#define BAR_W 92

/* ------------------------------------------------------------------ */
/* Assets                                                             */

static Texture2D tiles;
static Texture2D sprites[9][16];     /* [type][frame-1] */
static int sprite_frames[9];

typedef struct { const char *name; Sound snd; int loaded; } Sfx;
static Sfx sfx[64];
static int sfx_count;
static int audio_ok;

static void load_sprites(void)
{
  for (int t = 1; t <= 8; t++) {
    for (int f = 0; f < 16; f++) {
      const char *p = TextFormat("assets/sprites/obj%d-%d.png", t, f);
      if (!FileExists(p)) break;
      sprites[t][f] = LoadTexture(p);
      sprite_frames[t] = f + 1;
    }
  }
}

/* "HonkHonk-Low -speed 80" -> legacy/res/sounds/honkhonk-low.wav */
static void play_sound(const char *name)
{
  if (!audio_ok || !name) return;
  char key[64];
  int i = 0;
  for (; name[i] && name[i] != ' ' && i < 63; i++)
    key[i] = (name[i] >= 'A' && name[i] <= 'Z') ? name[i] + 32 : name[i];
  key[i] = 0;

  for (int s = 0; s < sfx_count; s++)
    if (strcmp(sfx[s].name, key) == 0) {
      if (sfx[s].loaded && !IsSoundPlaying(sfx[s].snd)) PlaySound(sfx[s].snd);
      return;
    }
  if (sfx_count >= 64) return;
  Sfx *n = &sfx[sfx_count++];
  n->name = strdup(key);
  const char *p = TextFormat("legacy/res/sounds/%s.wav", key);
  if (FileExists(p)) {
    n->snd = LoadSound(p);
    n->loaded = 1;
    SetSoundVolume(n->snd, 0.5f);
    PlaySound(n->snd);
  }
}

/* ------------------------------------------------------------------ */
/* Engine callbacks                                                   */

static char ticker[256] = "Welcome to Micropolis.";
static double ticker_time;
static char zone_status[6][128];
static double zone_status_time = -100;
static float shake;

static void on_message(void *u, const char *text, int x, int y)
{
  (void)u; (void)x; (void)y;
  snprintf(ticker, sizeof ticker, "%s", text);
  ticker_time = GetTime();
}

static void on_sound(void *u, const char *channel, const char *sound)
{
  (void)u; (void)channel;
  play_sound(sound);
}

/* Pull the {braced} fields out of "UIShowZoneStatus {a} {b} ..." */
static void on_event(void *u, const char *ev)
{
  (void)u;
  if (strncmp(ev, "UIShowZoneStatus", 16) == 0) {
    const char *p = ev + 16;
    for (int i = 0; i < 6; i++) {
      const char *a = strchr(p, '{'), *b = a ? strchr(a, '}') : NULL;
      if (!a || !b) { zone_status[i][0] = 0; continue; }
      int n = (int)(b - a - 1);
      if (n > 127) n = 127;
      memcpy(zone_status[i], a + 1, n);
      zone_status[i][n] = 0;
      p = b + 1;
    }
    zone_status_time = GetTime();
  } else if (strncmp(ev, "UIWinGame", 9) == 0) {
    on_message(NULL, "You won the scenario! The citizens throw a parade.", -1, -1);
  } else if (strncmp(ev, "UILoseGame", 10) == 0) {
    on_message(NULL, "Scenario lost. You have been run out of town.", -1, -1);
  }
}

static void on_earthquake(void *u) { (void)u; shake = 3.0f; }

/* ------------------------------------------------------------------ */
/* Tools                                                              */

typedef struct {
  int tool;
  const char *icon;
  const char *label;
  int key;
} ToolButton;

static const ToolButton buttons[] = {
  { MP_TOOL_BULLDOZER,   "icdozr", "Bulldoze",   KEY_B },
  { MP_TOOL_ROAD,        "icroad", "Road",       KEY_R },
  { MP_TOOL_RAIL,        "icrail", "Rail",       KEY_T },
  { MP_TOOL_WIRE,        "icwire", "Wire",       KEY_W },
  { MP_TOOL_PARK,        "icpark", "Park",       KEY_P },
  { MP_TOOL_RESIDENTIAL, "icres",  "Residential",KEY_Z },
  { MP_TOOL_COMMERCIAL,  "iccom",  "Commercial", KEY_X },
  { MP_TOOL_INDUSTRIAL,  "icind",  "Industrial", KEY_C },
  { MP_TOOL_POLICE,      "icpol",  "Police",     KEY_O },
  { MP_TOOL_FIRE,        "icfire", "Fire Dept",  KEY_F },
  { MP_TOOL_STADIUM,     "icstad", "Stadium",    0 },
  { MP_TOOL_SEAPORT,     "icseap", "Seaport",    0 },
  { MP_TOOL_COAL,        "iccoal", "Coal Power", 0 },
  { MP_TOOL_NUCLEAR,     "icnuc",  "Nuclear",    0 },
  { MP_TOOL_AIRPORT,     "icairp", "Airport",    0 },
  { MP_TOOL_QUERY,       "icqry",  "Query",      KEY_Q },
};
#define NBUTTONS ((int)(sizeof buttons / sizeof buttons[0]))
static Texture2D icon[NBUTTONS], icon_hi[NBUTTONS];

static const char *tool_sound(int tool)
{
  switch (tool) {
  case MP_TOOL_BULLDOZER: return "bulldozer";
  case MP_TOOL_ROAD: return "road";
  case MP_TOOL_RAIL: return "rail";
  case MP_TOOL_WIRE: return "wire";
  case MP_TOOL_PARK: return "park";
  case MP_TOOL_RESIDENTIAL: return "res";
  case MP_TOOL_COMMERCIAL: return "com";
  case MP_TOOL_INDUSTRIAL: return "ind";
  case MP_TOOL_POLICE: return "police";
  case MP_TOOL_FIRE: return "fire";
  case MP_TOOL_STADIUM: return "stadium";
  case MP_TOOL_SEAPORT: return "seaport";
  case MP_TOOL_COAL: return "coal";
  case MP_TOOL_NUCLEAR: return "nuclear";
  case MP_TOOL_AIRPORT: return "airport";
  case MP_TOOL_QUERY: return "query";
  }
  return NULL;
}

/* ------------------------------------------------------------------ */
/* Drawing                                                            */

static Rectangle tile_src(int t)
{
  return (Rectangle){ (float)((t % ATLAS_COLS) * TILE), (float)((t / ATLAS_COLS) * TILE), TILE, TILE };
}

static void draw_map(Camera2D cam, int sw, int sh)
{
  Vector2 tl = GetScreenToWorld2D((Vector2){ BAR_W, HUD_H }, cam);
  Vector2 br = GetScreenToWorld2D((Vector2){ (float)sw, (float)sh }, cam);
  int x0 = (int)floorf(tl.x / TILE) - 1, y0 = (int)floorf(tl.y / TILE) - 1;
  int x1 = (int)ceilf(br.x / TILE) + 1, y1 = (int)ceilf(br.y / TILE) + 1;
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > WORLD_X) x1 = WORLD_X;
  if (y1 > WORLD_Y) y1 = WORLD_Y;

  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      int cell = Map[x][y];
      int t = cell & LOMASK;
      /* Unpowered zones blink a lightning bolt, like the original editor */
      if ((cell & ZONEBIT) && !(cell & PWRBIT) && flagBlink < 0) t = LIGHTNINGBOLT;
      if (t >= TILE_COUNT) t = 0;
      DrawTextureRec(tiles, tile_src(t), (Vector2){ (float)(x * TILE), (float)(y * TILE) }, WHITE);
    }
  }
}

static void draw_sprites(void)
{
  for (SimSprite *s = sim->sprite; s; s = s->next) {
    if (s->frame == 0 || s->type < 1 || s->type > 8) continue;
    int f = s->frame - 1;
    if (f >= sprite_frames[s->type]) continue;
    Texture2D tex = sprites[s->type][f];
    DrawTexture(tex, s->x + s->x_offset, s->y + s->y_offset, WHITE);
  }
}

static void draw_valve(int x, int y, const char *label, int v, int range, Color c)
{
  float frac = (float)v / range;
  if (frac > 1) frac = 1;
  if (frac < -1) frac = -1;
  int h = 18;
  DrawRectangle(x, y + 2, 14, h * 2, (Color){ 30, 30, 30, 255 });
  if (frac >= 0) DrawRectangle(x + 2, y + 2 + h - (int)(h * frac), 10, (int)(h * frac), c);
  else DrawRectangle(x + 2, y + 2 + h, 10, (int)(-h * frac), Fade(c, 0.5f));
  DrawLine(x, y + 2 + h, x + 14, y + 2 + h, GRAY);
  DrawText(label, x + 3, y + 2 * h + 4, 10, RAYWHITE);
}

static const char *money(int v)
{
  static char buf[32];
  char raw[24];
  snprintf(raw, sizeof raw, "%d", v < 0 ? -v : v);
  int n = (int)strlen(raw), o = 0;
  buf[o++] = '$';
  if (v < 0) buf[o++] = '-';
  for (int i = 0; i < n; i++) {
    buf[o++] = raw[i];
    if ((n - i - 1) % 3 == 0 && i != n - 1) buf[o++] = ',';
  }
  buf[o] = 0;
  return buf;
}

/* ------------------------------------------------------------------ */

static FilePathList cities;
static int city_index = -1;

static void center_camera(Camera2D *cam, int sw, int sh)
{
  cam->target = (Vector2){ WORLD_X * TILE / 2.0f, WORLD_Y * TILE / 2.0f };
  cam->offset = (Vector2){ BAR_W + (sw - BAR_W) / 2.0f, HUD_H + (sh - HUD_H) / 2.0f };
}

static void find_assets(void)
{
  if (FileExists("assets/tiles.png")) return;
  const char *app = GetApplicationDirectory();       /* build/ */
  ChangeDirectory(TextFormat("%s..", app));
}

int main(int argc, char **argv)
{
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
  InitWindow(1280, 800, "Micropolis");
  SetTargetFPS(60);
  SetExitKey(0);
  find_assets();

  InitAudioDevice();
  audio_ok = IsAudioDeviceReady();

  tiles = LoadTexture("assets/tiles.png");
  load_sprites();
  for (int i = 0; i < NBUTTONS; i++) {
    icon[i] = LoadTexture(TextFormat("assets/icons/%s.png", buttons[i].icon));
    icon_hi[i] = LoadTexture(TextFormat("assets/icons/%shi.png", buttons[i].icon));
  }

  MicropolisHost host = { 0 };
  host.message = on_message;
  host.sound = on_sound;
  host.ui_event = on_event;
  host.earthquake = on_earthquake;
  mp_set_host(&host);
  mp_init("legacy/res");

  cities = LoadDirectoryFilesEx("legacy/cities", ".cty", false);

  if (argc > 1) mp_load_city(argv[1]);
  else mp_load_city("legacy/cities/haight.cty");
  mp_set_speed(3);

  Camera2D cam = { 0 };
  cam.zoom = 2.0f;
  center_camera(&cam, GetScreenWidth(), GetScreenHeight());

  int tool = MP_TOOL_ROAD;
  int dragging = 0, last_tx = -1, last_ty = -1;
  int paused = 0, speed = 3;
  double acc = 0;
  char *screenshot = getenv("MP_SCREENSHOT");   /* headless check: draw N frames then save */
  if (getenv("MP_ZOOM")) cam.zoom = (float)atof(getenv("MP_ZOOM"));
  if (getenv("MP_MONSTER")) {
    mp_disaster_monster();
    for (SimSprite *s = sim->sprite; s; s = s->next)
      if (s->type == GOD && s->frame) cam.target = (Vector2){ (float)s->x, (float)s->y };
  }
  int frames = 0;

  while (!WindowShouldClose()) {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    Vector2 mouse = GetMousePosition();
    int over_ui = mouse.x < BAR_W || mouse.y < HUD_H;

    /* ---- camera ---- */
    float wheel = GetMouseWheelMove();
    if (wheel != 0 && !over_ui) {
      Vector2 before = GetScreenToWorld2D(mouse, cam);
      cam.zoom *= (wheel > 0) ? 1.15f : 1 / 1.15f;
      if (cam.zoom < 0.5f) cam.zoom = 0.5f;
      if (cam.zoom > 6.0f) cam.zoom = 6.0f;
      Vector2 after = GetScreenToWorld2D(mouse, cam);
      cam.target.x += before.x - after.x;
      cam.target.y += before.y - after.y;
    }
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT) || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
      Vector2 d = GetMouseDelta();
      cam.target.x -= d.x / cam.zoom;
      cam.target.y -= d.y / cam.zoom;
    }
    float pan = 600.0f * GetFrameTime() / cam.zoom;
    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) cam.target.x -= pan;
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) cam.target.x += pan;
    if (IsKeyDown(KEY_UP)) cam.target.y -= pan;
    if (IsKeyDown(KEY_DOWN) || IsKeyDown(KEY_S)) cam.target.y += pan;
    if (cam.target.x < 0) cam.target.x = 0;
    if (cam.target.y < 0) cam.target.y = 0;
    if (cam.target.x > WORLD_X * TILE) cam.target.x = WORLD_X * TILE;
    if (cam.target.y > WORLD_Y * TILE) cam.target.y = WORLD_Y * TILE;
    cam.offset = (Vector2){ BAR_W + (sw - BAR_W) / 2.0f, HUD_H + (sh - HUD_H) / 2.0f };

    /* ---- keys ---- */
    for (int i = 0; i < NBUTTONS; i++)
      if (buttons[i].key && IsKeyPressed(buttons[i].key)) tool = buttons[i].tool;
    if (IsKeyPressed(KEY_SPACE)) { paused = !paused; mp_set_speed(paused ? 0 : speed); }
    if (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)) { if (speed < 3) speed++; paused = 0; mp_set_speed(speed); }
    if (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)) { if (speed > 1) speed--; paused = 0; mp_set_speed(speed); }
    if (IsKeyPressed(KEY_N)) { mp_generate_city(GetRandomValue(0, 1 << 30)); SetFunds(20000); }
    if (IsKeyPressed(KEY_L) && cities.count > 0) {
      city_index = (city_index + 1) % cities.count;
      mp_load_city(cities.paths[city_index]);
      on_message(NULL, TextFormat("Loaded %s", GetFileName(cities.paths[city_index])), -1, -1);
    }
    for (int k = 0; k < 8; k++)
      if (IsKeyPressed(KEY_ONE + k)) mp_load_scenario(k + 1);
    if (IsKeyPressed(KEY_F1)) mp_disaster_fire();
    if (IsKeyPressed(KEY_F2)) mp_disaster_flood();
    if (IsKeyPressed(KEY_F3)) mp_disaster_tornado();
    if (IsKeyPressed(KEY_F4)) mp_disaster_earthquake();
    if (IsKeyPressed(KEY_F5)) mp_disaster_monster();
    if (IsKeyPressed(KEY_F6)) mp_disaster_meltdown();
    if (IsKeyPressed(KEY_F9)) {
      MakeDirectory("build");
      on_message(NULL, mp_save_city("build/my.cty") ? "Saved build/my.cty" : "Save failed", -1, -1);
    }

    /* ---- toolbar ---- */
    int bx = 6, by = HUD_H + 6;
    int hover_button = -1;
    for (int i = 0; i < NBUTTONS; i++) {
      Rectangle r = { (float)(bx + (i % 2) * 42), (float)(by + (i / 2) * 54), 40, 52 };
      if (CheckCollisionPointRec(mouse, r)) {
        hover_button = i;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) tool = buttons[i].tool;
      }
    }

    /* ---- tool use ---- */
    Vector2 wm = GetScreenToWorld2D(mouse, cam);
    int tx = (int)floorf(wm.x / TILE), ty = (int)floorf(wm.y / TILE);
    if (!over_ui && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
      int r = mp_tool_apply(tool, tx, ty);
      if (r == 1) play_sound(tool_sound(tool));
      dragging = 1; last_tx = tx; last_ty = ty;
    } else if (dragging && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
      if ((tx != last_tx || ty != last_ty) && toolSize[tool] == 1) {
        mp_tool_drag(tool, tx, ty);
        last_tx = tx; last_ty = ty;
      }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) dragging = 0;

    /* ---- simulate at a fixed rate ---- */
    acc += GetFrameTime();
    if (acc > 0.25) acc = 0.25;
    while (acc >= 1.0 / TICK_HZ) {
      mp_tick();
      acc -= 1.0 / TICK_HZ;
    }

    /* ---- draw ---- */
    Camera2D view = cam;
    if (shake > 0) {
      shake -= GetFrameTime();
      view.offset.x += GetRandomValue(-6, 6);
      view.offset.y += GetRandomValue(-6, 6);
    }

    BeginDrawing();
    ClearBackground((Color){ 20, 20, 28, 255 });

    BeginMode2D(view);
    draw_map(view, sw, sh);
    draw_sprites();
    if (!over_ui && TestBounds(tx, ty)) {
      int size = toolSize[tool] ? toolSize[tool] : 1;
      int ox = tx - toolOffset[tool], oy = ty - toolOffset[tool];
      Color c = (TotalFunds >= CostOf[tool]) ? (Color){ 255, 255, 0, 200 } : (Color){ 255, 60, 60, 220 };
      DrawRectangleLinesEx((Rectangle){ (float)(ox * TILE), (float)(oy * TILE), (float)(size * TILE), (float)(size * TILE) },
                           1.5f / view.zoom * 2, c);
    }
    EndMode2D();

    /* HUD */
    DrawRectangle(0, 0, sw, HUD_H, (Color){ 40, 40, 52, 255 });
    DrawText(TextFormat("%s", CityName ? CityName : "Micropolis"), 10, 8, 20, RAYWHITE);
    DrawText(TextFormat("%s %d", dateStr[mp_month()], mp_year()), 10, 32, 16, LIGHTGRAY);
    DrawText(money(mp_funds()), 220, 8, 20, (Color){ 140, 230, 140, 255 });
    DrawText(TextFormat("Pop %d  %s", mp_population(), mp_city_class()), 220, 32, 16, LIGHTGRAY);
    const char *spd[] = { "Paused", "Slow", "Medium", "Fast" };
    DrawText(paused ? "Paused" : spd[speed], 470, 8, 20, paused ? ORANGE : RAYWHITE);
    DrawText(TextFormat("Score %d   Tax %d%%", CityScore, CityTax), 470, 32, 16, LIGHTGRAY);
    draw_valve(680, 4, "R", RValve, 2000, (Color){ 80, 220, 80, 255 });
    draw_valve(700, 4, "C", CValve, 1500, (Color){ 80, 140, 255, 255 });
    draw_valve(720, 4, "I", IValve, 1500, (Color){ 240, 220, 60, 255 });
    float age = (float)(GetTime() - ticker_time);
    Color tc = age < 3 ? YELLOW : RAYWHITE;
    DrawText(ticker, 760, 20, 18, tc);

    /* toolbar */
    DrawRectangle(0, HUD_H, BAR_W, sh - HUD_H, (Color){ 32, 32, 42, 255 });
    for (int i = 0; i < NBUTTONS; i++) {
      int x = bx + (i % 2) * 42, y = by + (i / 2) * 54;
      Texture2D t = (buttons[i].tool == tool) ? icon_hi[i] : icon[i];
      float k = fminf(38.0f / t.width, 50.0f / t.height);   /* icons come in a few sizes */
      float w = t.width * k, h = t.height * k;
      DrawTexturePro(t, (Rectangle){ 0, 0, (float)t.width, (float)t.height },
                     (Rectangle){ x + (40 - w) / 2, y + (52 - h) / 2, w, h }, (Vector2){ 0 }, 0, WHITE);
      if (buttons[i].tool == tool) DrawRectangleLines(x, y, 40, 52, YELLOW);
    }
    int ty2 = by + ((NBUTTONS + 1) / 2) * 54 + 6;
    DrawText(hover_button >= 0 ? buttons[hover_button].label : "", 6, ty2, 10, RAYWHITE);
    if (hover_button >= 0)
      DrawText(money(CostOf[buttons[hover_button].tool]), 6, ty2 + 12, 10, (Color){ 140, 230, 140, 255 });
    DrawText("F1-F6\ndisasters\n\nN new  L load\n1-8 scenario\nSpace pause", 6, sh - 90, 10, GRAY);

    /* query results */
    if (GetTime() - zone_status_time < 6) {
      int px = sw - 300, py = HUD_H + 10;
      DrawRectangle(px, py, 290, 118, Fade(BLACK, 0.8f));
      DrawText(zone_status[0], px + 8, py + 8, 18, YELLOW);
      const char *lab[] = { "Density", "Value", "Crime", "Pollution", "Growth" };
      for (int i = 1; i < 6; i++)
        DrawText(TextFormat("%-10s %s", lab[i - 1], zone_status[i]), px + 8, py + 12 + i * 18, 14, RAYWHITE);
    }

    EndDrawing();

    if (screenshot && ++frames == 90) {
      TakeScreenshot(screenshot);
      break;
    }
  }

  UnloadDirectoryFiles(cities);
  if (audio_ok) CloseAudioDevice();
  CloseWindow();
  return 0;
}
