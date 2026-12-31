# Changelog

## Not released yet

### Changed
- **Prints have names of their own.** `IMG_0042` becomes `FB_0042.JPG` in the roll's folder, and `FB2_0042.JPG` when you print it again on another film. Before, a print had the same name as the camera's own JPEG, and one of them could get lost when you copied both to a phone or a computer. Prints that are on your card keep their names. With *Prints go* on *Beside the raws* nothing changes: there Canon tells by the name that the two belong together.

## v0.1.0 — 2026-12-30

The first Filmback for the EOS R: load a film, shoot raw at full speed, develop whole rolls in the camera, at full size.

**Filmback works great on a real EOS R.** That was with the builds before this one; the last changes, quicker pages among them, have only run in the virtual one so far. The [first-run list](https://github.com/au12/Filmback-EOSR/blob/main/docs/first-run.md) tries everything once.

### Added
- **Rolls** of 12, 24, 36 or 72 frames, or without an end. Which photo is on which roll is worked out from the card, so nothing runs while you shoot.
- **The film shelf:** first the kind of film, then your own last photo on the one you look at, or on all of that kind side by side. It holds 56.
- **Quick pages.** Only what has changed is drawn, the first page's cartridge and photos are kept on the card, and a large photo is there at once, soft, before the sharp one.
- **34 films and a plain one,** the 5D's, matched to the EOS R's sensor. The color films have the look that people remember, with the chemistry of the real film underneath.
- **The contact sheet:** leave frames out, make them lighter or darker, print one now, put the roll on another film.
- **The darkroom.** Full-size prints of 6720 x 4480 from RAW and C-RAW, 3360 x 2240 at half size, or 1620 x 1080 for the phone. A photo comes first at any time; developing goes on afterwards.
- **A full roll develops by itself** when the camera has been put down, after a countdown that any button stops.
- **The frame counter** in the corner of Canon's picture, for two seconds after a photo.
- **The prints:** every roll, what is printed and what waits; print it again on another film; make room on the card.
- **Buttons, dials and touch,** each enough for everything.
- **Film Lab:** a web page that develops EOS R raws with the camera's own engine, makes films, and has the camera itself in it to try.
- **The card says which Filmback is on it,** in `FILMBACK/VERSION.TXT`. That is for programs that look at the card, such as [Magic Lantern Mobile](https://github.com/au12/Magic-Lantern-Mobile). The camera doesn't read it.
- **A card script** for Mac and Linux that finds out the firmware, turns the start-up switch on and off, prepares cards and reads the report. A film that you have changed stays as you made it.
