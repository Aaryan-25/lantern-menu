#!/bin/sh
# install.sh: get what Lantern needs, build it, and install it, on any Linux.
#
#   sh install.sh               everything: the libraries, the build, and /usr/local (asks before using sudo)
#   sh install.sh --here        build in this folder only; nothing is installed system-wide (no admin rows then)
#   sh install.sh --no-desktop  skip `lantern`, the desktop (the menu works on any desktop without it)
#   sh install.sh --check       only say what's there and what's missing
#   sh install.sh --yes         don't ask before installing
#   PREFIX=/opt/lantern sh install.sh    install somewhere else (default /usr/local)
#
# How it copes with any system:
#   1. a system it knows (Alpine, Void, Debian, Ubuntu, Mint, Fedora, Arch, openSUSE ...): it installs the packages.
#      A package name that's wrong on your version is skipped, not fatal.
#   2. then it checks what is really there (pkg-config). Missing SDL3: it downloads SDL3's source and builds it.
#   3. anything still missing: it stops and says, in plain words, what to install.
# Written for plain sh (Alpine and others have no bash).

set -eu

# ------------------------------------------------------------------ options
MODE=install; DESKTOP=try; YES=no
PREFIX=${PREFIX:-/usr/local}
SDL_TAG=release-3.2.24                     # the SDL3 release Lantern is built and tested with
for a in "$@"; do
    case "$a" in
        --here) MODE=here ;;
        --no-desktop) DESKTOP=no ;;
        --check) MODE=check ;;
        -y|--yes) YES=yes ;;
        -h|--help) sed -n '2,16p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "install.sh: I don't know '$a' (try --help)" >&2; exit 2 ;;
    esac
done

# ------------------------------------------------------------------ small helpers
step() { printf '\n\033[1m== %s\033[0m\n' "$*"; }
say()  { printf '   %s\n' "$*"; }
die()  { printf '\n\033[1minstall.sh: %s\033[0m\n' "$*" >&2; exit 1; }
have_cmd() { command -v "$1" >/dev/null 2>&1; }
have_pc()  { have_cmd pkg-config && pkg-config --exists "$1" 2>/dev/null; }

HERE=$(cd "$(dirname "$0")" && pwd)
cd "$HERE"
[ -f src/main.c ] && [ -f Makefile ] || die "run me from the lantern-menu folder (the one with src/ and Makefile)."

# run as the system: as root already, or through sudo or doas
as_root() {
    if [ "$(id -u)" = 0 ]; then "$@"
    elif have_cmd sudo; then sudo "$@"
    elif have_cmd doas; then doas "$@"
    else die "this needs the system's permission, but there's no sudo or doas. Run me as root, or install sudo."; fi
}

# libraries we build ourselves land here, and pkg-config should look in the usual /usr/local places too
if [ "$MODE" = here ]; then DEPS="$HERE/.deps"; else DEPS="$PREFIX"; fi
for d in "$HERE/.deps/lib/pkgconfig" "$DEPS/lib/pkgconfig" "$DEPS/lib64/pkgconfig" "$DEPS/share/pkgconfig" \
         /usr/local/lib/pkgconfig /usr/local/lib64/pkgconfig /usr/local/share/pkgconfig /usr/local/lib/*-linux-*/pkgconfig; do
    [ -d "$d" ] && PKG_CONFIG_PATH="$d${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
done
export PKG_CONFIG_PATH="${PKG_CONFIG_PATH:-}"

# some systems have only pkgconf: give it the name the Makefile uses
if ! have_cmd pkg-config && have_cmd pkgconf; then
    mkdir -p "$HERE/.deps/bin"; ln -sf "$(command -v pkgconf)" "$HERE/.deps/bin/pkg-config"; PATH="$HERE/.deps/bin:$PATH"
fi

# ------------------------------------------------------------------ which system is this
ID=unknown; ID_LIKE=""; NAME="this system"
if [ -r /etc/os-release ]; then . /etc/os-release; NAME=${PRETTY_NAME:-${NAME:-$ID}}; fi
PM=none
for w in $ID $ID_LIKE; do
    case "$w" in
        alpine|postmarketos) PM=apk ;;
        void) PM=xbps ;;
        debian|ubuntu|linuxmint|pop|elementary|raspbian|kali|zorin|neon) PM=apt ;;
        fedora|rhel|centos|rocky|almalinux|nobara) PM=dnf ;;
        arch|manjaro|endeavouros|garuda|artix|cachyos) PM=pacman ;;
        opensuse*|suse|sles) PM=zypper ;;
        gentoo|funtoo) PM=emerge ;;
        nixos) PM=nix ;;
    esac
    [ "$PM" != none ] && break
