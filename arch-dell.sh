#!/bin/bash
# arch-dell.sh: from a bare Arch Linux install to the full Lantern desktop on a Dell Latitude 3180.
#
# On the freshly installed Arch, logged in as root (or with sudo), connected to the internet:
#
#   curl -fsSL https://raw.githubusercontent.com/Aaryan-25/lantern-menu/main/arch-dell.sh | bash
#
# (Or from a copy of the lantern-menu folder, on a USB stick:  bash lantern-menu/arch-dell.sh  It uses that copy.)
#
# What it does, in order (it asks before starting, and once more before approving admin rows):
#   1. checks: Arch, internet, which user Lantern is for (it can create one, with sudo rights)
#   2. installs the packages: graphics, sound (PipeWire), Wi-Fi and Bluetooth (NetworkManager, bluez), power
#      (power-profiles-daemon, thermald), firmware updates (fwupd), and the tools the settings use
#   3. wlroots 0.19 for the desktop: Arch's package, or built from source if Arch no longer has that version
#   4. builds and installs Lantern (lantern-menu, lantern-admin, lantern) from github.com/Aaryan-25/lantern-menu
#   5. puts the Dell config in place as the user's settings (any old one is kept as a .bak)
#   6. turns on the services: NetworkManager, bluetooth, thermald, power profiles, time sync, weekly SSD trim
#   7. approves the admin rows, so Settings can change the system without asking for a password every time
#   8. starts Lantern by itself after logging in on the first screen (tty1)
# Everything it does is written to /var/log/lantern-install.log. Run it again any time: it skips what's done.
#
# Options:  --yes (don't ask)   --user NAME (who Lantern is for)   --no-autostart   --no-approve

set -uo pipefail

REPO=https://github.com/Aaryan-25/lantern-menu.git
CONF_NAME=arch-dell-latitude-3180.conf
LOG=/var/log/lantern-install.log
YES=no; TARGET=""; AUTOSTART=yes; APPROVE=yes
while [ $# -gt 0 ]; do
    case "$1" in
        --yes|-y) YES=yes ;;
        --user) TARGET=${2:-}; shift ;;
        --no-autostart) AUTOSTART=no ;;
        --no-approve) APPROVE=no ;;
        -h|--help) sed -n '2,25p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "arch-dell.sh: I don't know '$1' (try --help)"; exit 2 ;;
    esac
    shift
done

# ------------------------------------------------------------------ helpers
bold() { printf '\033[1m%s\033[0m\n' "$*"; }
step() { printf '\n'; bold "== $*"; echo "== $*" >> "$LOG"; }
say()  { printf '   %s\n' "$*"; }
die()  { printf '\n'; bold "arch-dell.sh: $*"; echo "FAILED: $*" >> "$LOG"; exit 1; }
# the keyboard: stdin, or /dev/tty when the script itself comes through a pipe (curl ... | bash)
if [ -t 0 ]; then TTY=/dev/stdin; elif { : < /dev/tty; } 2>/dev/null; then TTY=/dev/tty; else TTY=""; fi
ask()  {                                  # ask "question" -> 0 for yes; --yes or no keyboard answers yes
    [ "$YES" = yes ] && return 0
    [ -n "$TTY" ] || return 0
    local a; printf '   %s [Y/n] ' "$1"; read -r a < "$TTY" || a=y
    case "$a" in n*|N*) return 1 ;; *) return 0 ;; esac
}
logged() { "$@" >> "$LOG" 2>&1; }          # run, output to the log only

# become root (sudo once), keeping the options
if [ "$(id -u)" != 0 ]; then
    command -v sudo >/dev/null || die "run me as root (log in as root, or: su -c 'bash arch-dell.sh')."
    [ -z "$TARGET" ] && TARGET=$(id -un)
    self=$0
    if [ ! -f "$self" ]; then                # came through a pipe: sudo needs a file to run
        self=$(mktemp /tmp/arch-dell.XXXXXX.sh)
        curl -fsSL https://raw.githubusercontent.com/Aaryan-25/lantern-menu/main/arch-dell.sh -o "$self" || die "couldn't download myself again; save me as a file and run: bash arch-dell.sh"
    fi
    exec sudo bash "$self" --user "$TARGET" $([ "$YES" = yes ] && echo --yes) $([ "$AUTOSTART" = no ] && echo --no-autostart) $([ "$APPROVE" = no ] && echo --no-approve)
fi
: > "$LOG" 2>/dev/null || LOG=/tmp/lantern-install.log
echo "lantern arch-dell.sh, $(date)" >> "$LOG"

