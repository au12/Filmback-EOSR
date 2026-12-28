# Troubleshooting

**First, always: take the card out.** Without it the camera is a plain EOS R. If that works, the
camera is fine and the trouble is on the card. If the camera doesn't react at all, take the battery
out for ten seconds as well.

## Starting

**Trash opens Magic Lantern's menu, not Filmback.** Filmback wasn't loaded.

- Most likely the time before didn't end well: the battery was pulled or ran out, or it crashed. Then
  Magic Lantern says *Camera was not shut down cleanly* and leaves its modules out, once. Switch off
  and on again.
- In Magic Lantern's menu, under *Modules*, *filmback* has to be on. If there is an error beside it,
  run `prepare-card.sh` again: the Magic Lantern on the card is probably another one than Filmback
  came with.

**Trash does nothing at all.**

- The start-up switch in the camera is off. `prepare-card.sh` only sees to the card. Do
  [step 2](install.md#2-turn-the-cameras-start-up-switch-on-once).
- The card isn't marked. Formatting removes the mark. Prepare the card again.
- The firmware isn't build 7.3.9 of 1.8.0. [Step 1](install.md#1-which-firmware-is-it) tells.
- Canon is showing something: its menu, or a photo. Then all buttons are Canon's. Right after you took
  one, Filmback opens as soon as that photo is gone.

**The camera doesn't start with the card in, and starts without it.** The card is marked, but there
is no `autoexec.bin` on it, or a damaged one. Prepare it again, or format it in the camera.

**"No films on this card."** The folder `FILMBACK` is missing or empty. Prepare the card again.

## Shooting

**`Err` on the display, or a freeze.** Battery out, then use a card without Filmback until you know
more. Copy any `CRASH…LOG` from the card before you start with it again.

**No number in the corner.** It only shows while Canon shows the scene, once every photo is saved, and
only with a film loaded. *Frame counter* in the settings turns it off. So does Canon's own *Image
review*, for as long as it shows the photo.

**The number stays at zero, or it says JPEG.** *Image quality* has to be RAW or C-RAW, with or without
JPEG.

**The count is one too high** after the card has been in a computer. Canon sometimes leaves out a
number then. Opening Filmback puts it right.

**The full roll doesn't develop by itself.** The plate in the corner says only that it is full. Either
*Auto power off* would end it in the middle: set it to *Disable*. Or it was cut off twice, by an empty
battery for example. Develop a roll yourself, and it starts by itself again. It also stays away while
the camera takes photos on its own, at intervals.

## Developing

**The camera falls asleep.** Canon's menu, *Power saving*: *Auto power off* to *Disable*, *Display
off* to the longest time. Opening Filmback again goes on where it stopped.

**"Card full. Make room for prints."** A roll of 36 at full size takes about 400 MB. Delete prints of
an old roll in *Prints*, or raws in Canon's playback, and choose *Develop* again.

**"The camera is short of memory. Keep bursts short."** Canon has less than 470 KB left for itself. Photos and
developing are fine, but a burst that fills the camera's buffer can end in `Err 70`. Switch off Magic Lantern's
other modules and restart. If none is on, there is nothing you can do about it: send the report, it says how much
is left.

**"The camera has no memory free."** Canon doesn't lend what Filmback needs. Switch off and on. If it
stays, another module of Magic Lantern is taking it: switch the others off under *Modules*.

**"The camera is still saving your last photos."** After a long burst that takes a few seconds.

**A frame is damaged.** Its raw was cut short, by a card pulled too early for example. The others are
fine.

**"Its film isn't on the card."** The recipe was deleted or renamed. Put it back, or give the roll
another film on its contact sheet.

**It takes much longer than half a minute a frame.** C-RAW does, about twice as long. If it is RAW, please
send a report: that number is what we know least about.

**The prints are too dark or too light.** They follow the exposure you chose, as slide film would. On
the contact sheet, minus and plus change a frame, or all of them. *Even out brightness* in the settings
corrects each frame by itself.

**Lamps make everything orange, or not.** That is *White balance* in the settings: the camera's or the
film's.

## Canon's menus

**RAW image processing hangs.** That is known of Magic Lantern on the EOS R, with or without Filmback.
Battery out, and use another card for it.

**The prints don't show in Canon's playback.** Canon shows only files where it puts its own. Filmback
shows them, under *Prints*. [To your phone](using.md#the-prints).

## Reporting a fault

1. *Settings*, *Help and report*, *Write a report*. If you can, before switching off: the log lives in
   memory, and only the important moments go to the card. After a crash, write it after the next start:
   the log of the time before is in it.
2. If it can be repeated, switch *Detailed log* on, do it again, and write the report then.
3. Open an [issue](https://github.com/au12/Filmback-EOSR/issues), say what you did and what you saw,
   and attach `FILMBACK/REPORT.TXT`.

The report begins with what looks wrong, in plain words. Then come the times that things took, the rolls, the settings, what the
camera has to spare, and the log. No names, no serial number, no pictures.

Please ask here and not at Magic Lantern's: they have nothing to do with Filmback.