done
if [ "$PM" = none ]; then                  # unknown name: go by which package tool exists
    for p in apk:apk xbps-install:xbps apt-get:apt dnf:dnf pacman:pacman zypper:zypper emerge:emerge; do
        have_cmd "${p%%:*}" && { PM=${p#*:}; break; }
    done
fi

# ------------------------------------------------------------------ package names, per package tool
#   BASE: compiler, make, pkg-config, git, cmake     MENU: SDL3 and OpenGL ES headers, a font
#   SDLB: what building SDL3 from source needs (so it can open windows on X11 and Wayland)
#   DESK: the desktop: wlroots 0.19 and friends
case "$PM" in
  apk)    BASE="build-base pkgconf git cmake linux-headers"
          MENU="sdl3-dev mesa-dev font-dejavu"
          SDLB="libx11-dev libxext-dev wayland-dev wayland-protocols libxkbcommon-dev mesa-dev"
          DESK="wlroots0.19-dev wlroots-dev wayland-dev wayland-protocols libxkbcommon-dev libinput-dev pixman-dev" ;;
  xbps)   BASE="base-devel pkg-config git cmake"
          MENU="SDL3-devel MesaLib-devel dejavu-fonts-ttf"
          SDLB="libX11-devel libXext-devel wayland-devel wayland-protocols libxkbcommon-devel MesaLib-devel"
          DESK="wlroots0.19-devel wayland-devel wayland-protocols libxkbcommon-devel libinput-devel pixman-devel" ;;
  apt)    BASE="build-essential pkg-config git cmake"
          MENU="libsdl3-dev libgles-dev libegl-dev fonts-dejavu-core"
          SDLB="libx11-dev libxext-dev libwayland-dev wayland-protocols libxkbcommon-dev libegl-dev libgles-dev"
          DESK="libwlroots-0.19-dev libwayland-dev libwayland-bin wayland-protocols libxkbcommon-dev libinput-dev libpixman-1-dev" ;;
  dnf)    BASE="gcc make pkgconf-pkg-config git cmake"
          MENU="SDL3-devel mesa-libGLES-devel mesa-libEGL-devel dejavu-serif-fonts dejavu-sans-fonts"
          SDLB="libX11-devel libXext-devel wayland-devel wayland-protocols-devel libxkbcommon-devel mesa-libEGL-devel"
          DESK="wlroots0.19-devel wlroots-devel wayland-devel wayland-protocols-devel libxkbcommon-devel libinput-devel pixman-devel" ;;
  pacman) BASE="base-devel pkgconf git cmake"
          MENU="sdl3 mesa ttf-dejavu"
          SDLB="libx11 libxext wayland wayland-protocols libxkbcommon mesa"
          DESK="wlroots0.19 wayland wayland-protocols libxkbcommon libinput pixman" ;;
  zypper) BASE="gcc make pkgconf git cmake"
          MENU="SDL3-devel Mesa-libGLESv2-devel Mesa-libGLESv3-devel Mesa-libEGL-devel dejavu-fonts"
          SDLB="libX11-devel libXext-devel wayland-devel wayland-protocols-devel libxkbcommon-devel Mesa-libEGL-devel"
          DESK="wlroots-devel wayland-devel wayland-protocols-devel libxkbcommon-devel libinput-devel pixman-devel" ;;
  *)      BASE=""; MENU=""; SDLB=""; DESK="" ;;
esac

# install a list; if the whole list fails (one wrong name), try each name alone and skip the ones that fail
APT_UPDATED=no
pm_install() {
    case "$PM" in
        apk)    as_root apk add --no-cache "$@" ;;
        xbps)   as_root xbps-install -Sy "$@" ;;
        apt)    [ "$APT_UPDATED" = yes ] || { as_root apt-get update -qq || true; APT_UPDATED=yes; }
                as_root env DEBIAN_FRONTEND=noninteractive apt-get install -y -qq "$@" ;;
        dnf)    as_root dnf install -y "$@" ;;
        pacman) as_root pacman -S --needed --noconfirm "$@" ;;
        zypper) as_root zypper --non-interactive install "$@" ;;
        *)      return 1 ;;
    esac
}
install_list() {
    [ -n "$*" ] || return 0
    pm_install "$@" >/tmp/lantern-install.log 2>&1 && return 0
    for p in "$@"; do
        if pm_install "$p" >>/tmp/lantern-install.log 2>&1; then :; else say "(skipped $p: not in your system's packages)"; fi
    done
}

