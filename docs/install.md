# Installing

Filmback lives on the memory card. Canon's firmware stays in the camera, untouched, and does
what it always did. On the EOS R, Filmback is a module of
[Magic Lantern](https://github.com/rizmarino/magiclantern-eosr), which starts beside Canon's
firmware. The zip has both.

Two things are needed for the camera to start anything from a card:

- **a start-up switch in the camera,** which you turn on once. Canon built it in; it is off when
  a camera leaves the shop. A script of two lines, in Canon's own scripting language, turns it on,
  and another one off again.
- **a mark on the card,** two words in its first sector that say "you may start from me".

Without the mark, a card is an ordinary card and the camera an ordinary EOS R.
[What can go wrong, and what then](safety.md) has the details.

## What you need

- A Canon EOS R. Not an RP, an R5 or an R6: Magic Lantern is made for each model.
- **Firmware 1.8.0, build 7.3.9.** Canon published two different ones that both call themselves
  1.8.0. Step 1 finds out which one you have.
- An SD card and a card reader. **For steps 1 and 2 it has to be 32 GB or smaller.** After that
  any size works, as long as the camera has formatted it.
- A full battery, and a Mac or Linux. [On Windows](#on-windows) it takes a few more steps.

If Magic Lantern already starts on your R, the switch is on: go to step 3.

Download the zip from the [newest release](https://github.com/au12/Filmback-EOSR/releases) and unzip it. Then open a terminal in the unzipped folder. In the commands
below, `/Volumes/EOS_DIGITAL` is where a Mac shows the card. If yours has another name in the
Finder, use that one.

## 1. Which firmware is it?

Look at *Firmware* in the yellow tabs of the camera's menu. If it says less than 1.8.0, it has to
be updated first, see below. If it says 1.8.0:

1. Format the card in the camera. That erases everything on it.
2. Card into the computer:

   ```sh
   sh prepare-card.sh check /Volumes/EOS_DIGITAL
   ```
3. Card into the camera. Switch on, press PLAY, then SET. Wait a few seconds and switch off. The
   screen may show nothing.
4. Card into the computer again:

   ```sh
   sh prepare-card.sh read /Volumes/EOS_DIGITAL
   ```

It says which build you have. With 7.3.9, go on.

**If it is another one,** get
[build 7.3.9 from Canon](https://gdlp01.c-wss.com/gds/8/0400006288/01/eosr-v180-win.zip). It says
"win", but the firmware file in it is the same for everybody. The `/01/` in the address matters:
`/02/` is 7.4.0. Format the card, copy `EOSR0180.FIR` to it, not into a folder, and start the update
from *Firmware* in the camera's menu. The camera takes the older 1.8.0 over the newer one like any
update. From a version below 1.8.0 there is no way back, says Canon.

## 2. Turn the camera's start-up switch on, once

This is the only step that changes something in the camera, and it is Canon's own command that
does it.

1. The same card, or another one of 32 GB or less that the camera has formatted:

   ```sh
   sh prepare-card.sh on /Volumes/EOS_DIGITAL
   ```
2. Card into the camera. Switch on, press PLAY, then SET, **once**. Wait a few seconds and switch
   off.

If the camera freezes, take the battery out and put it back. If in step 3 Magic Lantern doesn't
start, do this step again.

## 3. Put Filmback on a card

Format the card in the camera, any size. Then:

```sh
sh prepare-card.sh /Volumes/EOS_DIGITAL
```

The script copies the files, compares them, marks the card and ejects it. The mark needs your
password, because the first sectors of a card can't be reached otherwise. It looks at them first,
changes only the bytes of the mark, and reads them back.

The card now holds:

```
autoexec.bin                 Magic Lantern
ML/                          its files, with ML/modules/filmback.mo
FILMBACK/FILMS.PAK           the films, made ready
FILMBACK/FILMS/              their recipes
FILMBACK/SAMPLE.NEG          a photo for the shelf, until there is one of yours
FILMBACK/VERSION.TXT         which Filmback this is, for programs on a computer or a phone
```

Filmback adds files of its own there: your rolls, small copies of your photos so that pages open quickly,
and its log.

**To try Magic Lantern by itself first,** `sh prepare-card.sh ml /Volumes/EOS_DIGITAL` puts only that on the
card. The trash button opens its menu then. Later, the command above adds Filmback to the same card.

## 4. The first start

1. Card in, full battery, switch on. **Leave the camera alone for two minutes,** and don't switch
   off while the card light is on: at its first start, Magic Lantern saves a copy of the camera's
   firmware to `ML/LOGS`. Keep that private. It is Canon's, and can hold your name.
2. In Canon's menu: *Image quality* to RAW or C-RAW. *Auto power off* to *Disable* and *Display off*
   to the longest time, both under *Power saving*, so that a roll can be developed in one go.
3. Press the trash button. Filmback opens and asks for a film.

If Magic Lantern's own menu opens instead, switch off and on again: after a start that didn't end
well it leaves its modules out, once. [More on that](troubleshooting.md#starting).

[Using it](using.md) has the rest. **As long as this is a test version, please go through
[the first-run list](first-run.md)** before you trust it with photos that matter.

## Updating

Run `prepare-card.sh` of the new version, without formatting the card. Rolls, prints, settings and
films of your own stay, and so does a film of Filmback's that you have changed. A roll that isn't
developed yet gets the new version's look, so develop first if you like it as it is. Leave the camera's start-up switch alone, it is on.

Please use the Magic Lantern that comes with it. Filmback needs a newer one than the last that its
author has published as a package, and has only been tested with this one.

## More cards

Prepare as many as you like (step 3). Each has its own rolls and settings.

## Formatting

**Formatting a card in the camera removes Filmback from it,** with everything else. The camera is a
plain EOS R with that card. Prepare it again to get Filmback back.

To make room without that, erase the raws in Canon's playback, and prints with *Prints*, *Delete
prints* in Filmback.

## Getting rid of it

- **From a card:** format it in the camera. Don't just delete `autoexec.bin`: with the mark still
  there and nothing to start, the camera doesn't start with that card in it.
- **From the camera:** turn the switch off. Format a card of 32 GB or less, run
  `sh prepare-card.sh off /Volumes/EOS_DIGITAL`, and press PLAY and SET in the camera as in step 2.

## On Windows

There is no script for Windows yet, and nobody has tried this. Magic Lantern's
[own instructions](https://github.com/rizmarino/magiclantern-eosr/blob/main/docs/eos-r/install.md)
have the tools for the marks, in Python. For step 3: copy everything *inside* the folder `card` to the
top level of the memory card, and mark it with `edit_card_flags.py` (FAT32, 32 GB or less) or
`make_bootable_exfat.py` (exFAT, larger ones).
