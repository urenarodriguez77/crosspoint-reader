# Moss planner (fork feature)

Moss is a simple task planner for the Xteink X4 Pro, added in this fork.
It is not part of upstream CrossPoint.

## Step 1: today's task list

Open **Home → Moss planner** (first item on the Home menu with the
Lyra, Classic or Moss theme; not shown with the Cover Grid theme yet).

| Action | Touch | Buttons |
| --- | --- | --- |
| Check / uncheck a task | Tap the task | Up/Down, then Select |
| Add a task | Tap **+ Add task** | Select **+ Add task** |
| Edit a task | Long-press the task | Right arrow on a keyboard |
| Delete a task | Swipe the task sideways, tap Delete | Right arrow on a keyboard |
| Leave | — | Back |

The header shows progress: `1 OF 5` on the X4 Pro, `Today  2/5 done` on the
Terminal 002.

## The Moss theme

On the X4 Pro, choose **Settings > Display > UI Theme > Moss** to give the whole
reader the Slab look: a black title band, tall League Gothic lists, square
corners and a black selected row. The home screen shows the open book in a black
slab with its progress, then the menu. It shows no cover.

- The keyboard, small text under list items, most status and message screens
  (such as Wi-Fi, File Transfer and updates), and the book pages keep their
  usual letters.
- The UI Font setting changes only the text that is not in League Gothic.
- Titles in a script League Gothic lacks, such as Cyrillic or Greek, use the
  usual UI font.
- Today and the focus timer have the Slab look with every theme.
- Boards without touch or PSRAM do not offer this theme.

## Step 4: Today and Top 3

Moss opens on **Today**, held sideways. On the X4 Pro it uses the Slab look:

- The black slab on the left shows **Now**, your first open task (Top 3 first).
  Tap **Done** to check it off, and the next open task takes its place. Hold the
  slab for the task menu; a plain tap or a swipe on it does nothing.
- The right side lists the other tasks: up to three **Top 3** tasks (numbered 1
  to 3), a thick line, then the rest and **+ Add task**. Below it are the icons,
  then one row of boxes for XP to the next level and one for today's routines.

The Terminal 002 keeps the plain look: the whole list on the left and a panel of
icons and numbers on the right.

| Do this | What happens |
| --- | --- |
| Tap a task | Check it off (tap again to undo) |
| Hold a task | Menu: Add to Top 3 / Move to Later, Edit, Delete |
| Swipe a task sideways | Delete it |
| Keyboard 1, 2 or 3 | Put the selected task in that Top 3 slot |
| Keyboard 0 | Move the selected task back to Later |
| Keyboard Delete | Delete the selected task |

When the Top 3 is full, "Add to Top 3" replaces task 3. In `tasks.txt` a
Top 3 task ends with ` #top1`, ` #top2` or ` #top3`.

### Today icons

The "Number shown" columns are for the plain look.

| Icon | Button | Icon | Number shown |
| --- | --- | --- | --- |
| Pen | Writing | Star | Top 3 done / Top 3 |
| Brain | Brain dump | List | Later tasks open |
| Timer | Focus | Lightning | Focus level; the bar under it is XP to the next level |
| Checklist | Routines | Checklist | Routine steps done today / all steps |
| Heart | Energy & mood | | |
| Trophy | Wins | | |
| Arrows | Google sync | | |
| Globe | Worlds | | |

