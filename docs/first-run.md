# The first-run list

Filmback works on a real EOS R, but not everything in it has been tried there. This list tries everything once, from what can hardly go
wrong to what is most likely to. **Stop at the first thing that looks wrong,** and
[send the report](#what-helps-afterwards). One line of this list tells more than a week in the
virtual camera.

Take a card with nothing on it that you need, prepared as in [Installing](install.md), and a full
battery. If the camera freezes: battery out, back in, and switch on **twice**, because the first
start after a crash leaves Filmback out.

It takes about 40 minutes, half of it waiting.

## 1. A plain camera with Filmback on the card

- [ ] Switch on and wait for two minutes. The camera starts as always.
- [ ] Take ten photos in RAW, one at a time, then hold the shutter for a burst until it slows down.
      It is as fast and as long as without Filmback. Nothing of Filmback shows: no film is loaded.
- [ ] Canon's menu, playback and the trash button in playback work as always.
- [ ] Switch off and on, five times. It starts each time.

## 2. Opening and closing

- [ ] Trash. For less than a second there is a frame of film, half colored squares and half
      mountains. Then your last photo, on a film, with a cartridge beside it.
- [ ] Look closely: are the letters smooth and the colors right? Does anything flicker? **How long
      did it take** from the press until the photo was there?
- [ ] The dials go from film to film. How long until the photo has changed?
- [ ] A half-press closes it, and the camera focuses at once. The picture is Canon's again.
- [ ] Open it, and close it with trash. Ten times, quickly.
- [ ] Open it and press the shutter button right away, in the middle of the start picture. Does the
      camera take the photo?
- [ ] Hold the shutter in RAW until it slows down, let go, and press trash at once. The page says that the camera
      is still saving. Photos on film appear only once the card light is off. All photos are on the card.
- [ ] Tap things: a cartridge at the side, a button. Does it do what your finger is on?
- [ ] *Settings*, *Help and report*, *Write a report*. It writes `FILMBACK/REPORT.TXT`.

**If you stop here today, send me that report.** It has the first real times in it.

## 3. The first roll

- [ ] Canon's menu: *Auto power off* to *Disable*, *Display off* to the longest time.
- [ ] Load Gold 200, 12 frames. Take five photos of different things: daylight, a face, a lamp in a
      dark room, one at a high ISO, one with the camera on its side.
- [ ] *5/12* shows in the corner for two seconds after the last one. Is it in the way of anything of
      Canon's?
- [ ] Trash, SET, SET: the contact sheet, then the darkroom. The print comes up from the top. **How
      long does the first one take?**
- [ ] In the middle of a frame, press the shutter button and take a photo. Open Filmback again:
      developing goes on.
- [ ] When it is done, card into the computer. The prints in `DCIM/ROLL0001` are 6720 x 4480, open
      in your usual programs and look like the photos. The raws open too.
- [ ] Put one print next to Canon's own JPEG of the same photo (*Image quality* RAW + JPEG, or
      Digital Photo Professional) with the film *Plain*. Is it as bright? Are the colors close?

## 4. By itself

- [ ] Fill the roll and put the camera down. After about 20 seconds the plate in the corner counts
      down from 20. Press any button: it goes away, and the camera is ready.
- [ ] Take one more photo, put it down, and let it count to the end. It develops by itself. Does it
      come to the end of the roll without the camera falling asleep?
- [ ] Half-press in the middle. It is ready for a photo at once.

## 5. The rest

- [ ] C-RAW, one photo. It develops, but takes about twice as long.
- [ ] Switch off in the middle of a frame. The card light goes out as it should. Switch on: *Develop*
      goes on.
- [ ] Open the card's door while Filmback is open, and close it.
- [ ] Look through the finder while Filmback is open on the display, then back.
- [ ] Let the camera fall asleep, with *Auto power off* on again, and wake it with the shutter
      button. Trash still opens Filmback.
- [ ] *Prints go*: *Beside the raws*. Develop one frame, switch off and on. Does Canon's app show the
      print on your phone?
- [ ] *Date on the print*: *Orange*. The date is in the corner, and it is the right one.
- [ ] *Help and report*, *Sharp pages*: on, then close and open. **Nobody has ever tried this on a
      camera.** If the letters are finer now, it works. If the picture is wrong or it freezes: battery
      out, and leave it off.
- [ ] An exposure of 30 seconds. Press trash in the middle of it, once. Nobody knows what happens on the display;
      the exposure has to end as always, and the photo has to be on the card.
- [ ] A card without Filmback. The camera is a plain EOS R.

## What helps afterwards

1. *Settings*, *Help and report*, *Write a report*, best before switching off.
2. Card into the computer. `sh prepare-card.sh read /Volumes/EOS_DIGITAL` copies the report to your
   desktop, and shows what is in it at the top.
3. The report, and which line of this list went wrong. If there is a file `CRASH00.LOG` or so on the
   card, that as well. If a print looks wrong, its raw.

A report holds no names, no serial number and no pictures. Please never put `ML/LOGS/ROM0.BIN` or
`ROM1.BIN` anywhere public: they are Canon's firmware, and can hold your name. A raw names the
camera's owner, too.
