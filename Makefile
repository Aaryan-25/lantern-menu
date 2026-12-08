# lantern-menu: `make` builds ./lantern-menu and ./lantern-admin (and ./lantern, the desktop, when wlroots 0.19 is
# there) next to lantern.conf, fonts/ and info/, so they run from here. `sudo make install` puts them in /usr/local
# (needed for admin rows without a password).
# Needs: a C compiler, SDL3 and the OpenGL ES 3 headers; for lantern also wlroots 0.19 (see README.md).

CC      ?= cc
PREFIX  ?= /usr/local
CFLAGS  ?= -O2 -g
CFLAGS  += -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-missing-field-initializers \
           -Isrc -Ivendor $(shell pkg-config --cflags sdl3 glesv2)
LDLIBS  += $(shell pkg-config --libs sdl3 glesv2) -lm -lpthread

SRC     := $(wildcard src/*.c src/draw/*.c src/screens/*.c)
HDR     := $(wildcard src/*.h)

# lantern, the desktop (compositor/), needs wlroots 0.19: built when it's there, skipped when it isn't
WLR_PC   := wlroots-0.19 wayland-server xkbcommon libinput
HAVE_WLR := $(shell pkg-config --exists wlroots-0.19 && echo yes)

all: lantern-menu lantern-admin $(if $(HAVE_WLR),lantern)

lantern-menu: $(SRC) $(HDR)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRC) $(LDLIBS)

# the small helper that lets approved admin rows run without a password (src/admin/lantern-admin.c)
lantern-admin: src/admin/lantern-admin.c src/conf.c src/conf.h
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Wno-format-truncation -Isrc -o $@ src/admin/lantern-admin.c src/conf.c

# the desktop: a small Wayland compositor (compositor/)
lantern: $(wildcard compositor/*.c compositor/*.h) src/conf.c src/conf.h compositor/xdg-shell-protocol.h
	$(CC) -std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -Wno-missing-field-initializers \
	    -DWLR_USE_UNSTABLE -Isrc -Icompositor $(shell pkg-config --cflags $(WLR_PC)) \
	    -o $@ $(wildcard compositor/*.c) src/conf.c $(shell pkg-config --libs $(WLR_PC))

compositor/xdg-shell-protocol.h:
	wayland-scanner server-header $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml $@

# compile every file without linking: a quick check that needs no SDL library, only its headers
# (make check SDL_INCLUDE=/path/to/SDL/include)
check:
	@for f in $(SRC); do $(CC) $(CFLAGS) $(if $(SDL_INCLUDE),-I$(SDL_INCLUDE)) -fsyntax-only $$f || exit 1; done; echo "all files compile"

install: all
	install -Dm755 lantern-menu $(DESTDIR)$(PREFIX)/bin/lantern-menu
	install -Dm755 lantern-admin $(DESTDIR)$(PREFIX)/bin/lantern-admin
	if [ -f lantern ]; then install -Dm755 lantern $(DESTDIR)$(PREFIX)/bin/lantern; fi
	install -Dm644 lantern.conf $(DESTDIR)$(PREFIX)/share/lantern-menu/lantern.conf
	mkdir -p $(DESTDIR)$(PREFIX)/share/lantern-menu && cp -r info fonts $(DESTDIR)$(PREFIX)/share/lantern-menu/

clean:
	rm -f lantern-menu lantern-admin lantern compositor/xdg-shell-protocol.h

.PHONY: all check install clean
