# lantern-menu: `make` builds ./lantern-menu next to lantern.conf, fonts/ and info/, so it runs from here.
# Needs: a C compiler, SDL3 and OpenGL ES 3 headers (see README.md).

CC      ?= cc
PREFIX  ?= /usr/local
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-missing-field-initializers \
           -Isrc -Ivendor $(shell pkg-config --cflags sdl3 glesv2)
LDLIBS  += $(shell pkg-config --libs sdl3 glesv2) -lm -lpthread

SRC     := $(wildcard src/*.c src/draw/*.c src/screens/*.c)
HDR     := $(wildcard src/*.h)

lantern-menu: $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

# compile every file without linking: a quick check that needs no SDL library, only its headers
# (make check SDL_INCLUDE=/path/to/SDL/include)
check:
	@for f in $(SRC); do $(CC) $(CFLAGS) $(if $(SDL_INCLUDE),-I$(SDL_INCLUDE)) -fsyntax-only $$f || exit 1; done; echo "all files compile"

install: lantern-menu
	install -Dm755 lantern-menu $(DESTDIR)$(PREFIX)/bin/lantern-menu
	install -Dm644 lantern.conf $(DESTDIR)$(PREFIX)/share/lantern-menu/lantern.conf
	mkdir -p $(DESTDIR)$(PREFIX)/share/lantern-menu && cp -r info fonts $(DESTDIR)$(PREFIX)/share/lantern-menu/

clean:
	rm -f lantern-menu

.PHONY: check install clean
