/*
 * host.c - replaces the Tcl/Tk layer (sim.c, w_*.c) of the original
 * Micropolis with plain C and a callback struct.
 *
 * Most of this is lifted from the original w_budget.c, w_graph.c, w_util.c,
 * w_update.c, w_stubs.c, w_resrc.c, w_eval.c and sim.c, minus the widgets.
 *
 * Micropolis, Unix Version.  This game was released for the Unix platform
 * in or about 1990 and has been modified for inclusion in the One Laptop
 * Per Child program.  Copyright (C) 1989 - 2007 Electronic Arts Inc.
 * Licensed under the GNU GPL version 3 with the additional terms in COPYING
 * and README. No SimCity trademark rights are granted.
 */
#include <time.h>
#include "micropolis.h"

/* ------------------------------------------------------------------ */
/* Host callbacks                                                     */

static MicropolisHost host;

void mp_set_host(const MicropolisHost *h)
{
  if (h) host = *h;
  else memset(&host, 0, sizeof host);
}

static void host_event(const char *s)
{
  if (host.ui_event) host.ui_event(host.user, s);
}

/* The old code called Eval("UISomething args") into Tcl. Messages and
   sounds get their own callbacks; everything else is passed through. */
void Eval(char *buf)
{
  if (strncmp(buf, "UISetMessage {", 14) == 0) {
    if (host.message) {
      char text[256];
      size_t n = strlen(buf + 14);
      if (n >= sizeof text) n = sizeof text - 1;
      memcpy(text, buf + 14, n); text[n] = 0;
      if (n && text[n - 1] == '}') text[n - 1] = 0;
      host.message(host.user, text, -1, -1);
    }
    return;
  }
  host_event(buf);
}

void MakeSound(char *channel, char *sound)
{
  if (UserSoundOn && host.sound) host.sound(host.user, channel, sound);
}

void DoEarthQuake(void)
{
  MakeSound("city", "Explosion-Low");
  if (host.earthquake) host.earthquake(host.user);
}
void StopEarthquake(void) { ShakeNow = 0; }

/* Redraw requests: an immediate-mode frontend redraws every frame anyway. */
void Kick(void) {}
void InvalidateMaps(void) { NewMap = 1; }
void InvalidateEditors(void) {}
void ResetMapState(void) {}
void ResetEditorState(void) {}
void DropFireBombs(void) { host_event("DropFireBombs"); }
void InitializeSound(void) {}

/* ------------------------------------------------------------------ */
/* Globals that lived in sim.c and w_stubs.c                          */

char *MicropolisVersion = "4.0-raylib";
static Sim the_sim;
Sim *sim = &the_sim;
int sim_delay = 50, sim_skips = 0, sim_skip = 0;
int sim_paused = 0, sim_paused_speed = 3, sim_tty = 0;
int heat_steps = 0, heat_flow = -7, heat_rule = 0;
struct timeval start_time, now_time, beat_time, last_now_time;
char *CityFileName = NULL;
int Startup = 0, StartupGameLevel = 0;
char *StartupName = NULL;
int WireMode = 0, MultiPlayerMode = 0, SugarMode = 0;
int TilesAnimated = 0, DoAnimation = 1, DoMessages = 1, DoNotices = 1;
char *Displays = NULL, *FirstDisplay = NULL;
int ExitReturn = 0;
int UpdateDelayed = 0;

QUAD TotalFunds;
short PunishCnt;
short autoBulldoze, autoBudget;
QUAD LastMesTime;
short GameLevel;
short InitSimLoad;
short ScenarioID;
short SimSpeed;
short SimMetaSpeed;
short UserSoundOn;
char *CityName;
short NoDisasters;
short MesNum;
short EvalChanged;
short flagBlink;

void Spend(int dollars) { SetFunds(TotalFunds - dollars); }
void SetFunds(int dollars) { TotalFunds = dollars; UpdateFunds(); }

/* 60Hz ticks since startup. (The original's math was broken and would
   overflow a 32-bit QUAD anyway.) */
QUAD TickCount(void)
{
  static struct timespec t0;
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  if (t0.tv_sec == 0 && t0.tv_nsec == 0) t0 = t;
  return (QUAD)((t.tv_sec - t0.tv_sec) * 60 + (t.tv_nsec - t0.tv_nsec) / 16666667);
}

