# Start here

Lantern is a menu and a settings screen that you build yourself from one text file. This guide explains how it
fits together, where everything lives, and how to change it without breaking anything.

## The one idea

Lantern doesn't know what Wi-Fi, volume or a battery is. Every row on the settings screen is a few **commands**,
the same ones you could type in a terminal:

- one command **reads** the value to show ("what's the volume now?"),
- one command **sets** it when you press Enter ("set the volume to 40"),
- optional ones give **help**, **details**, or run on a timer.

So if you can do something in a terminal, you can make it a row. And if a row is wrong, it's almost always the
command in it, which you can test by pasting it into a terminal.

## Installing

From the lantern-menu folder, run `sh install.sh`. It installs what's needed for your Linux, builds Lantern and
puts it in /usr/local. `sh install.sh --check` only tells you what's missing; `--help` lists the rest.

## The three programs

| Program | What it is | Do you need it? |
|---|---|---|
| `lantern-menu` | The menu and the settings screen | Yes: this is Lantern |
| `lantern-admin` | A small helper that runs approved admin rows as the system, without asking for a password every time | Only for rows marked `admin` |
| `lantern` | A whole desktop (a Wayland compositor) that runs lantern-menu and your programs | Optional: lantern-menu also works on any other desktop |

## Where everything lives

| What | Where |
|---|---|
| **Your settings file** (the only file you normally edit) | `~/.config/shadow/lantern.conf` |
| Extra settings files (optional) | `~/.config/shadow/lantern.d/*.conf`, read when the main file says `include` |
| The starter file it was made from | `lantern.conf` in the program's folder (or `/usr/local/share/lantern-menu/`) |
| A full example for a real laptop | `configs/void-asus.conf` |
| These guides | `info/` (each folder is a shelf in GUIDES) |
| Approved admin commands | `/etc/lantern-menu/admin.conf` (only the system can change it) |
| The rule that lets you run them | `/etc/sudoers.d/lantern-menu` |
| Start with the computer (other desktops) | `~/.config/autostart/lantern-menu.desktop` |
| A different settings file, for one run | `LANTERN_CONF=/path/file.conf lantern-menu` |

The first time Lantern runs, it copies the starter file to your settings file. After that it never touches
the starter again, so updating Lantern never overwrites your changes.

## How the settings file is shaped

```
tab SOUND                      a word along the top
  page Output                  a page on the left
    about   Speakers and headphones.
    slider  Volume             a row: its kind, then its name
      read   pactl get-sink-volume @DEFAULT_SINK@ | grep -o '[0-9]*%' | head -1 | tr -d %
      set    pactl set-sink-volume @DEFAULT_SINK@ {value}%
      range  0 150 5
      help   How loud everything is.
```

- The **first word** of each line says what it is. Indentation is only there to make it readable.
- `{value}` is replaced by what you picked. Lantern quotes it safely, so a value with spaces can't break the command.
- A line starting with `#` is a note for you; Lantern ignores it.
- Row kinds: `toggle` (on/off), `slider`, `choice`, `text` (type something), `action` (a button), `show`
  (just a value), `meter` (a bar), `table`, `link` (opens another page), `section` and `note` (headings and text).

Every line kind is in GUIDES → CONFIGURING → "lantern.conf reference".

## Changing it safely

1. **Keep a copy first:** `cp ~/.config/shadow/lantern.conf ~/.config/shadow/lantern.conf.good`
2. **Test the command** in a terminal before putting it in a row. If it doesn't work there, it won't work in Lantern.
3. **Edit and save.** Lantern notices the save and redraws at once, even while it's open.
4. **Check it:** run `lantern-menu --check`. It lists every mistake with its line number. A **PROBLEMS** tab
   also appears in SETTINGS.
5. **Undo** if needed: `cp ~/.config/shadow/lantern.conf.good ~/.config/shadow/lantern.conf`

A mistake never stops Lantern: the broken line is skipped and everything else keeps working. If you're ever
stuck, start from scratch by moving your file away (`mv ~/.config/shadow/lantern.conf ~/old.conf`); the
next run makes a fresh one from the starter.

## Small things to try first

**A row that shows something:**
```
    show    Disk space free
      read   df -h --output=avail / | tail -1
      every  60
```

**A button:**
```
    action  Open a terminal
      run    setsid -f foot
```
(`setsid -f` lets the program keep running: Lantern stops a row's command once it has taken too long.)

**A word in the menu:**
```
menu
  word  BROWSER   run firefox
```

**A keyboard shortcut** (on the Lantern desktop):
```
keys
  bind  Super+b   firefox
```

## Admin rows (changing the system)

Some settings change the whole system: the battery charge limit, services, installing packages. Those rows
have the line `admin`. They run through `lantern-admin`:

1. Install once: `sudo make install`.
2. Open **SETTINGS → APPEARANCE → Startup**, press `?` to see exactly which commands will be approved, then
   type your password in **Approve admin rows** and press Enter. The password is used once and never saved.
3. From then on those rows work without a password.

If you **change** an admin row's command, it stops working until you approve again. That's on purpose: an
approval covers exactly the commands you saw, never a changed one.

**Write admin rows carefully.** After approval, any program running as you could run them with any value. So
an admin command that takes a value must check it first. Look at `configs/void-asus.conf` for the patterns:
allow only listed values (`case "$v" in 60|80|100) ;; *) exit 1;; esac`), and refuse names that start with
`-`, or contain `/` or `..`.

## When something goes wrong

| What you see | Usually means | Do this |
|---|---|---|
| A **PROBLEMS** tab | A line in your file is wrong | Open it; it says which line. Or run `lantern-menu --check` |
| A row says "needs …: sudo xbps-install …" | The tool behind that row isn't installed | Install what it names |
| A row says "not on this model" | Your hardware doesn't have that feature | Nothing; or delete the row |
| A row shows nothing or an old value | Its `read` command failed | Paste the command in a terminal and see what it says |
| Enter does nothing on a row | Its `set` command failed; the message is at the bottom | Test the command in a terminal |
| An admin row says "changed since it was approved" | You edited it | Approve again (APPEARANCE → Startup) |
| An admin row asks for a password | Admin rows aren't approved yet | Approve them, or run `sudo make install` first |
| The menu won't open at all | Usually not your file | Run `lantern-menu` in a terminal and read what it prints |
| Everything is white on black, or the reverse, unexpectedly | B or I was pressed: the flip | Press B again |

## Words you'll see

- **Tab**: a big word along the top of SETTINGS.
- **Page**: an item in the list on the left. A **sub-page** opens from a row on another page.
- **Row**: one line on a page, with a name and a value.
- **Live page**: a page whose rows are made by a command (`rows`), like the list of nearby networks.
- **Look**: how Lantern itself looks; changed in APPEARANCE, stored under `look`.
- **Admin row**: a row that changes the system, through lantern-admin.
- **Watch**: a command Lantern runs on a timer; when its output changes, something happens (a notice, an effect).
- **Effect**: something the screen does: `flip`, `ring`, `gather`, `blow`, `notify TEXT`, `alert TEXT`.

## Where to go next

- GUIDES → USING → "Using lantern-menu": every key.
- GUIDES → CONFIGURING → "lantern.conf reference": every line a file can have.
- `configs/void-asus.conf`: a complete, commented settings file for a real laptop.
- `README.md`: building, installing, and which source file does what.
