# Using lantern-menu

lantern-menu is a game-like menu made of sand, with a settings panel called SETTINGS. Both are drawn from one
text file, `~/.config/shadow/lantern.conf`. The program knows nothing about Wi-Fi or sound: every value comes
from a command, and every change runs one. So anything a command can do can be a row.

## The menu
Big words on the left, the moon on the right. A lamp glows beside the chosen word and a carved diamond marks it.

| Key | Does |
|---|---|
| ↑ ↓ (or W S, K J, Tab) | move |
| Enter, Space or → | choose |
| Esc | back to the main menu; from the main menu, close (or hide, when it runs in the background) |
| B (or I) | turn the paper over: light on black ↔ ink on white |

**CONTINUE** (on X11 desktops with `wmctrl`) lists your open programs: Enter goes to one, Delete closes it.

## The mouse
Move it and the lamp follows. Hover a word or row to choose it, click to do it (a choice is picked and
applied, a slider is set where you click), right click goes back, the wheel moves up and down.

## SETTINGS
Across the top: the tabs. Left: the tab's pages. Right: the page's rows. Bottom: what the chosen row does.

| Key | Does |
|---|---|
| Q / E (or Page Up / Down) | tab before / after |
| ↑ ↓ | move |
| → or Enter (on a page) | go into its rows |
| ← → (on a row) | pick a value. Nothing changes yet |
| **Enter** | **apply** the picked value |
| Esc (or ←) | back: rows → pages → menu |

The picked value is bright; the one in force now is underlined. If a command fails, its error shows at the
bottom in red and the row keeps its value.

## APPEARANCE: the look
Always there. Face (shadow or negative), colours, night light, animations (auto, ultra-light, light, high),
drift, dust, transitions, the lamp, the diamond, the picture on the right, text size, sounds. Changes are saved
in lantern.conf under `look`.

## INFO
This reader. Q E change shelf, ↑↓ choose a guide, → read it, F find a word in every guide, Esc back.
Shelves are the folders inside `info/`; add your own `.md` files and they appear here.