Ptr NewPtr(int size) { return (Ptr)calloc(size, sizeof(Byte)); }

void DoNewGame(void) { host_event("UINewGame"); }

/* ------------------------------------------------------------------ */
/* w_update.c                                                         */

short MustUpdateFunds;
short MustUpdateOptions;
QUAD LastCityTime, LastCityYear, LastCityMonth, LastFunds;
QUAD LastR, LastC, LastI;

char *dateStr[12] = {
  "Jan", "Feb", "Mar", "Apr", "May", "Jun",
  "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
};

void UpdateFunds(void) { MustUpdateFunds = 1; }

static void ReallyUpdateFunds(void)
{
  char buf[64];
  if (!MustUpdateFunds) return;
  MustUpdateFunds = 0;
  if (TotalFunds < 0) TotalFunds = 0;
  if (TotalFunds != LastFunds) {
    LastFunds = TotalFunds;
    sprintf(buf, "UISetFunds %d", TotalFunds);
    host_event(buf);
  }
}

void doTimeStuff(void);

void SetYear(int year)
{
  if (year < StartingYear) year = StartingYear;
  year = (year - StartingYear) - (CityTime / 48);
  CityTime += year * 48;
  doTimeStuff();
}

int CurrentYear(void) { return CityTime / 48 + StartingYear; }

static void updateDate(void)
{
  int y, m;
  char buf[128];

  LastCityTime = CityTime >> 2;
  y = ((int)CityTime / 48) + (int)StartingYear;
  m = ((int)CityTime % 48) >> 2;

  if (y >= 1000000) {
    SetYear(StartingYear);
    y = StartingYear;
    SendMes(-40);
  }

  doMessage();

  if ((LastCityYear != y) || (LastCityMonth != m)) {
    LastCityYear = y;
    LastCityMonth = m;
    sprintf(buf, "UISetDate {%s %d} %d %d", dateStr[m], y, m, y);
    host_event(buf);
  }
}

void doTimeStuff(void) { updateDate(); }

static void updateOptions(void)
{
  if (MustUpdateOptions) {
    char buf[64];
    MustUpdateOptions = 0;
    sprintf(buf, "UISetOptions %d %d %d %d %d", autoBudget, autoGo,
            autoBulldoze, !NoDisasters, UserSoundOn);
    host_event(buf);
  }
}

void DoUpdateHeads(void)
{
  ValveFlag = 0;           /* demand valves: read RValve/CValve/IValve */
  doTimeStuff();
  ReallyUpdateFunds();
  updateOptions();
}

void UpdateHeads(void)
{
  MustUpdateFunds = ValveFlag = 1;
  LastCityTime = LastCityYear = LastCityMonth = LastFunds = LastR = -999999;
  DoUpdateHeads();
}

/* ------------------------------------------------------------------ */
/* w_util.c                                                           */

int setSpeed(short speed)
{
  if (speed < 0) speed = 0;
  else if (speed > 3) speed = 3;
  SimMetaSpeed = speed;
  if (sim_paused) {
    sim_paused_speed = SimMetaSpeed;
    speed = 0;
  }
  SimSpeed = speed;
  return 0;
}

int setSkips(int skips) { sim_skips = skips; sim_skip = 0; }

int SetGameLevel(short level) { GameLevel = level; return 0; }

int SetGameLevelFunds(short level)
{
  switch (level) {
  default:
  case 0: SetFunds(20000); SetGameLevel(0); break;
  case 1: SetFunds(10000); SetGameLevel(1); break;
  case 2: SetFunds(5000);  SetGameLevel(2); break;
  }
  return 0;
}

void setAnyCityName(char *name)
{
  char buf[300];
  CityName = name;
  snprintf(buf, sizeof buf, "UISetCityName {%s}", CityName);
  host_event(buf);
}

void setCityName(char *name)
{
  char *cp;
  for (cp = name; *cp; cp++)
    if (!isalnum((unsigned char)*cp)) *cp = '_';
  setAnyCityName(name);
}

/* ------------------------------------------------------------------ */
/* w_keys.c                                                           */

