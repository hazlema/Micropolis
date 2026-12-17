/*
 * mpcli - headless smoke test for the Micropolis engine.
 *
 *   build/mpcli [city.cty | -scenario N | -generate SEED] [months]
 *
 * Loads (or generates) a city, runs the simulation, and prints a line a year.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "micropolis.h"

static void on_message(void *u, const char *text, int x, int y)
{
  (void)u; (void)x; (void)y;
  printf("  [news] %s\n", text);
}

static void on_event(void *u, const char *ev)
{
  (void)u;
  if (getenv("MP_VERBOSE")) printf("  [ui] %s\n", ev);
}

static void print_ascii_map(void)
{
  /* 1 char per 4x4 tiles: rough look at the land */
  for (int y = 0; y < WORLD_Y; y += 4) {
    for (int x = 0; x < WORLD_X; x += 2) {
      int t = mp_tile(x, y);
      char c = '.';
      if (t >= RIVER && t <= LASTRIVEDGE) c = '~';
      else if (t >= TREEBASE && t <= WOODS5) c = '^';
      else if (t >= ROADBASE && t <= LASTROAD) c = '=';
      else if (t >= POWERBASE && t <= LASTPOWER) c = '+';
      else if (t >= RAILBASE && t <= LASTRAIL) c = '#';
      else if (t >= RESBASE && t < COMBASE) c = 'r';
      else if (t >= COMBASE && t < INDBASE) c = 'c';
      else if (t >= INDBASE && t <= LASTIND) c = 'i';
      else if (t > LASTIND && t <= LASTZONE) c = 'B';
      else if (t >= FIREBASE && t <= LASTFIRE) c = '*';
      printf("%c", c);
    }
    printf("\n");
  }
}

int main(int argc, char **argv)
{
  const char *res = getenv("MP_RES") ? getenv("MP_RES") : "legacy/res";
  MicropolisHost host = {0};
  host.message = on_message;
  host.ui_event = on_event;
  mp_set_host(&host);
  mp_init(res);

  int months = 240;
  int ok = 1;
  if (argc > 2 && strcmp(argv[1], "-scenario") == 0) {
    ok = mp_load_scenario(atoi(argv[2]));
    if (argc > 3) months = atoi(argv[3]);
  } else if (argc > 2 && strcmp(argv[1], "-generate") == 0) {
    mp_generate_city(atoi(argv[2]));
    if (argc > 3) months = atoi(argv[3]);
  } else if (argc > 1) {
    ok = mp_load_city(argv[1]);
    if (argc > 2) months = atoi(argv[2]);
  } else {
    ok = mp_load_city("legacy/cities/haight.cty");
  }
  if (!ok) { fprintf(stderr, "could not load city\n"); return 1; }

  mp_set_speed(3);
  printf("%s, %s %d, funds $%d\n", CityName ? CityName : "?",
         dateStr[mp_month()], mp_year(), mp_funds());
  print_ascii_map();

  int start = CityTime;
  int last_year = mp_year();
  /* CityTime advances 4 per month at full speed every 16 SimFrames */
  long frames = 0;
  while ((CityTime - start) < months * 4 && frames < 2000000) {
    mp_tick();
    frames++;
    if (mp_year() != last_year) {
      last_year = mp_year();
      printf("%d  pop %7d  funds $%7d  score %4d  %s  R%+5d C%+5d I%+5d\n",
             mp_year(), mp_population(), mp_funds(), CityScore,
             mp_city_class(), RValve, CValve, IValve);
    }
  }
  printf("ran %ld frames\n", frames);
  print_ascii_map();
  return 0;
}
