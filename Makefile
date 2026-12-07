# lantern-menu: `make` builds ./lantern-menu (and ./lantern-admin) next to lantern.conf, fonts/ and info/,
# so it runs from here. `sudo make install` puts them in /usr/local (needed for admin rows without a password).
# Needs: a C compiler, SDL3 and OpenGL ES 3 headers (see README.md).

CC      ?= cc
PREFIX  ?= /usr/local
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-missing-field-initializers \
           -Isrc -Ivendor $(shell pkg-config --cflags sdl3 glesv2)
LDLIBS  += $(shell pkg-config --libs sdl3 glesv2) -lm -lpthread

SRC     := $(wildcard src/*.c src/draw/*.c src/screens/*.c)
HDR     := $(wildcard src/*.h)

all: lantern-menu lantern-admin

lantern-menu: $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $@ $(SRC) $(LDLIBS)

# the small helper that lets approved admin rows run without a password (src/admin/lantern-admin.c)
lantern-admin: src/admin/lantern-admin.c src/conf.c src/conf.h
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Wno-format-truncation -Isrc -o $@ src/admin/lantern-admin.c src/conf.c

# compile every file without linking: a quick check that needs no SDL library, only its headers
# (make check SDL_INCLUDE=/path/to/SDL/include)
check:
	@for f in $(SRC); do $(CC) $(CFLAGS) $(if $(SDL_INCLUDE),-I$(SDL_INCLUDE)) -fsyntax-only $$f || exit 1; done; echo "all files compile"

install: lantern-menu lantern-admin
	install -Dm755 lantern-menu $(DESTDIR)$(PREFIX)/bin/lantern-menu
	install -Dm755 lantern-admin $(DESTDIR)$(PREFIX)/bin/lantern-admin
	install -Dm644 lantern.conf $(DESTDIR)$(PREFIX)/share/lantern-menu/lantern.conf
	mkdir -p $(DESTDIR)$(PREFIX)/share/lantern-menu && cp -r info fonts $(DESTDIR)$(PREFIX)/share/lantern-menu/

clean:
	rm -f lantern-menu lantern-admin

.PHONY: all check install clean
