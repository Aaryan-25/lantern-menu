# lantern.conf reference

`~/.config/shadow/lantern.conf` is the whole program: the menu's words, the look, and SETTINGS's tabs, pages and rows.
Save it and lantern-menu redraws itself at once, wherever you are in it. `lantern-menu --check` lists every mistake with its line. A mistake never stops it: the rest still works, and a
**PROBLEMS** tab shows what's wrong. New to the file? Read `USING/0-start-here.md` first.

## The shape
```
look                        the look (APPEARANCE writes here too)
  face   shadow
menu                        the menu's words and what each does
  word   SETTINGS  panel
include  lantern.d/*.conf      more files, read as if they were written here
tab DEVICE                   a big word along the top
  page Sound                a page inside it
    about  Volume and mute.
    choice Volume           a row: its kind, then its name
      read    pamixer --get-volume
      set     pamixer --set-volume {value}
      choices 0 25 50 75 100
      marks   · __ ____ ______ ________
      help    How loud everything is.
```
- The **first word** of each line says what it is. Indentation is only for reading.
- `#` starts a note when it stands alone: `# like this`. `#1c1c1c`, `a#b` and quoted `"#"` are not notes.
- Tabs and pages appear in the order written. The same tab name in two places (or two files) is one tab.
- **APPEARANCE** (the look) is always added after the file's own tabs (a file tab named APPEARANCE gets the look pages after its own), then **PROBLEMS** when something in the file is wrong.

## Rows
| Kind | Shows | ←→ | Enter | Needs |
|---|---|---|---|---|
| `action` | its name | | runs `run` | `run` |
| `toggle` | on · off | pick | applies (with nothing picked, flips) | `set` (`read` to show the state) |
| `choice` | every choice in a line | pick | applies | `set`, `choices` |
| `slider` | a bar and the number | step by `range`'s step | applies | `set`, `range` |
| `text` | the value | | type in place, Enter keeps, Esc cancels | `set` |
| `show` | the value | | reads it again | `read` |
| `link` | › | | opens another page | `to` |
| `section` | a heading over the rows after it | | (you can't stand on it) | |
| `note` | a paragraph (its words, or what `read` prints) | | (you can't stand on it) | |
| `meter` | a bar, how full between `range`'s ends, and the number | | reads it again | `read` |
| `table` | its name, then `read`'s lines in columns (split at `|` or tabs) | | (you can't stand on it) | `read` |

## Row lines
| Line | Meaning |
|---|---|
| `read COMMAND` | prints the value now. Run when the page opens and after every change |
| `set COMMAND` | changes it. `{value}` becomes the picked value, safely quoted |
| `run COMMAND` | what an action does |
| `help TEXT` | shown at the bottom while the row is chosen |
| `choices A B C` | a choice's (or toggle's) values. Quotes keep words together: `choices "very low" low` |
| `marks A B C` | draw these instead of the choices, one for one: `marks _ __ ___` |
| `style bars` | draw a choice as growing bars ▮ ▮▮ ▮▮▮ (no marks needed) |
| `range LOW HIGH [STEP]` | a slider's ends and step (step 1 if left out) |
| `every SECONDS` | read again every so often (battery, memory) |
| `admin` | runs with `sudo -n` (or `doas -n`), so it works only where no password is asked |
| `secret` | a text row whose typing shows as dots. Its value reaches the command only as `$FATE_VALUE`, never in the command line |
| `to TAB / PAGE` | where a link goes |
| `details COMMAND` | more about the row: what it prints shows in the pane on the right while the row is chosen, read again every 5 seconds |

**How values are read.** A toggle counts `on`, `yes`, `true`, `1`, `enabled` as on. A slider takes the first
number in the output. A choice matches a choice by name (ignoring case), or the nearest number if all choices
are numbers. A show row shows the whole output on one line.

**What a command gets.** Commands run with `sh -c`, so pipes, `&&` and scripts work. The picked value is in
`{value}` and also in `$FATE_VALUE`. A command's last line of output is shown when it succeeds; when it fails,
its error is shown in red. A read may take 8 seconds, a change 60, then it's stopped.

## Look
Under `look`, one line per setting: `face`, `drawing` (auto, plain), `animations`, `drift`, `dust`, `transitions`, `transition_speed`,
`lamp`, `lamp_size`, `lamp_glow`, `lamp_speed`, `ring`, `shine`, `diamond`, `picture`, `idle`, `waking`,
`night_light`, `sounds`, `sound_volume`, `red_alert`, `smoothness`, `font`, `font_size`, and the colours
`void`, `shade`, `mist`, `text`, `pale` (`#rrggbb`). The APPEARANCE tab lists every choice. `transitions` is everywhere, tabs or off. `picture` is `none` (the default: the words move to the middle), `moon`, the path of
a PNG or JPEG, or `run COMMAND`: a script, run each time the menu opens (and every `picture_every` seconds),
that prints a picture's path, or any lines of words, which are drawn as the picture.