# ------------------------------------------------------------------ 1. checks
step "Checking this computer"
[ -f /etc/arch-release ] && command -v pacman >/dev/null || die "this script is for Arch Linux (for other systems, use install.sh)."
say "Arch Linux: yes"
product="$(cat /sys/class/dmi/id/sys_vendor 2>/dev/null) $(cat /sys/class/dmi/id/product_name 2>/dev/null)"
say "Computer: $product"
case "$product" in *"Latitude 3180"*) ;; *) say "(this config is made for a Dell Latitude 3180; on another laptop most of it still works, and rows for missing hardware say so)" ;; esac
curl -fsS --max-time 15 -o /dev/null https://archlinux.org || die "no internet. Connect first:
      Wi-Fi:  iwctl   then   station wlan0 connect \"NETWORK NAME\"
      cable:  plug it in (and run: dhcpcd, if no address comes)
   then run me again."
say "Internet: yes"

# who Lantern is for: --user, the one who ran sudo, the only normal user, or a new one
if [ -z "$TARGET" ] && [ -n "${SUDO_USER:-}" ] && [ "$SUDO_USER" != root ]; then TARGET=$SUDO_USER; fi
if [ -z "$TARGET" ]; then
    users=$(awk -F: '$3 >= 1000 && $3 < 60000 && $7 !~ /nologin|false/ {print $1}' /etc/passwd)
    if [ "$(echo "$users" | grep -c .)" = 1 ]; then TARGET=$users
    elif [ -n "$users" ]; then
        say "People on this computer: $(echo $users)"
        [ -n "$TTY" ] || die "more than one user here: run me with --user NAME."
        printf '   Who is Lantern for? '; read -r TARGET < "$TTY"
    fi
fi
if [ -z "$TARGET" ] || ! id "$TARGET" >/dev/null 2>&1; then
    [ -z "$TARGET" ] && { say "There's no user yet (only root). Lantern needs one."; [ -n "$TTY" ] || die "run me with --user NAME."; printf '   A name for the new user (small letters, like aaryan): '; read -r TARGET < "$TTY"; }
    echo "$TARGET" | grep -qE '^[a-z_][a-z0-9_-]{0,30}$' || die "'$TARGET' can't be a user name: small letters, numbers, - and _."
    useradd -m -G wheel -s /bin/bash "$TARGET" || die "couldn't create the user $TARGET."
    say "Created $TARGET. Now choose their password:"
    until passwd "$TARGET" < "${TTY:-/dev/stdin}"; do say "Try again."; done
fi
HOMEDIR=$(getent passwd "$TARGET" | cut -d: -f6)
[ -d "$HOMEDIR" ] || die "$TARGET has no home folder ($HOMEDIR)."
say "Lantern is for: $TARGET ($HOMEDIR)"
as_user() { runuser -u "$TARGET" -- env HOME="$HOMEDIR" "$@"; }

echo
say "This will install about 90 packages (around 1 GB of downloads), build Lantern, and set it up for $TARGET."
ask "Go ahead?" || { say "Nothing changed."; exit 0; }

# ------------------------------------------------------------------ 2. packages
PKGS=(
  # building
  base-devel git cmake meson ninja pkgconf
  # graphics (Intel HD 500), screen, fonts
  mesa intel-media-driver libva-utils sdl3 ttf-dejavu
  # the desktop's parts
  wayland wayland-protocols libinput libxkbcommon pixman seatd libdrm hwdata libdisplay-info libliftoff
  # sound: PipeWire (ALC256), with pactl
  pipewire pipewire-pulse pipewire-alsa wireplumber libpulse alsa-utils sof-firmware
  # network: Wi-Fi and Bluetooth (Intel AC 7265)
  networkmanager linux-firmware bluez bluez-utils ufw
  # power, heat, firmware
  power-profiles-daemon thermald fwupd acpid intel-ucode lm_sensors
  # what the settings use
  brightnessctl wlsunset swayidle grim slurp foot pciutils usbutils smartmontools udisks2 pacman-contrib reflector
  zram-generator v4l-utils psmisc sudo polkit xdg-utils
)
step "Installing packages (this takes a while)"
logged pacman -Sy --noconfirm archlinux-keyring || say "(couldn't refresh the keyring; carrying on)"
if ! logged pacman -S --needed --noconfirm "${PKGS[@]}"; then
    say "One package didn't install as a group; trying them one by one."
    for p in "${PKGS[@]}"; do logged pacman -S --needed --noconfirm "$p" || say "(skipped $p: not in Arch's packages right now)"; done
