# Moss on the Terminal 002

Moss as the whole firmware of the Terminal 002 writer deck: an Elecrow
CrowPanel 5.79" (ESP32-S3, 792 x 272), a Bluetooth keyboard such as a Corne, a
side wheel and a MAX17048 battery gauge. It is the same Moss as on the X4: the
same screens, compiled from the same files, and the same `/moss` folder, so a
card can move between the two. The X4 Pro draws Today and the focus timer in its
own bold look; the deck keeps the plain one. The reader itself is not included.

```
src/activities/planner/   the Moss screens      <- shared with the X4
lib/WorldCore/            worlds and maps       <- shared with the X4
ports/t002-moss/src/      only the deck:
  Board.h                   pins
  DeckDisplay.cpp           the screen
  DeckInput.cpp             knob, wheel, MENU, EXIT, sleep and wake
  DeckPower.cpp             battery and card wiring
  DeckActivityManager.cpp   which screens exist; Moss is home
  DeckMenuActivity.cpp      the MENU screen
  main.cpp                  start-up and the main loop
```

Not yet tested on the device.

## Build and flash

**Flashing replaces the firmware that is on the deck now.** Save a copy first,
and write it back the same way to undo:

```bash
esptool.py --chip esp32s3 read_flash 0x0 0x800000 deck-backup.bin
esptool.py --chip esp32s3 write_flash 0x0 deck-backup.bin
```

From the repository root:

```bash
git submodule update --init freeink-sdk
pio run -e t002-moss
esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 .pio/build/t002-moss/firmware.factory.bin
```

## First start

1. Put in a FAT32 or exFAT card.
2. Put the keyboard in pairing mode. With no keyboard paired, the deck opens
   **Bluetooth Page Turner**; choose **Scan for Remotes**, then the keyboard, with the knob.
   A keyboard that wants a code gets one on the screen.
3. Press EXIT for the deck's own menu. Set the **Time zone**, and choose **Turn
   the picture over** if it is upside down. The clock itself is set by the first
   [Google sync](../../docs/moss-planner.md#step-5-google-drive-sync) (Ctrl+S,
   needs Wi-Fi and the setup in that guide), and is lost when the battery is.
   Until then routines are not cleared each day.
4. Press EXIT again for Today.

## Controls

| Control | What it does |
| --- | --- |
| Knob or wheel | Move; push to choose |
| EXIT | Back |
| MENU | Sleep now, keyboard, time zone, turn the picture over; hold 1 second to sleep |
| Keyboard | As in the Moss guide: [typing and lists](../../docs/moss-planner.md#bluetooth-keyboard), [worlds and maps](../../docs/moss-planner.md#step-12-worlds) |

When the keyboard is off for half a minute, the deck stops looking for it. Turn the knob to
look again.

Deck settings are kept apart from the X4's, in `/.crosspoint/settings-t002.json`.

The deck sleeps after 15 minutes, but not on an open page or a running timer
(as on the X4). The knob, MENU or EXIT wakes it, on Today.
