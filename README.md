# lantern-menu

A game-like menu made of sand (a lamp for a cursor, a carved diamond, the moon, dust in the air) and FATE, a
settings panel whose tabs, pages and rows all come from one text file, `lantern.conf`. It's one standalone
program: no desktop of its own needed. It started as the menu of Golem's Lantern desktop.

## Build and run (Linux)
You need a C compiler, `make`, `pkg-config`, **SDL3** and the **OpenGL ES 3** headers (`libgles-dev` on Debian/Ubuntu, `mesa` on Arch, `mesa-libGLES-devel` on Fedora).
```
git clone https://github.com/Aaryan-25/lantern-menu && cd lantern-menu
make
./lantern-menu
```
SDL3 packages: Arch `sdl3`, Fedora 41+ `SDL3-devel`, Debian 13 / Ubuntu 25.04+ `libsdl3-dev`.
On older systems, build SDL3 from github.com/libsdl-org/SDL (cmake) first.

```
./lantern-menu                     the menu
./lantern-menu --daemon            stay running, hidden: then ./lantern-menu shows it at once
./lantern-menu --send hide         tell the running one (show, fate ..., hide, reload, quit)
./lantern-menu fate WEAVE / Sound  straight to a page of FATE
./lantern-menu --check             every mistake in lantern.conf, with its line
./lantern-menu --set Volume 40     change a row without opening anything
make install                       to /usr/local (PREFIX=... to change)
```
Bind a key (the Windows key, say) to `lantern-menu` in your desktop's keyboard settings. Turn on
**MIMIC → Starting → Start with my computer** and it starts hidden at log-in, so the key opens it at once.
Keys, the mouse (hover, click, right click for back, the wheel) and **B** to turn the paper over
(black ↔ white) all work everywhere. **CONTINUE** lists your open programs on X11 desktops with `wmctrl`.

The first run copies `lantern.conf` to `~/.config/shadow/lantern.conf`. Change that copy: saved changes show
at once. Every line is explained in `info/BUILD/lantern-conf.md`.

## Where things are
```
src/
├── main.c          start-up, and the loop: keys → tick (update) → render (draw)
├── state.h         everything the program remembers (S), and who offers which functions
├── keys.c          what every key does, on every screen
├── mouse.c         the mouse: screens note their clickable spots, this finds the one under the pointer
├── yinyang.c       B: turn the paper over (shadow ↔ negative), with a fade
├── daemon.c        staying in the background; --send; showing and hiding the window
├── admin/lantern-admin.c   the helper for admin rows without a password (its own small program)
├── look.c          the `look` settings → colours, sizes, speeds
├── commands.c      the only place that runs other programs (in threads, with time limits)
├── sound.c         the soft move / choose tones
├── conf.c, conf.h  reads lantern.conf; a broken line becomes a MISTAKES row, never a crash
├── screens/        WHAT to show: each paints a picture in memory
│   ├── menu.c      the menu and SLUMBER
│   ├── panel.c     FATE: tabs, pages, rows
│   ├── info.c      the guide reader
│   ├── picture.c   the picture on the right (moon, an image, or a script's picture)
│   └── alert.c     red alert
└── draw/           HOW to show it
    ├── text.c      letters
    ├── cursor.c    the diamond, and where the lamp glides
    ├── sand.c      showing it with sand, on the GPU (the only file that uses OpenGL ES)
    └── plain.c     showing it plain, with SDL's own 2D drawing (no GPU needed)
```
Three rules keep bugs easy to find: screens never touch the GPU; only `commands.c` runs programs; only
`keys.c` reads keys (and `mouse.c` the mouse). `look.c` decides how much sand; `main.c` decides sand or plain at start.

## Admin rows without a password
Rows marked `admin` run as the system. After `sudo make install`, open **MIMIC → Starting**, type your password
once into **Approve admin rows** and press Enter. From then on those rows run without asking. Your password
isn't saved: approving copies the admin rows' commands into `/etc/lantern-menu/admin.conf` (root's) and adds
one sudo rule that lets you run only `lantern-admin`, which runs only those copies. A value from a row is always
put in quoted, so it can't become a command. Change an admin row, and it stops until you approve again.
**Ask for a password again** undoes it all.

## Sand or plain
It picks by itself. When the graphics chip offers OpenGL ES 3.0 (any PC from about 2011, a Pi 4/5), you get
sand: less of it on a small screen (under 600 lines) or on battery, and less again if frames run slow. When
it doesn't (an older Pi, a computer with no graphics driver), it draws **plain**: the same screens and keys,
sharp words, a glowing lamp, no sand. Force plain with `drawing plain` in the look (MIMIC → Animations →
Drawing) or `LANTERN_DRAW=plain ./lantern-menu`.

## Fonts
Put any TTF at `fonts/lantern.ttf` (or set `font` in the look) and the menu uses it. Without one it uses
DejaVu Serif Bold.

## Quick checks
`make check SDL_INCLUDE=path/to/SDL/include` compiles every file without linking.
`LANTERN_SHOT=out.ppm LANTERN_SIZE=1280x720 ./lantern-menu` draws for 4 seconds, saves the screen, and quits
(`LANTERN_SHOT_THEN="fate WEAVE / Sound"` adds a second picture).