fi
for must in git sdl3 mesa pipewire networkmanager sudo; do pacman -Q "$must" >/dev/null 2>&1 || die "$must didn't install (see $LOG)."; done
say "Packages: done"

# ------------------------------------------------------------------ 3. wlroots 0.19
step "wlroots 0.19 (what the Lantern desktop is built on)"
export PKG_CONFIG_PATH=/usr/local/lib/pkgconfig:/usr/local/share/pkgconfig
if pkg-config --exists wlroots-0.19; then
    say "Already there."
elif logged pacman -S --needed --noconfirm wlroots0.19 && pkg-config --exists wlroots-0.19; then
    say "Installed Arch's wlroots0.19."
else
    say "Arch doesn't have wlroots 0.19 now: building it from source (a few minutes)."
    src=/usr/local/src/wlroots-0.19
    [ -d "$src" ] || logged git clone --depth 1 --branch 0.19.2 https://gitlab.freedesktop.org/wlroots/wlroots.git "$src" \
        || die "couldn't download wlroots 0.19 (see $LOG)."
    logged meson setup "$src/build" "$src" --prefix=/usr/local --buildtype=release -Dexamples=false \
        -Dxwayland=disabled -Dbackends=drm,libinput -Drenderers=gles2 || die "wlroots setup failed (see $LOG)."
    logged ninja -C "$src/build" || die "wlroots build failed (see $LOG)."
    logged ninja -C "$src/build" install || die "wlroots install failed (see $LOG)."
    echo /usr/local/lib > /etc/ld.so.conf.d/lantern-local.conf; ldconfig
    pkg-config --exists wlroots-0.19 || die "wlroots 0.19 was built but can't be found."
    say "Built and installed wlroots 0.19.2 in /usr/local."
fi

# ------------------------------------------------------------------ 4. Lantern
step "Building Lantern"
SRC=$HOMEDIR/lantern-menu
HERE=""; [ -f "$0" ] && HERE=$(cd "$(dirname "$0")" 2>/dev/null && pwd)
if [ -n "$HERE" ] && [ -f "$HERE/src/main.c" ] && [ "$HERE" != "$SRC" ]; then          # run from a copy (a USB stick): use it
    say "Using the copy of Lantern next to this script ($HERE)."
    rm -rf "$SRC.new"; cp -r "$HERE" "$SRC.new" && rm -rf "$SRC" && mv "$SRC.new" "$SRC" && chown -R "$TARGET": "$SRC" \
        || die "couldn't copy Lantern to $SRC."
elif [ -d "$SRC/.git" ]; then as_user git -C "$SRC" pull -q --ff-only >> "$LOG" 2>&1 || say "(couldn't update $SRC; using it as it is)"
elif [ -f "$SRC/src/main.c" ]; then say "Using $SRC."
else as_user git clone -q "$REPO" "$SRC" >> "$LOG" 2>&1 || die "couldn't download Lantern from GitHub. The repository is private:
   either make it public on github.com, or copy the whole lantern-menu folder to this laptop (a USB stick)
   and run:  bash lantern-menu/arch-dell.sh"; fi
as_user make -C "$SRC" clean >> "$LOG" 2>&1
as_user env PKG_CONFIG_PATH="$PKG_CONFIG_PATH" make -C "$SRC" -j"$(nproc)" >> "$LOG" 2>&1 || { tail -15 "$LOG"; die "Lantern didn't build (see $LOG)."; }
[ -x "$SRC/lantern" ] || die "the Lantern desktop didn't build (see $LOG)."
logged make -C "$SRC" install PREFIX=/usr/local || die "installing Lantern failed (see $LOG)."
say "Installed lantern-menu, lantern-admin and lantern in /usr/local/bin."

# ------------------------------------------------------------------ 5. the settings
step "Your settings"
CONF=$HOMEDIR/.config/shadow/lantern.conf
as_user mkdir -p "$HOMEDIR/.config/shadow/state"
if [ -f "$CONF" ] && ! cmp -s "$CONF" "$SRC/configs/$CONF_NAME"; then
    as_user cp "$CONF" "$CONF.bak.$(date +%Y%m%d-%H%M%S)"; say "Your old settings are kept next to it as a .bak file."
fi
as_user cp "$SRC/configs/$CONF_NAME" "$CONF"
as_user env LANTERN_CONF="$CONF" /usr/local/bin/lantern-menu --check >> "$LOG" 2>&1 || say "(the settings file has a problem; Lantern will show a PROBLEMS tab)"
say "Settings: $CONF"

