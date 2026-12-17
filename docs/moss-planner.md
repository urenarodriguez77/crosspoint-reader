# Moss planner (fork feature)

Moss is a simple task planner for the Xteink X4 Pro, added in this fork.
It is not part of upstream CrossPoint.

## Step 1: today's task list

Open **Home → Moss planner** (first item on the Home menu with the
default Lyra or Classic theme; not shown with the Cover Grid theme yet).

| Action | Touch | Buttons |
| --- | --- | --- |
| Check / uncheck a task | Tap the task | Up/Down, then Select |
| Add a task | Tap **+ Add task** | Select **+ Add task** |
| Edit a task | Long-press the task | (touch only for now) |
| Delete a task | Swipe the task sideways, tap Delete | (touch only for now) |
| Leave | — | Back |

The header shows progress, for example `Moss  2/5 done`.

## Bluetooth keyboard

Pair the keyboard once in **Settings → Bluetooth Page Turner** and keep
it turned on (it is the same radio). The radio then stays up on Home,
in Moss and on the typing screen, so the keyboard stays linked.

| On the task list | Key |
| --- | --- |
| Start a new task | Just start typing |
| Move | Up / Down arrows |
| Check / uncheck | Enter or Space |

| On the typing screen | Key |
| --- | --- |
| Type | Letters, numbers, symbols |
| Save | Enter |
| Cancel | Esc |
| Delete | Backspace / Delete |
| Move cursor | Left / Right / Home / End |

After the device wakes, the keyboard may take a few seconds to
reconnect. Keys pressed before that are not seen.

## Writing (distraction-free)

The last row of the task list, **Writing**, opens your pages (or press
Tab on the keyboard). Pick **+ New page** or an existing page.

Moss turns the screen sideways (landscape) while it is open and back to
portrait when you leave. To turn it the other way round, set the reader's
orientation to "landscape clockwise" in Settings.

The line with the cursor sits on a black rule in the middle of the
screen. The sentence you are in is black; the sentences before and after
it are gray. A sentence turns gray when you type the first letter of the
next one. At the bottom you see the word count and "saved".

Basic Markdown is shown as you type. The marks stay on the page:

| You type | You see |
| --- | --- |
| `# Title` | Large bold heading |
| `## Section` | Bold heading |
| `**bold**` | **bold** |
| `*italic*` or `_italic_` | *italic* |
| `- item` or `1. item` | List item; wrapped lines line up after the marker |
| `> quote` | Italic quote |

| Key | What it does |
| --- | --- |
| Letters, numbers, symbols | Type |
| Enter | New paragraph (also saves) |
| Backspace / Delete | Delete before / after the cursor |
| Arrow keys | Move the cursor; the line you move to comes to the middle |
| Home / End | Start / end of the paragraph |
| Page Up / Page Down | Move six lines |
| Tab | Four spaces |
| Esc or the Back button | Save and leave |

Pages also save 15 seconds after you stop typing. They are plain
Markdown files in `/moss/writing/` (`page-001.md`, `page-002.md`, ...),
so you can open them on a computer. The list shows each page's first
line as its title. Up to 99 pages, 64 KB each.

## Where tasks are stored

Tasks are saved on the SD card in `/moss/tasks.txt` after every change.
It is plain text, so you can also edit it on a computer (or with
File Transfer in the browser):

```
[ ] Take meds
[x] Reply to Sam
[ ] 20 min tidy
```

Lines starting with `- ` or with no box are read as open tasks. Up to 64
tasks, 120 characters each.

## Build and flash

```bash
pio run -e x4pro-gh_release
# firmware: .pio/build/x4pro-gh_release/firmware.bin
```

Flash with the web installer at https://crosspointreader.com/#flash-tools
(select Xteink X4Pro, then "Custom .bin"), or over USB:

```bash
esptool.py --chip esp32s3 --port /dev/ttyACM0 --baud 921600 write_flash 0x10000 firmware.bin
```

To go back, flash an official CrossPoint release the same way.