# ------------------------------------------------------------------ what's there now
report() {
    for t in "cc:a C compiler" "make:make" "pkg-config:pkg-config"; do
        if have_cmd "${t%%:*}"; then say "yes  ${t#*:}"; else say "NO   ${t#*:}"; fi
    done
    if have_pc sdl3; then say "yes  SDL3 $(pkg-config --modversion sdl3)"; else say "NO   SDL3"; fi
    if have_pc glesv2; then say "yes  OpenGL ES headers"; else say "NO   OpenGL ES headers (glesv2)"; fi
    if have_pc wlroots-0.19; then say "yes  wlroots 0.19 (for the desktop)"; else say "no   wlroots 0.19 (only the desktop needs it)"; fi
}

step "Lantern on $NAME"
case "$PM" in
    none|emerge|nix) say "I don't install packages on this system myself; I'll build with what's here." ;;
    *) say "Package tool: $PM" ;;
esac
report
[ "$MODE" = check ] && exit 0

# ------------------------------------------------------------------ 1. install the packages
if [ -n "$BASE$MENU" ]; then
    step "Installing what Lantern needs"
    say "Packages: $BASE $MENU"
    [ "$DESKTOP" = try ] && say "For the desktop (skipped if unavailable): $DESK"
    if [ "$YES" = no ] && [ -t 0 ]; then
        printf '   Install them now? This uses sudo. [Y/n] '; read -r ans || ans=y
        case "$ans" in n*|N*) say "Not installing; I'll try with what's already here." ; BASE=""; MENU=""; DESK="" ;; esac
    fi
    install_list $BASE
    install_list $MENU
    [ "$DESKTOP" = try ] && install_list $DESK
elif [ "$PM" = emerge ]; then
    say "Gentoo: emerge media-libs/libsdl3 media-libs/mesa dev-util/cmake dev-vcs/git, then run me again."
elif [ "$PM" = nix ]; then
    say "NixOS: run me inside   nix-shell -p gcc gnumake pkg-config cmake git sdl3 libGL mesa"
fi

have_cmd cc || have_cmd gcc || have_cmd clang || die "no C compiler. Install gcc (or clang) and make with your system's package tool, then run me again."
have_cmd cc || { have_cmd gcc && export CC=gcc || export CC=clang; }
have_cmd make || die "no make. Install make with your system's package tool, then run me again."
if ! have_cmd pkg-config && have_cmd pkgconf; then
    mkdir -p "$HERE/.deps/bin"; ln -sf "$(command -v pkgconf)" "$HERE/.deps/bin/pkg-config"; PATH="$HERE/.deps/bin:$PATH"
fi
have_cmd pkg-config || die "no pkg-config. Install pkgconf (or pkg-config), then run me again."