static char LastKeys[5];

void ResetLastKeys(void)
{
  memcpy(LastKeys, "    ", 5);
  PunishCnt = 0;
}

/* ------------------------------------------------------------------ */
/* w_budget.c                                                         */

float roadPercent = 0.0, policePercent = 0.0, firePercent = 0.0;
QUAD roadValue, policeValue, fireValue;
QUAD roadMaxValue, policeMaxValue, fireMaxValue;

void drawCurrPercents(void) {}

void InitFundingLevel(void)
{
  firePercent = 1.0;   fireValue = 0;
  policePercent = 1.0; policeValue = 0;
  roadPercent = 1.0;   roadValue = 0;
}

/* The original popped up the budget window here and waited. We just
   apply the current percentages and tell the frontend. */
static void ShowBudgetWindowAndStartWaiting(void)
{
  host_event("UIShowBudget");
}

static void DoBudgetNow(int fromMenu)
{
  QUAD yumDuckets, total, moreDough;
  QUAD fireInt, policeInt, roadInt;

  fireInt = (int)(((float)FireFund) * firePercent);
  policeInt = (int)(((float)PoliceFund) * policePercent);
  roadInt = (int)(((float)RoadFund) * roadPercent);

  total = fireInt + policeInt + roadInt;
  yumDuckets = TaxFund + TotalFunds;

  if (yumDuckets > total) {
    fireValue = fireInt;
    policeValue = policeInt;
    roadValue = roadInt;
  } else if (total > 0) {
    if (yumDuckets > roadInt) {
      roadValue = roadInt;
      yumDuckets -= roadInt;
      if (yumDuckets > fireInt) {
        fireValue = fireInt;
        yumDuckets -= fireInt;
        if (yumDuckets > policeInt) {
          policeValue = policeInt;
          yumDuckets -= policeInt;
        } else {
          policeValue = yumDuckets;
          policePercent = yumDuckets > 0 ? ((float)yumDuckets) / ((float)PoliceFund) : 0.0;
        }
      } else {
        fireValue = yumDuckets;
        policeValue = 0;
        policePercent = 0.0;
        firePercent = yumDuckets > 0 ? ((float)yumDuckets) / ((float)FireFund) : 0.0;
      }
    } else {
      roadValue = yumDuckets;
      roadPercent = yumDuckets > 0 ? ((float)yumDuckets) / ((float)RoadFund) : 0.0;
      fireValue = 0;
      policeValue = 0;
      firePercent = 0.0;
      policePercent = 0.0;
    }
  } else {
    fireValue = policeValue = roadValue = 0;
    firePercent = policePercent = roadPercent = 1.0;
  }

  fireMaxValue = FireFund;
  policeMaxValue = PoliceFund;
  roadMaxValue = RoadFund;

noMoney:
  if ((!autoBudget) || fromMenu) {
    ShowBudgetWindowAndStartWaiting();
    if (!fromMenu) {
      FireSpend = fireValue;
      PoliceSpend = policeValue;
      RoadSpend = roadValue;
      total = FireSpend + PoliceSpend + RoadSpend;
      moreDough = (QUAD)(TaxFund - total);
      Spend(-moreDough);
    }
    DoUpdateHeads();
  } else {
    if (yumDuckets > total) {
      moreDough = (QUAD)(TaxFund - total);
      Spend(-moreDough);
      FireSpend = FireFund;
      PoliceSpend = PoliceFund;
      RoadSpend = RoadFund;
      DoUpdateHeads();
    } else {
      autoBudget = 0;
      MustUpdateOptions = 1;
      ClearMes();
      SendMes(29);
      goto noMoney;
    }
  }
}

void DoBudget(void) { DoBudgetNow(0); }

/* ------------------------------------------------------------------ */
/* w_graph.c: the history buffers behind the graphs window            */

short NewGraph = 0;
static short AllMax;
unsigned char *History10[HISTORIES];
unsigned char *History120[HISTORIES];
static int HistoryInitialized = 0;
short Graph10Max, Graph120Max;

static void drawMonth(short *hist, unsigned char *s, float scale)
{
  short val, x;
  for (x = 0; x < 120; x++) {
    val = hist[x] * scale;
    if (val < 0) val = 0;
    if (val > 255) val = 255;
    s[119 - x] = val;
  }
}

