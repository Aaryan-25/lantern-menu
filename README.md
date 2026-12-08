# lantern-menu

A game-like menu made of sand (a lamp for a cursor, dust in the air, black and white) and SETTINGS, a
settings panel whose tabs, pages and rows all come from one text file, `lantern.conf`. It's one standalone
program: no desktop of its own needed. It started as the menu of Golem's Lantern desktop.

## Install (any Linux)
```
git clone https://github.com/Aaryan-25/lantern-menu
cd lantern-menu
sh install.sh
```
It finds your system (Alpine, Void, Debian, Ubuntu, Fedora, Arch, openSUSE and their relatives), installs the
libraries, builds SDL3 from source when your system doesn't package it, builds Lantern and installs it to
/usr/local. `sh install.sh --help` shows the options: `--here` (build in this folder only), `--no-desktop`,
`--check` (only say what's missing), `--yes`. On any other Linux it builds with what's there and says in plain
words what to install if something is missing.

**Dell Latitude 3180 on Arch:** on a bare Arch install, `arch-dell.sh` does everything: packages, the
desktop, the settings in `configs/arch-dell-latitude-3180.conf`, services, admin approval and starting at
log-in:
```
curl -fsSLO https://raw.githubusercontent.com/Aaryan-25/lantern-menu/main/arch-dell.sh
bash arch-dell.sh
```
While the repository is private, copy the lantern-menu folder to the laptop instead and run
`bash lantern-menu/arch-dell.sh`.

## Build and run by hand (Linux)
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
./lantern-menu --send hide         tell the running one (show, settings ..., hide, reload, quit)
./lantern-menu settings DEVICE / Sound  straight to a page of SETTINGS
./lantern-menu --check             every mistake in lantern.conf, with its line
./lantern-menu --set Volume 40     change a row without opening anything
make install                       to /usr/local (PREFIX=... to change)
```
Bind a key (the Windows key, say) to `lantern-menu` in your desktop's keyboard settings. Turn on
**APPEARANCE → Startup → Start with my computer** and it starts hidden at log-in, so the key opens it at once.
Keys, the mouse (hover, click, right click for back, the wheel) and **B** to turn the paper over
(black ↔ white) all work everywhere. **CONTINUE** lists your open programs on X11 desktops with `wmctrl`.

**Effects** (the yin-yang `flip`, the lamp's `ring`, `gather`, `blow`, `notify TEXT` …) can be set off by
events (an alert, a notification, a row failing), on a timer, by a `watch` (a command whose output changed: the
charger, the network), by any row's command, or from outside with `lantern-menu --send`. There is no picture by default; the one on the right
can be the moon, your own image, or a script: what it prints (a picture's path, or words) is drawn there.

SETTINGS pages can have **sub-pages** (go deeper with →, back with Esc), **sections**, **notes**, **meters** and
**tables**, and any row can have a `details` command whose output shows in the pane on the right.

The first run copies `lantern.conf` to `~/.config/shadow/lantern.conf`. Change that copy: saved changes show
at once. Every line is explained in `info/CONFIGURING/lantern-conf.md`.

**New to this?** Read `info/USING/0-start-here.md` first (it also opens first in GUIDES): what the
pieces are, where every file lives, how to edit the settings file safely, and what to do when something breaks.
A full example for a real laptop is `configs/void-asus.conf`.

## Where things are
```
compositor/         lantern, the desktop (optional; needs wlroots 0.19)
├── main.c          start-up: takes the screen, starts lantern-menu, runs `start`
├── lantern.h       everything the desktop remembers (L), and who offers what
├── windows.c       programs' windows: one at a time, full screen, newest in front
├── menu.c          lantern-menu's window above them: when it shows, who gets the keyboard
├── keys.c          keyboards, and lantern.conf's keys that work from anywhere
├── pointer.c       the mouse and touchpads
├── screens.c       screens
├── control.c       lantern.sock: what lantern-menu asks (list, focus, close, raise, hide)
└── idle.c          the idle screen
src/
├── main.c          start-up, and the loop: keys → tick (update) → render (draw)
├── state.h         everything the program remembers (S), and who offers which functions
├── keys.c          what every key does, on every screen
├── mouse.c         the mouse: screens note their clickable spots, this finds the one under the pointer
├── yinyang.c       B: turn the paper over (shadow ↔ negative), with a fade
├── effects.c       effects (flip, ring, notify ...) and when they happen (events, every, watch)
├── daemon.c        staying in the background; --send; showing and hiding the window
├── admin/lantern-admin.c   the helper for admin rows without a password (its own small program)
├── look.c          the `look` settings → colours, sizes, speeds
├── commands.c      the only place that runs other programs (in threads, with time limits)
├── sound.c         the soft move / choose tones
├── conf.c, conf.h  reads lantern.conf; a broken line becomes a MISTAKES row, never a crash
├── screens/        WHAT to show: each paints a picture in memory
│   ├── menu.c      the menu and SLUMBER
│   ├── panel.c     SETTINGS: what it does (tabs, pages, sub-pages, rows, applying)
│   ├── panel_draw.c  SETTINGS: how it looks (the rows, the pane on the right)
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

## The Lantern desktop (optional)
`lantern` is a small Wayland desktop of its own, made for the menu, like a game console: every program fills the
screen, the newest in front, and the menu floats above them. Run it from a text console (no Xorg, no other desktop):
```
lantern
```
It starts lantern-menu itself and gives it what it can't have elsewhere:
- **keys from anywhere** (`keys` in lantern.conf): a tap of the Windows key opens the menu, Super+I turns the paper
  over, Super+Q closes the program in front, and any key can run a command
- **CONTINUE** for every program, not only X11 ones
- **the idle screen**: the menu comes up after so many minutes with nothing pressed (APPEARANCE → Animations)
- **`start`** commands, run once when it starts

It needs **wlroots 0.19** (Arch `wlroots0.19`, Fedora 42+ `wlroots-devel`, Ubuntu 26.04+ `libwlroots-0.19-dev`;
elsewhere build it from its source with `-Dxwayland=disabled`). `make` builds `lantern` when it finds wlroots
0.19 and skips it when it doesn't. Programs that only speak X11 don't open on it (there's no XWayland).

## Admin rows without a password
Rows marked `admin` run as the system. After `sudo make install`, open **APPEARANCE → Starting**, type your password
once into **Approve admin rows** and press Enter. From then on those rows run without asking. Your password
isn't saved: approving copies the admin rows' commands into `/etc/lantern-menu/admin.conf` (root's) and adds
one sudo rule that lets you run only `lantern-admin`, which runs only those copies. A value from a row is always
put in quoted, so it can't become a command. Change an admin row, and it stops until you approve again.
**Ask for a password again** undoes it all.

## Sand or plain
It picks by itself. When the graphics chip offers OpenGL ES 3.0 (any PC from about 2011, a Pi 4/5), you get
sand: less of it on a small screen (under 600 lines) or on battery, and less again if frames run slow. When
it doesn't (an older Pi, a computer with no graphics driver), it draws **plain**: the same screens and keys,
sharp words, a glowing lamp, no sand. Force plain with `drawing plain` in the look (APPEARANCE → Animations →
Drawing) or `LANTERN_DRAW=plain ./lantern-menu`.

## Where to change what
Every file starts with what it does, and is cut into blocks by lines like
`/* ---------------- the sand on the GPU */`; each function says what it's for above it.

| To change … | Look in |
|---|---|
| what a key does | `src/keys.c` (one part per screen) |
| what a click or the wheel does | `src/mouse.c` |
| how the sand moves, glows, drifts | `src/draw/sand.c` (the shaders at the top) |
| the plain (no sand) look | `src/draw/plain.c` |
| the lamp's movement, the diamond | `src/draw/cursor.c` |
| letters, wrapping, scrolling labels | `src/draw/text.c` |
| the menu's layout, CONTINUE | `src/screens/menu.c` |
| what SETTINGS does (moving, applying, reading rows) | `src/screens/panel.c` |
| how SETTINGS looks (rows, the pane, the breadcrumb) | `src/screens/panel_draw.c` |
| the picture on the right | `src/screens/picture.c` |
| notifications, the red alert | `src/screens/alert.c` |
| effects (flip, ring …), events, watches | `src/effects.c` |
| a new look setting | the `LOOK` table in `src/conf.c`, then `src/look.c` |
| a new line or row kind in lantern.conf | `one_line()` in `src/conf.c` |
| how commands run (time limits, admin) | `src/commands.c` |
| admin rows without a password | `src/admin/lantern-admin.c` |
| background mode, --send | `src/daemon.c` |
| the desktop's keys / windows / idle screen | `compositor/keys.c`, `windows.c`, `idle.c` |

## Fonts
Put any TTF at `fonts/lantern.ttf` (or set `font` in the look) and the menu uses it. Without one it uses
DejaVu Serif Bold.

## Quick checks
`make check SDL_INCLUDE=path/to/SDL/include` compiles every file without linking.
`LANTERN_SHOT=out.ppm LANTERN_SIZE=1280x720 ./lantern-menu` draws for 4 seconds, saves the screen, and quits
(`LANTERN_SHOT_THEN="settings DEVICE / Sound"` adds a second picture).
