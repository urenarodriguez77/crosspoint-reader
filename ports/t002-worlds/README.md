# Worlds for the Terminal 002

The Moss world builder as its own firmware for the Terminal 002 writer deck:
an Elecrow CrowPanel 5.79" (ESP32-S3), a Bluetooth keyboard, a side wheel and
a MAX17048 battery gauge. It reads the same `/moss/worlds` folder as the X4
version, so a card can move between the two.

**Flashing this replaces the firmware that is on the deck now.** Save a
copy first, and write it back the same way to undo:

```bash
esptool.py --chip esp32s3 read_flash 0x0 0x800000 deck-backup.bin
esptool.py --chip esp32s3 write_flash 0x0 deck-backup.bin
```

Not yet tested on the device.

## Build and flash

```bash
git submodule update --init freeink-sdk
cd ports/t002-worlds
pio run
esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 .pio/build/t002/firmware.factory.bin
```

If the picture is upside down, turn on `-DT002_FLIP=1` in `platformio.ini`.
The pins are in `src/Board.h`. `include/BoardConfig.h` stands in for the SDK file
of the same name, so build this again after an SDK update.

## Keyboard

At the first start the deck looks for keyboards and shows a list. Put the
keyboard in pairing mode and choose it. Typing in the serial monitor
(115200 baud) also works.

| Where | Keys |
| --- | --- |
| Everywhere | Arrows, Enter, Esc |
| Worlds | N new, R rename or trash |
| In a world | N new page, M map, Q question. On a page's name also R rename, X trash, L links |
| Page | Type to write. `[[` picks a page to link. Ctrl+G opens the link under the cursor, Ctrl+L adds a link, Ctrl+Q question, Ctrl+S save |
| Map | 0 places, 1-9 brushes, Tab next brush, Enter pen down or up, U undo, G new land |

Pages save 4 seconds after you stop typing.

## Buttons

| Control | What it does |
| --- | --- |
| Knob or wheel | Move; push to choose |
| MENU | Menu for the selected item; hold 1 second to look for keyboards |
| EXIT | Back; hold 3 seconds to forget all keyboards |

The deck sleeps after 15 minutes. Press the knob, MENU or EXIT to wake it.

## Checks without the device

`test/world_core` (from the repository root) runs the world files and this app on
a computer. `host/screens.sh <folder>` (from this folder) draws the screens as image files.