void doAllGraphs(void)
{
  float scaleValue;

  AllMax = 0;
  if (ResHisMax > AllMax) AllMax = ResHisMax;
  if (ComHisMax > AllMax) AllMax = ComHisMax;
  if (IndHisMax > AllMax) AllMax = IndHisMax;
  if (AllMax <= 128) AllMax = 0;
  scaleValue = AllMax ? 128.0 / AllMax : 1.0;

  drawMonth(ResHis, History10[RES_HIST], scaleValue);
  drawMonth(ComHis, History10[COM_HIST], scaleValue);
  drawMonth(IndHis, History10[IND_HIST], scaleValue);
  drawMonth(MoneyHis, History10[MONEY_HIST], 1.0);
  drawMonth(CrimeHis, History10[CRIME_HIST], 1.0);
  drawMonth(PollutionHis, History10[POLLUTION_HIST], 1.0);

  AllMax = 0;
  if (Res2HisMax > AllMax) AllMax = Res2HisMax;
  if (Com2HisMax > AllMax) AllMax = Com2HisMax;
  if (Ind2HisMax > AllMax) AllMax = Ind2HisMax;
  if (AllMax <= 128) AllMax = 0;
  scaleValue = AllMax ? 128.0 / AllMax : 1.0;

  drawMonth(ResHis + 120, History120[RES_HIST], scaleValue);
  drawMonth(ComHis + 120, History120[COM_HIST], scaleValue);
  drawMonth(IndHis + 120, History120[IND_HIST], scaleValue);
  drawMonth(MoneyHis + 120, History120[MONEY_HIST], 1.0);
  drawMonth(CrimeHis + 120, History120[CRIME_HIST], 1.0);
  drawMonth(PollutionHis + 120, History120[POLLUTION_HIST], 1.0);
}

void ChangeCensus(void) { CensusChanged = 1; }

static void graphDoer(void)
{
  if (CensusChanged) {
    doAllGraphs();
    NewGraph = 1;
    CensusChanged = 0;
  }
}

static void initGraphs(void)
{
  int i;
  if (!HistoryInitialized) {
    HistoryInitialized = 1;
    for (i = 0; i < HISTORIES; i++) {
      History10[i] = (unsigned char *)calloc(120, 1);
      History120[i] = (unsigned char *)calloc(120, 1);
    }
  }
}

void InitGraphMax(void)
{
  int x;

  ResHisMax = ComHisMax = IndHisMax = 0;
  for (x = 118; x >= 0; x--) {
    if (ResHis[x] > ResHisMax) ResHisMax = ResHis[x];
    if (ComHis[x] > ComHisMax) ComHisMax = ComHis[x];
    if (IndHis[x] > IndHisMax) IndHisMax = IndHis[x];
    if (ResHis[x] < 0) ResHis[x] = 0;
    if (ComHis[x] < 0) ComHis[x] = 0;
    if (IndHis[x] < 0) IndHis[x] = 0;
  }
  Graph10Max = ResHisMax;
  if (ComHisMax > Graph10Max) Graph10Max = ComHisMax;
  if (IndHisMax > Graph10Max) Graph10Max = IndHisMax;

  Res2HisMax = Com2HisMax = Ind2HisMax = 0;
  for (x = 238; x >= 120; x--) {
    if (ResHis[x] > Res2HisMax) Res2HisMax = ResHis[x];
    if (ComHis[x] > Com2HisMax) Com2HisMax = ComHis[x];
    if (IndHis[x] > Ind2HisMax) Ind2HisMax = IndHis[x];
    if (ResHis[x] < 0) ResHis[x] = 0;
    if (ComHis[x] < 0) ComHis[x] = 0;
    if (IndHis[x] < 0) IndHis[x] = 0;
  }
  Graph120Max = Res2HisMax;
  if (Com2HisMax > Graph120Max) Graph120Max = Com2HisMax;
  if (Ind2HisMax > Graph120Max) Graph120Max = Ind2HisMax;
}

/* ------------------------------------------------------------------ */
/* w_eval.c                                                           */

