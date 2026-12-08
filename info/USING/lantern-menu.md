# Using lantern-menu

lantern-menu is a game-like menu made of sand, with a settings screen called SETTINGS. Both are drawn from one
text file, `~/.config/shadow/lantern.conf`. The program knows nothing about Wi-Fi or sound: every value comes
from a command, and every change runs one. So anything a command can do can be a row.

New here? Read "Start here" first: it explains the pieces and how to change things safely.

## The menu
Big words, black and white. With no picture (the default) they sit in the middle; with a picture or a script's
picture, they move to the left and the picture shows on the right. A soft lamp glows beside the chosen word.

| Key | Does |
|---|---|
| ↑ ↓ (or W S, K J, Tab) | move |
| Enter, Space or → | choose |
| Esc | back to the main menu; from the main menu, close (or hide, when it runs in the background) |
| B (or I) | turn the paper over: light on black ↔ ink on white |

**CONTINUE** lists your open programs (on the Lantern desktop, or on X11 desktops with `wmctrl`): Enter goes
to one, Delete closes it. It only shows when something is open.

**POWER** has SLEEP, RESTART, SHUT DOWN and LOG OUT.

## The mouse
Move it and the lamp follows. Hover a word or row to choose it, click to do it (a choice is picked and
applied, a slider is set where you click), right click goes back, the wheel moves up and down.

## SETTINGS
Across the top: the tabs (the chosen one is underlined). Left: the tab's pages. Middle: the page's rows, each
with its value. Bottom: messages, like an error or "Press Enter again to …".

| Key | Does |
|---|---|
| Q / E (or Page Up / Down) | tab before / after |
| ↑ ↓ | move |
| → or Enter (on a page) | go into its rows |
| ← → (on a row) | pick a value. Nothing changes yet |
| **Enter** | **apply** the picked value (or open the page a row leads to) |
| Esc (or ←) | back: sub-page → rows → pages → menu |
| **?** or F1 | show or hide the keys and the help pane |

The picked value is bright; the one in force now is underlined. If a command fails, its message shows at the
bottom and the row keeps its value. Rows that restart, shut down or remove something ask you to press Enter a
second time. A small `›` after a chosen row means Enter opens another page.

**The help pane** (press `?`): the chosen row's name, what it does, its whole value, and extra details (a
network's addresses, how long the battery will last). On a narrow screen the help shows at the bottom instead.

If something in your settings file is wrong, a **PROBLEMS** tab appears at the end and says what and where.

## APPEARANCE: the look
Always there, after your own tabs. Theme (light on black, or the flip), colours, night light, animations
(auto, ultra-light, light, high), drift, dust, transitions, the lamp, the diamond mark, the picture, text size,
sounds, keyboard layout, and **Startup** (start with the computer, approve admin rows). Changes are saved in
lantern.conf under `look`.

## GUIDES
This reader. Q E change shelf, ↑↓ choose a guide, → read it, F find a word in every guide, Esc back, ? shows these keys.
Shelves are the folders inside `info/`; add your own `.md` files and they appear here.
