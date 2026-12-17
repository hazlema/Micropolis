# Micropolis + raylib
#
#   make            build the headless engine library and the CLI smoke test
#   make game       build the raylib frontend (needs raylib installed, or RAYLIB=path)
#   make run        build and run the game
#
# The engine is old K&R-era C, so we compile it permissively.

CC      ?= cc
CFLAGS  ?= -O2 -g
CORE_CFLAGS = $(CFLAGS) -std=gnu99 -Icore -fno-strict-aliasing -w
APP_CFLAGS  = $(CFLAGS) -std=gnu99 -Icore -Wall -Wno-unused-function

CORE_SRC = $(wildcard core/*.c)
CORE_OBJ = $(patsubst core/%.c,build/core/%.o,$(CORE_SRC))

# raylib: pkg-config if available, else RAYLIB=/path/to/raylib (with include/ and lib/)
ifdef RAYLIB
  RL_CFLAGS = -I$(RAYLIB)/include
  RL_LIBS   = -L$(RAYLIB)/lib -lraylib -lm -lpthread -ldl
else
  RL_CFLAGS = $(shell pkg-config --cflags raylib 2>/dev/null)
  RL_LIBS   = $(shell pkg-config --libs raylib 2>/dev/null || echo -lraylib) -lm -lpthread -ldl
endif

all: build/libmicropolis.a build/mpcli

build/core/%.o: core/%.c core/*.h
	@mkdir -p build/core
	$(CC) $(CORE_CFLAGS) -c $< -o $@

build/libmicropolis.a: $(CORE_OBJ)
	ar rcs $@ $^

build/mpcli: tools/mpcli.c build/libmicropolis.a
	$(CC) $(APP_CFLAGS) $< build/libmicropolis.a -lm -o $@

game: build/micropolis

build/micropolis: game/main.c build/libmicropolis.a
	$(CC) $(APP_CFLAGS) $(RL_CFLAGS) $< build/libmicropolis.a $(RL_LIBS) -o $@

run: game
	./build/micropolis

clean:
	rm -rf build

.PHONY: all game run clean