char *cityClassStr[6] = {
  "VILLAGE", "TOWN", "CITY", "CAPITAL", "METROPOLIS", "MEGALOPOLIS"
};

void ChangeEval(void) { EvalChanged = 1; }

static void scoreDoer(void)
{
  if (EvalChanged) {
    char buf[128];
    EvalChanged = 0;
    sprintf(buf, "UISetEvaluation %d %d %d %d", CityScore, deltaCityScore,
            CityYes, CityNo);
    host_event(buf);
  }
}

/* ------------------------------------------------------------------ */
/* w_resrc.c: string tables and scenario files in legacy/res          */

char *HomeDir, *ResourceDir, *KeyDir, *HostName;

static struct Resource *Resources = NULL;

static struct StringTable {
  QUAD id;
  int lines;
  char **strings;
  struct StringTable *next;
} *StringTables;

Handle GetResource(char *name, QUAD id)
{
  struct Resource *r = Resources;
  char fname[512];
  struct stat st;
  FILE *fp = NULL;

  while (r != NULL) {
    if ((r->id == id) && (strncmp(r->name, name, 4) == 0))
      return (Handle)&r->buf;
    r = r->next;
  }

  r = (struct Resource *)calloc(1, sizeof(struct Resource));
  memcpy(r->name, name, 4);
  r->id = id;

  snprintf(fname, sizeof fname, "%s/%c%c%c%c.%d", ResourceDir,
           r->name[0], r->name[1], r->name[2], r->name[3], (int)r->id);

  if ((stat(fname, &st) < 0) ||
      ((r->size = st.st_size) == 0) ||
      ((r->buf = (char *)malloc(r->size)) == NULL) ||
      ((fp = fopen(fname, "rb")) == NULL) ||
      (fread(r->buf, sizeof(char), r->size, fp) != (size_t)r->size)) {
    if (fp) fclose(fp);
    fprintf(stderr, "Can't find resource file \"%s\"!\n", fname);
    free(r->buf);
    free(r);
    return NULL;
  }
  fclose(fp);
  r->next = Resources; Resources = r;
  return (Handle)&r->buf;
}

/* A Handle points at the Resource's buf field, which is its first member. */
QUAD ResourceSize(Handle h) { return ((struct Resource *)h)->size; }
char *ResourceName(Handle h) { return ((struct Resource *)h)->name; }
QUAD ResourceID(Handle h) { return ((struct Resource *)h)->id; }

void GetIndString(char *str, int id, short num)
{
  struct StringTable *st;

  for (st = StringTables; st; st = st->next)
    if (st->id == id) break;

  if (!st) {
    QUAD i, lines, size;
    char *buf;
    Handle h = GetResource("stri", id);

    st = (struct StringTable *)calloc(1, sizeof(struct StringTable));
    st->id = id;
    if (h) {
      size = ResourceSize(h);
      buf = (char *)*h;
      for (i = 0, lines = 0; i < size; i++)
        if (buf[i] == '\n') { buf[i] = 0; lines++; }
      st->lines = lines;
      st->strings = (char **)calloc(lines + 1, sizeof(char *));
      for (i = 0; i < lines; i++) {
        st->strings[i] = buf;
        buf += strlen(buf) + 1;
      }
    }
    st->next = StringTables;
    StringTables = st;
  }
  if ((num < 1) || (num > st->lines))
    strcpy(str, "Well I'll be a monkey's uncle!");
  else
    strcpy(str, st->strings[num - 1]);
}

/* ------------------------------------------------------------------ */
/* Engine lifecycle (was sim_init / sim_loop in sim.c)                */

extern void InitSprites(void);
extern void MoveObjects(void);
extern void animateTiles(void);
extern void SimFrame(void);
extern int initMapArrays(void);
extern void ClearMap(void);
extern void InitWillStuff(void);
extern void GenerateSomeCity(int r);
extern int LoadCity(char *filename);
extern int SaveCityAs(char *filename);
extern void LoadScenario(short s);
extern int DoTool(SimView *view, short tool, short x, short y);
extern int do_tool(SimView *view, short state, short x, short y, short first);
extern int ToolDrag(SimView *view, int px, int py);
extern void MakeFire(void), MakeFlood(void), MakeEarthquake(void), MakeMeltdown(void);
extern void MakeTornado(void), MakeMonster(void);