# ------------------------------------------------------------------ 2. SDL3: from the system, or built here
LDFLAGS_EXTRA=""
case "$(pkg-config --variable=libdir sdl3 2>/dev/null)" in "$HERE"/.deps/*) LDFLAGS_EXTRA="-Wl,-rpath,$HERE/.deps/lib" ;; esac
if ! have_pc sdl3; then
    step "SDL3 isn't packaged here: building it from source ($SDL_TAG)"
    have_cmd git || die "building SDL3 needs git. Install git, then run me again."
    have_cmd cmake || die "building SDL3 needs cmake. Install cmake, then run me again."
    [ -n "$SDLB" ] && install_list $SDLB
    if ! have_pc x11 && ! have_pc wayland-client; then
        say "Warning: neither X11 nor Wayland headers found, so SDL3 may not be able to open a window."
    fi
    mkdir -p .deps/src
    [ -d .deps/src/SDL ] || git -c advice.detachedHead=false clone -q --depth 1 --branch "$SDL_TAG" https://github.com/libsdl-org/SDL.git .deps/src/SDL \
        || die "couldn't download SDL3 from github.com. Check the internet connection, then run me again."
    cmake -S .deps/src/SDL -B .deps/src/SDL/build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$DEPS" \
          -DCMAKE_INSTALL_LIBDIR=lib -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF >/tmp/lantern-sdl.log 2>&1 \
        || die "SDL3 setup failed; the details are in /tmp/lantern-sdl.log"
    cmake --build .deps/src/SDL/build -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)" >>/tmp/lantern-sdl.log 2>&1 \
        || die "SDL3 build failed; the details are in /tmp/lantern-sdl.log"
    if [ "$MODE" = here ]; then cmake --install .deps/src/SDL/build >>/tmp/lantern-sdl.log 2>&1
    else as_root cmake --install .deps/src/SDL/build >>/tmp/lantern-sdl.log 2>&1; fi
    PKG_CONFIG_PATH="$DEPS/lib/pkgconfig:$PKG_CONFIG_PATH"; export PKG_CONFIG_PATH
    have_pc sdl3 || die "SDL3 was built but pkg-config can't find it (look in $DEPS/lib/pkgconfig)."
    LDFLAGS_EXTRA="-Wl,-rpath,$DEPS/lib"     # so lantern-menu finds this SDL3 when it runs
    say "SDL3 $(pkg-config --modversion sdl3) built into $DEPS"
fi

have_pc glesv2 || die "no OpenGL ES headers (glesv2). Install your system's Mesa development package
   (Debian/Ubuntu: libgles-dev, Fedora: mesa-libGLES-devel, Alpine: mesa-dev, Void: MesaLib-devel, Arch: mesa),
   then run me again."

# ------------------------------------------------------------------ 3. build
step "Building"
[ "$DESKTOP" = no ] && say "Skipping the desktop (--no-desktop)."
JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
make clean >/dev/null 2>&1 || true
NODESK=""; [ "$DESKTOP" = no ] && NODESK="HAVE_WLR="
make -j"$JOBS" all $NODESK LDFLAGS="${LDFLAGS:-} $LDFLAGS_EXTRA" >/tmp/lantern-build.log 2>&1 \
    || { tail -20 /tmp/lantern-build.log; die "the build failed; the whole log is in /tmp/lantern-build.log"; }
say "built: $(ls lantern-menu lantern-admin lantern 2>/dev/null | tr '\n' ' ')"
[ "$DESKTOP" = try ] && [ ! -f lantern ] && say "(the desktop wasn't built: wlroots 0.19 isn't available here. The menu works without it.)"
LANTERN_CONF="$HERE/lantern.conf" ./lantern-menu --check >/dev/null 2>&1 || die "lantern-menu was built but won't start; run ./lantern-menu to see why."

# a font: Lantern needs one TTF
font=no
for f in fonts/lantern.ttf /usr/share/fonts/TTF/DejaVu*.ttf /usr/share/fonts/truetype/dejavu/DejaVu*.ttf \
         /usr/share/fonts/dejavu/DejaVu*.ttf /usr/share/fonts/dejavu-*-fonts/DejaVu*.ttf /usr/share/fonts/truetype/DejaVu*.ttf \
         /usr/share/fonts/noto/NotoSans-Regular.ttf; do [ -f "$f" ] && { font=yes; break; }; done
[ "$font" = yes ] || say "Note: no font found. Put any .ttf file at fonts/lantern.ttf (or install DejaVu fonts)."

# ------------------------------------------------------------------ 4. install
if [ "$MODE" = install ]; then
    step "Installing into $PREFIX"
    as_root make install $NODESK PREFIX="$PREFIX" LDFLAGS="${LDFLAGS:-} $LDFLAGS_EXTRA" >/tmp/lantern-build.log 2>&1 \
        || die "installing failed; see /tmp/lantern-build.log"
    have_cmd ldconfig && as_root ldconfig 2>/dev/null || true
    RUN="lantern-menu"
else
    RUN="$HERE/lantern-menu"
fi

# ------------------------------------------------------------------ done
step "Done"
say "Start the menu:            $RUN"
say "Settings straight away:    $RUN settings"
say "Check your settings file:  $RUN --check"
[ -f lantern ] && say "The Lantern desktop:       from a text console, run:  dbus-run-session lantern"
[ "$MODE" = install ] && say "Admin rows: open Settings → APPEARANCE → Startup and approve them once."
[ "$MODE" = here ] && say "(--here: nothing was installed system-wide, so admin rows will ask for a password.)"
say "New to Lantern? Open GUIDES → Start here."

exit 0