Icons are Lucide icons (`MossIcons.h`, made with the SDK's `gen_icons.py`).

## Step 5: Google Drive sync

**Google sync** on the Today screen keeps `tasks.txt`, `inbox.txt` and your
writing pages the same in Moss and in a **Moss sync** folder in your Google
Drive (two way since step 7, see below).

You set it up once (about 10 minutes; full steps are in the Drive doc
"Moss – Google backup setup"):

1. In Google Cloud, make a project, enable the Drive API, add yourself as
   a test user of the sign-in screen, and create an OAuth client of type
   **TVs and Limited Input devices**. ("Publish app" is often grayed out
   for personal apps; in Testing, Google ends the sign-in after 7 days and
   Moss asks you to sign in again.)
2. Put `/moss/google.json` on the SD card:
   `{"client_id": "...", "client_secret": "..."}`
3. In Moss: **Google sync** > **Sign in to Google**, then type the code
   it shows at the web address on your phone.
4. **Sync now**. Only changed files are sent or fetched.

Moss asks only for access to files it creates (`drive.file`). The sign-in
token and Drive ids live in `/moss/.sync/`; `google.json` is never uploaded.
The connection checks Google's certificate (Google Trust Services roots),
so the clock is set from the internet first.

## Step 6: Brain dump

Get thoughts out of your head fast, then sort them later. Thoughts are saved
one per line in `/moss/inbox.txt` (Google sync includes it).

- Tap **Brain dump** on the Today screen to open the inbox.
- With the keyboard, press **Ctrl+D** on the Today screen to start typing
  thoughts at once.
- On the typing screen, press Enter after each thought. The last few show above
  in gray. Esc saves what you typed and leaves.
- Without a keyboard, **+ Add thoughts** opens the on-screen keyboard, one
  thought at a time.

| In the inbox | What happens |
| --- | --- |
| Tap a thought (or Enter) | Menu: Add to tasks, Add to Top 3, Edit, Delete |
| Ctrl+T | Add the selected thought to your tasks |
| Ctrl+P | Add the selected thought to your Top 3 |
| Delete / Backspace | Delete the selected thought |
| Any other key | Start typing new thoughts |
| Esc or Back | Back to Today |

Adding to Top 3 when it is full replaces task 3 (it moves to Later).

## Step 7: Two-way sync

**Sync now** sends what changed on Moss and gets what changed in Drive.
Change the files in the **Moss sync** folder with any plain-text editor
(on a computer, or a phone app that edits files in Google Drive), then sync.

| What happened since the last sync | What Sync now does |
| --- | --- |
| Changed on one side only | Copies it to the other side |
| Tasks or inbox changed on both sides | Merges them task by task: new tasks from both sides stay, a task checked off on one side and pinned to Top 3 on the other keeps both changes |
| A writing page changed on both sides | Keeps Moss's page, and saves Drive's version as a new page |
| Deleted on Moss | Moves Drive's copy to the Drive trash (restore it there for 30 days) |
| A page deleted in Drive | Deletes it on Moss, unless you changed it on Moss |
| Tasks or inbox deleted in Drive | Uploads them again |

Limits:

- Google only lets Moss see files Moss made (`drive.file`). A new file you
  make in Drive is not picked up; edit the files Moss made instead.
- Do not convert a file to a Google Doc; Moss skips Google Docs.
- Sync runs when you choose Sync now, not on its own.

## Step 8: Focus timer and XP

Tap **Focus** on the Today screen (or press **Ctrl+F**). The task you had
selected is filled in; tap **Focus on** to change it. Then pick 15, 25, 45 or
60 minutes, or **Other time** (1 to 180).

- The screen shows the minutes left in big numbers, and one box for each minute
  that fills when it is done (a progress bar on the Terminal 002). It
  updates once a minute, and the device stays awake until the block ends.
- To stop early, press Back or tap the screen twice. The minutes you did still
  count.
- At the end you see the XP you earned and your level.

| XP rule | |
| --- | --- |
| Each focused minute | 1 XP |
| Finishing the whole block | +5 XP |
| Level 1 to 2 | 60 XP |
| Each next level | 30 XP more than the last (90, 120, 150...) |

Blocks are saved in `/moss/focus-log.csv` (time, minutes, planned, finished,
task). XP is worked out from this file, and Google sync merges it line by line.

## Step 9: Routines

Tap **Routines** on the Today screen (or press **Ctrl+R**). Moss starts you
with a sample Morning and Evening routine; change them to fit you.

- Tap a routine to see its steps, then tap a step to check it off. The
  selection moves to the next unchecked step.
- Checks start fresh every day, using the clock and the time zone set in
  Settings. If the clock was never set, sync once with Google to set it.
- **+ Add step** or just type on the keyboard to add a step. Hold a step to
  edit, move or delete it. Hold a routine to rename or delete it.
- **Uncheck all** clears today's checks for that routine.
- Today shows "Routines: x of y today".

Routines are saved in `/moss/routines.txt` (a `# Name` line, then one step
per line), which you can also edit in Drive. Each check is a line in
`/moss/routine-log.txt` (date, routine, step), kept for about 40 days for
streaks later. Google sync merges the log line by line.

## Step 10: Energy and mood

Tap the heart on the Today screen (or press **Ctrl+E**).

- Tap one of five batteries for energy (drained to charged) and one of five
  faces for mood (awful to great). Tap a picked one again to clear it. You
  can save just one of the two.
- **Save check-in** (or Enter) saves it with the time. Check in as often as
  you like.
- Recent check-ins are listed under the buttons. On the right, a chart shows
  the last 7 days: a black bar for average energy and a gray bar for average
  mood, with today's letter in bold.

Check-ins are saved in `/moss/mood-log.txt` (time, energy, mood; the newest
1000 are kept). Google sync merges it line by line.

## Step 11: Wins

Tap the trophy on the Today screen (or press **Ctrl+W**).

- The top row shows wins today, wins this week and your streak (days in a row
  with at least one win; today without a win yet does not break it).
- **+ Add a win** (or just start typing) adds your own.
- Moss adds wins for you when you check off a task ("Done: ..."), finish a
  whole focus block ("Focused 25 min: ..."), or check the last step of a
  routine ("Finished Morning routine"). Unchecking a task the same day takes
  its win back.
- Wins are listed newest first under Today, Yesterday and older dates. Tap or
  hold a win to edit or delete it.

Wins are saved in `/moss/wins.txt` (date, text; the newest 1000 are kept).
Google sync merges it line by line.

## Step 12: Worlds

Tap the globe on the Today screen (or press **Ctrl+B**) to build a world.

```
Worlds > one world > Places, People, Factions, Creatures, Items, Lore, Events > page
                   > Map
                   > Ask me a question
```

- **New world:** name it, then pick **Fantasy** or **Science fiction**. That
  sets the names Moss offers, some of its questions and the first map: land or
  a city. Change it from the world's menu; pages and maps stay as they are.
- **New page:** open a kind, tap **+ New**. Moss offers a name; keep it, or
  delete it and type your own. With a keyboard you can also just start typing
  in the list.
- **Tap a page** for its menu: open it, get a question about it, add a line,
  see its links, show a place on the map, rename it or move it to the trash.
- **Links:** write `[[Ada Vance]]` in any page. **Links** shows both the pages
  it points to and the pages that point to it. Links to pages that do not
  exist yet are not listed. Renaming a page updates the links to it.
- **Events** are in time order when the page has a line such as
  `When: 312` near its top.
- **Hold a world** to rename it, change its kind of world or move it to the trash.

On the map, pick a brush at the bottom and paint with your finger. With
**Places** selected, tap the land to put a place there, or tap a pin to open,
move or remove it. **Undo** takes back the last stroke. **New** makes new land,
or a new city with the city brushes, and keeps your pins.

There are two sets of brushes. The button with two arrows switches between
them, and one map can use both.

| Set | Brushes |
| --- | --- |
| Land | Sea, Plains, Forest, Hills, Peaks, Desert, Swamp, River, Road |
| City | Water, Homes, Tower, Domes, Works, Park, Port, Street, Rail |

| Key | What it does |
| --- | --- |
| Arrows, Enter, Esc | Move, choose, go back |
| Tab (on a page's name) | Open the page |
| Right or Delete (on a world's name) | Its menu |
| M / Q (in a world) | Map / ask me a question |
| 0 / 1 to 9 (on the map) | Places / pick a brush |
| Tab (on the map) | Land or city brushes |
| U / G (on the map) | Undo / new land or city |

Without a keyboard, swipe up or down to scroll an open page.

Worlds are Markdown files on the SD card, for example
`/moss/worlds/The Saltmarch/People/Ada Vance.md`. Trash goes to
`/moss/worlds/.trash`; to restore a page, move it back into its folder on a
computer. A place must then be put on the map again. Worlds
are not part of Google Drive sync. The Terminal 002 deck
(`ports/t002-moss`) runs the same Moss and reads the same card.

## Bluetooth keyboard

Pair the keyboard once in **Settings → Bluetooth Page Turner** and keep
it turned on (it is the same radio). The radio then stays up on Home,
in Moss and on the typing screen, so the keyboard stays linked.

| On the task list | Key |
| --- | --- |
| Start a new task | Just start typing (0 to 3 are Top 3 keys) |
| Move | Up / Down arrows |
| Check / uncheck | Enter or Space |
| Task menu (Top 3, edit, delete) | Right arrow |
| Brain dump | Ctrl+D |
| Focus | Ctrl+F |
| Routines | Ctrl+R |
| Energy & mood | Ctrl+E |
| Wins | Ctrl+W |
| Worlds | Ctrl+B |
| Sync | Ctrl+S |

The arrows, Enter and Esc also work in every menu that pops up. In Routines,
the Right arrow opens the menu of a routine or step. In Energy & mood, type
two numbers from 1 to 5 (energy, then mood) and Enter, or use the arrows.

When the Bluetooth keyboard is connected, every typing screen hides the
on-screen keyboard and shows only your text (Enter saves, Esc cancels; on the
device, Select saves and Back cancels). Without a keyboard the on-screen one
comes back. In landscape the text sits above the on-screen keyboard under a
small title, so you can see what you type.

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

The pen icon on Today opens your pages (or press Tab on the keyboard). Pick **+ New page** or an existing page.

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

Without a keyboard, swipe up or down to scroll.

If a page cannot be saved, the bottom line says NOT SAVED. Put the SD card back
and Moss saves the page at the next try, within about 15 seconds. When you leave,
the page stays open and Moss asks what to do; choose **Try again**. The
device does not go to sleep while text is not saved.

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