static SimView editor;

int mp_init(const char *resource_dir)
{
  static char rdir[512];
  snprintf(rdir, sizeof rdir, "%s", resource_dir ? resource_dir : "legacy/res");
  ResourceDir = rdir;
  HomeDir = ".";

  gettimeofday(&start_time, NULL);
  gettimeofday(&beat_time, NULL);

  UserSoundOn = 1;
  MustUpdateOptions = 1;
  HaveLastMessage = 0;
  ScenarioID = 0;
  StartingYear = 1900;
  tileSynch = 0x01;
  sim_skips = sim_skip = 0;
  autoGo = 0;            /* the old "jump the view to the disaster" */
  CityTax = 7;
  CityTime = 50;
  NoDisasters = 0;
  PunishCnt = 0;
  autoBulldoze = 1;
  autoBudget = 1;
  MesNum = 0;
  LastMesTime = 0;
  flagBlink = 1;
  SimSpeed = 3;
  ChangeEval();
  MessagePort = 0;
  MesX = MesY = 0;
  sim_paused = 0;
  InitSimLoad = 2;

  initMapArrays();
  initGraphs();
  InitFundingLevel();
  InitSprites();
  StopEarthquake();
  ClearMap();
  InitWillStuff();
  SetFunds(5000);
  SetGameLevelFunds(StartupGameLevel);
  setSpeed(0);
  setSkips(0);

  memset(&editor, 0, sizeof editor);
  editor.tool_state = dozeState;
  return 1;
}

void mp_tick(void)
{
  struct timeval tv;

  if (heat_steps == 0) SimFrame();
  MoveObjects();

  gettimeofday(&tv, NULL);
  flagBlink = (tv.tv_usec < 500000) ? 1 : -1;
  if (DoAnimation) animateTiles();

  DoUpdateHeads();
  graphDoer();
  scoreDoer();
  NewMap = 0;
}

static char *dupstr(const char *s)
{
  char *d = malloc(strlen(s) + 1);
  strcpy(d, s);
  return d;
}

int mp_load_city(const char *path) { return LoadCity(dupstr(path)); }
int mp_save_city(const char *path) { return SaveCityAs(dupstr(path)); }

void mp_generate_city(int seed)
{
  GenerateSomeCity(seed);
  setCityName(dupstr("NewCity"));
  setSpeed(3);
}

int mp_load_scenario(int id)
{
  if (id < 1 || id > 8) return 0;
  LoadScenario(id);
  return 1;
}

void mp_set_speed(int speed) { setSpeed(speed); }
int mp_get_speed(void) { return SimMetaSpeed; }

int mp_tool_apply(int tool, int tx, int ty)
{
  int r;
  if (!TestBounds(tx, ty)) return MP_TOOL_BAD_SPOT;
  editor.tool_state = tool;
  editor.last_x = (tx << 4) + 8;
  editor.last_y = (ty << 4) + 8;
  r = do_tool(&editor, tool, tx << 4, ty << 4, 1);
  if (r == -1) { ClearMes(); SendMes(34); MakeSound("edit", "UhUh"); }
  else if (r == -2) { ClearMes(); SendMes(33); MakeSound("edit", "Sorry"); }
  return r;
}

void mp_tool_drag(int tool, int tx, int ty)
{
  if (!TestBounds(tx, ty)) return;
  editor.tool_state = tool;
  ToolDrag(&editor, (tx << 4) + 8, (ty << 4) + 8);
}

void mp_disaster_fire(void) { MakeFire(); }
void mp_disaster_flood(void) { MakeFlood(); }
void mp_disaster_tornado(void) { MakeTornado(); }
void mp_disaster_earthquake(void) { MakeEarthquake(); }
void mp_disaster_monster(void) { MakeMonster(); }
void mp_disaster_meltdown(void) { MakeMeltdown(); }

int mp_year(void) { return CityTime / 48 + StartingYear; }
int mp_month(void) { return (CityTime % 48) >> 2; }
int mp_funds(void) { return TotalFunds; }
int mp_population(void) { return CityPop; }
const char *mp_city_class(void) { return cityClassStr[CityClass]; }