# ------------------------------------------------------------------ 6. services, groups, sound
step "Turning on services"
# NetworkManager takes over the network: iwd, systemd-networkd and dhcpcd would fight it. They stop at the next start.
for s in iwd systemd-networkd dhcpcd; do systemctl is-enabled "$s" >/dev/null 2>&1 && { logged systemctl disable "$s"; say "$s: off from the next start (NetworkManager does its job)"; }; done
for s in NetworkManager bluetooth thermald power-profiles-daemon systemd-timesyncd fstrim.timer acpid; do
    if logged systemctl enable "$s"; then say "$s: on"; else say "($s: couldn't turn on)"; fi
done
logged systemctl start bluetooth thermald power-profiles-daemon systemd-timesyncd || true
logged systemctl --global enable pipewire.socket pipewire-pulse.socket wireplumber.service || true
for g in wheel video input audio; do getent group "$g" >/dev/null && logged usermod -aG "$g" "$TARGET"; done
say "$TARGET is in: wheel (sudo), video (brightness), input, audio"
# sudo for the wheel group (Arch ships it off)
if ! grep -qsE '^\s*%wheel\s+ALL=\(ALL(:ALL)?\)\s+ALL' /etc/sudoers /etc/sudoers.d/* 2>/dev/null; then
    echo '%wheel ALL=(ALL:ALL) ALL' > /etc/sudoers.d/10-wheel; chmod 440 /etc/sudoers.d/10-wheel
    visudo -cq || { rm -f /etc/sudoers.d/10-wheel; say "(couldn't turn on sudo for wheel)"; }
    say "sudo: on for the wheel group"
fi
# Intel microcode: picked up by GRUB here; systemd-boot needs one line (said below)
if [ -f /boot/grub/grub.cfg ] && command -v grub-mkconfig >/dev/null; then logged grub-mkconfig -o /boot/grub/grub.cfg && say "GRUB: updated (Intel microcode)"; fi

# ------------------------------------------------------------------ 7. admin rows
step "Admin rows"
if [ "$APPROVE" = yes ]; then
    n=$(as_user env LANTERN_CONF="$CONF" /usr/local/bin/lantern-admin --pending "$CONF" 2>/dev/null | grep -c .)
    say "The settings have $n commands that change the system (charging, services, updates, lid, firewall ...)."
    say "Approving them lets Settings run exactly those commands without a password. Changing one cancels its approval."
    say "Read them first with:  lantern-admin --pending $CONF"
    if ask "Approve them now?"; then
        /usr/local/bin/lantern-admin --approve "$CONF" "$TARGET" >> "$LOG" 2>&1 && say "Approved." || say "(approving failed; do it later in Settings → APPEARANCE → Startup)"
    else say "Skipped: approve later in Settings → APPEARANCE → Startup."; fi
else say "Skipped (--no-approve)."; fi

# ------------------------------------------------------------------ 8. start by itself
step "Starting Lantern"
if [ "$AUTOSTART" = yes ]; then
    p=$HOMEDIR/.bash_profile
    as_user touch "$p"
    sed -i '/lantern-autostart/d' "$p"
    echo '[ -z "$WAYLAND_DISPLAY" ] && [ "$(tty)" = /dev/tty1 ] && exec lantern  # lantern-autostart' >> "$p"
    chown "$TARGET": "$p"
    say "After logging in as $TARGET on the first screen, Lantern starts by itself."
    say "(Turn it off in Settings → APPEARANCE → Startup.)"
else say "Start it yourself: log in as $TARGET and run:  lantern"; fi

# ------------------------------------------------------------------ done
step "Done"
say "Restart now:  reboot"
say "Then log in as $TARGET. Lantern starts; press the Windows key for the menu."
say "Wi-Fi: Settings → NETWORK → Wi-Fi → Networks nearby (networks saved in iwd before don't carry over)."
say "Keys: Super = menu, Super+S = settings, Super+Enter = terminal, Super+Q = close a window, Print = screenshot."
say "New to Lantern? Open GUIDES → Start here."
if [ ! -f /boot/grub/grub.cfg ] && [ -d /boot/loader/entries ]; then
    say "systemd-boot: to load Intel microcode, add this line above the initrd line in /boot/loader/entries/*.conf:"
    say "   initrd /intel-ucode.img"
fi
say "Everything this script did: $LOG"
exit 0