## The menu
```
menu                         the main menu
  word  SETTINGS      panel      open SETTINGS (or: panel DEVICE / Sound)
  word  GUIDES    info       the guide reader (or: info /some/folder)
  word  POWER     menu POWER
menu POWER                   another menu, opened by `menu POWER`
  word  SLEEP     run loginctl suspend
  word  "LOG OUT" logout
  word  BACK      back
```
A word's action: `continue` (your open programs; shown only when there are some), `panel`, `info`,
`menu NAME`, `back`, `quit`, `logout`, or `run COMMAND` (the menu closes and the command runs). Quote words with spaces: `word "SWITCH OFF" run systemctl poweroff`.

## Corners
```
corner
  top-right  every 30  date +%H:%M
```
`top-left`, `top-right`, `bottom-left`, `bottom-right`: a command's first line, shown in that corner of the menu.
None are set by default.

## Examples
A whole page for a script of yours:
```
tab MINE
  page Backups
    about   My backup script.
    show    Last backup
      read   cat ~/.last-backup
    action  Back up now
      run    ~/scripts/backup.sh
      help   Copies ~/notes to the USB drive called BACKUP.
    choice  Keep
      read   cat ~/.backups-keep 2>/dev/null || echo 7
      set    echo {value} > ~/.backups-keep
      choices 3 7 14 30
```
A row that opens another page: `link Battery settings` + `to DEVICE / Battery`.

## Effects and events
An effect is a word (or several, split by `;`): `flip` (turn the paper over), `ring` (a ring rolls out of the
lamp), `gather` (the words gather out of sand), `blow` (they blow away and come back), `notify TEXT` (a note at
the top), `alert TEXT`, `run COMMAND`, and the screen words `show`, `hide`, `fate ...`, `slumber`, `info`.
```
events
  on     alert    flip                      when an alert comes
  on     failed   ring                      events: alert, notify, show, hide, start, applied, failed
  every  4        ring                      over and over
  watch  5  cat /sys/class/power_supply/AC/online  then  notify Charger {output}; ring
```
A `watch` runs its command every so many seconds and does its effects when what it prints changes (`{output}`
is what it printed). From anywhere: `lantern-menu --send "notify Done; ring"`, so a row can do one too:
```
    toggle  Focus mode
      read   cat ~/.focus 2>/dev/null || echo off
      set    echo {value} > ~/.focus; "$LANTERN_SELF" --send flip
```

## Sub-pages
```
tab DEVICE
  page Wi-Fi
    toggle  Wi-Fi
      ...
  page Wi-Fi / Networks nearby
    table   Networks
      read   nmcli -t -f SSID,SIGNAL device wifi list | tr ':' '|'
```
`page PARENT / NAME` is a page inside another: it isn't in the list on the left; its parent gets a row with
its name (a › shows when it's chosen) that opens it (unless the parent already has a `link` to it). A line above the rows shows where
you are (DEVICE › Wi-Fi › Networks nearby), and Esc (or ←) goes back up to the parent.

## The pane on the right
Hidden until you press `?` (or F1); a small `?` at the bottom right says it's there. Then, on a wide screen, the chosen row's name, its `help`, its whole value (when it's too long for the row) and what
its `details` command prints show on the right. On a narrow screen the help shows at the bottom instead.

## Splitting it up
`include ~/.config/shadow/lantern.d/*.conf` reads every file there, in name order, as if written in place. A tab
can live in its own file and be shared like a mod.

## More row lines

| Line | On | What it does |
| --- | --- | --- |
| `confirm` | row or live page | Enter asks "Press Enter again to …" first (restart, remove, delete) |
| `timeout N` | row | stop the command after N seconds (1 to 7200; default 30, 120 for admin) |
| `admin` | row or live page | `set`/`run` (or the page's `do`) run as the system through lantern-admin |
| `admin all` | row | `read` and `details` run as the system too |
| `logout` | menu word | leave: ends the Lantern desktop, or quits the menu elsewhere |

In the look, `keyboard_layout us,in` sets the Lantern desktop's keyboard layouts (Alt+Shift switches when
there are two or more). The desktop also lets night-light programs such as wlsunset change the screen's colours.

An admin command that takes a value must check it before using it: once approved, any program running as you
could call it with any value. See `configs/void-asus.conf` for the patterns (a `case` list of allowed values,
names without `-` at the start, `/` or `..`).

An admin command runs with an empty environment, apart from `PATH`, `$FATE_VALUE` (the value) and
`$LANTERN_USER`: who asked (set by sudo, so it can be trusted). Use it for rows about the person, like
changing their own password; check it isn't empty or `root` first.
