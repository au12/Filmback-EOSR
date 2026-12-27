<p align="center"><img src="icon.png" width="132" alt=""></p>

<h1 align="center">Filmback for the EOS R</h1>

<p align="center">
Turns the Canon EOS R into a film camera.<br>
Load a film, shoot raw at full speed, develop the whole roll in the camera.<br>
Every print is a full-size JPEG, 6720 x 4480, made from the raw.
</p>

<p align="center">
<img src="docs/screenshots/home.png" width="49%" alt="The first page: a cartridge of Gold 200, the film coming out of it with the last photos, 14 of 36 taken">
<img src="docs/screenshots/darkroom.png" width="49%" alt="The darkroom: a print coming up under the red light">
</p>

**A test version: nobody has run it in a real EOS R yet.** It has run thousands of times in
[a virtual one](docs/development.md#the-virtual-eos-r), with the very file that goes on the card.
Take the card out and you have the EOS R you always had. **[Install it](#install)**, or
[try it in your browser](#film-lab) first.

## What it does

- **Rolls.** 12, 24, 36 or 72 frames, or no end. When one is full, the next begins by itself.
- **Your photo on every film, at once.** Turn the dial and the photo you have just taken is on the
  next one. INFO shows it on [all of them side by side](docs/screenshots/shelf-all.png).
- **Develops by itself.** Put the camera down when a roll is full, and
  [it starts](docs/screenshots/full.png). Any button stops it.
- **[A contact sheet](docs/screenshots/sheet.png).** Every frame small, on its film. Leave some out,
  make others lighter or darker, print just one, then develop the rest.
- **[The frame counter](docs/screenshots/count.png)** in the corner for two seconds after a photo:
  *14/36*. Like the little window on the back of a film camera.
- **Nothing runs while you shoot.** Filmback works out afterwards which photo is on which roll.
- **Full-size prints from the raw,** RAW or C-RAW, or small ones for the phone in a few seconds each.
- **Twenty films by their real names,** and one plain one: from Portra 400 and Gold 200 to
  CineStill 800T, Kodachrome 64 and Tri-X 400, each matched to
  [what is known of it](docs/films.md#how-close-are-they).
- **Grain and halation as on film:** random specks, never the same twice, and red rings round lamps
  on CineStill. Hot pixels and specks of color are [taken out first](docs/how-it-works.md#cleaning-up).
- **The date in the corner,** burned in as a film camera's date back did it. Off at first.
- **A finger or the dials.** Everything works with both.
- **Everything of Canon's is still there.** Trash opens Filmback, and a touch of the shutter button
  gives you back the camera, always.

[How to use it](docs/using.md) · [The films](docs/films.md)

![Six of the films: Portra 400, Gold 200, Velvia 50, then Kodachrome 64, CineStill 800T, Tri-X 400](docs/films/sheet.jpg)
*Portra 400, Gold 200, Velvia 50. Kodachrome 64, CineStill 800T, Tri-X 400.*

## Film Lab

<p align="center">
<img src="docs/screenshots/lab-desktop.jpg" width="76%" alt="The Film Lab: a shelf of cartridges, a photo on Portra 400, the contact sheet of the roll below, and what the prints should be like">
<img src="docs/screenshots/lab-phone.jpg" width="21.5%" alt="The camera on a phone's screen, with Filmback on its display">
</p>

A web page with three things in it. **Develop photos:** drop your raws or the whole card on it and
take the prints, the camera's own, dot for dot. **Make a film:** curves, colors, grain, glow and the
cartridge. **Try the camera:** an EOS R with its display, its dial and its shutter button. What runs
there is no picture of Filmback but the program itself. Your photos stay on your computer.

It goes online with the first release. Until then: [how to open it](docs/film-lab.md).

## Safe by design

- **Canon's firmware is never written to,** and neither are the camera's settings. Filmback lives
  on the card.
- **Take the card out and it is a plain EOS R.**
- One switch in the camera has to be turned on, once, with Canon's own command. Another one turns it
  off again.
- Everything Filmback asks of the camera has been asked of a real EOS R by other programs before.
  [The list](tests/proven.txt) says by whom, and the tests stop at anything that isn't on it.

[What can go wrong, and what then](docs/safety.md)

## Install

You need an EOS R with firmware 1.8.0, build 7.3.9. There are two builds with that number; the first
step finds out which one yours has.

1. Get the zip. There is no public release yet: Filmback has to run on a real camera first.
2. Once per camera, turn on its start-up switch. Canon built it in.
3. `sh prepare-card.sh /Volumes/EOS_DIGITAL` puts Filmback on a memory card, with
   [Magic Lantern](https://github.com/rizmarino/magiclantern-eosr), which it runs on.
4. Switch on. The trash button opens Filmback.

[Each step in detail](docs/install.md) · [The first-run list](docs/first-run.md) ·
[Getting rid of it](docs/install.md#getting-rid-of-it)

## Limits

- Only the EOS R, only that firmware. Not the RP, the R5 or the R6.
- It develops raws. With *Image quality* on JPEG only there is nothing to develop.
- **The times are counted, not measured:** about 28 seconds for a full-size print, 17 minutes for a
  roll of 36, twice that for C-RAW, and 5 seconds a frame at phone size.
- The camera has to stay awake for that long. *Auto power off* on *Disable* does it.
- Canon's playback shows the raws, not the prints. Filmback shows both.
- Formatting a card in the camera removes Filmback from it.
- The films are as close as tables and scans can bring them. Nobody has compared them with a real
  roll of the same scene.

## The pages

| | |
|---|---|
| ![The film shelf: your last photo on Portra 800](docs/screenshots/shelf.png) | ![Your photo on all of them, side by side](docs/screenshots/shelf-all.png) |
| ![The film shelf, in black and white](docs/screenshots/shelf-bw.png) | ![Another film, at night, and a roll that waits](docs/screenshots/home-night.png) |
| ![The contact sheet: one frame left out, one lighter](docs/screenshots/sheet.png) | ![One photo](docs/screenshots/photo.png) |
| ![Canon's own picture, with 14/36 in the corner](docs/screenshots/count.png) | ![The roll is full, and develops in 20 seconds](docs/screenshots/full.png) |
| ![A roll is done](docs/screenshots/developed.png) | ![The rolls: what has a white border is printed](docs/screenshots/prints.png) |
| ![A roll of prints](docs/screenshots/roll.png) | ![The settings](docs/screenshots/settings.png) |

Taken in the virtual EOS R. That is what is on its display, dot for dot.

## More

| | |
|---|---|
| [Installing](docs/install.md) | the firmware, the switch, the card, updating, getting rid of it |
| [Using it](docs/using.md) | buttons, rolls, developing, settings |
| [Films](docs/films.md) | all of them, how they were matched, and how to make your own |
| [Film Lab](docs/film-lab.md) | photos, whole rolls, films of your own and the camera itself, on a web page |
| [Safety](docs/safety.md) | what it does to the camera, and what happens if |
| [The first-run list](docs/first-run.md) | everything once, from harmless to risky |
| [Troubleshooting](docs/troubleshooting.md) | and reporting a fault |
| [How it works](docs/how-it-works.md) | rolls, the engine, speed |
| [The camera](docs/eos-r.md) | what is known about Canon's side |
| [Design](docs/design.md) | why the pages are as they are |
| [Development](docs/development.md) | building, tests, the virtual EOS R |
| [Roadmap](ROADMAP.md) · [Changelog](CHANGELOG.md) | |

Its sister is [Filmback for the first EOS 5D](https://github.com/au12/Filmback-5DC), with the same
films and the same idea of a roll.

## Thanks

- [Magic Lantern](https://www.magiclantern.fm), and riz, who
  [brought it to the EOS R](https://github.com/rizmarino/magiclantern-eosr). Filmback is a module that
  runs on it, and learned from its source what the camera does. **It is not part of Magic Lantern.** Its
  people have nothing to do with Filmback: please don't ask them for help with it.
- [M-Film](https://github.com/HNGSeries/mfilm-canon-film-simulation): shoot first, develop the roll
  later, and cartridges that look like the real ones. Its notes from a real EOS R saved this one from
  a good many freezes.
- [canon_cr3](https://github.com/lclevy/canon_cr3) by Laurent Clévy and
  [LibRaw](https://www.libraw.org) by Alexey Danilchenko and others, for how a CR3 is packed.
- [Soup Engine](https://github.com/jiijii0/soup-engine): the recipe format is its own.
- What others have read from the makers' data sheets and measured on film:
  [spektrafilm](https://github.com/andreavolpato/spektrafilm) by Andrea Volpato,
  [Film Lab](https://github.com/risan/filmlab) by risan,
  [FLX Film Lab](https://github.com/taketime/flx-film-lab) by F. Jablonka,
  [Negs](https://github.com/noahhaasis/negs), and the
  [RawTherapee Film Simulation Collection](https://rawpedia.rawtherapee.com/Film_Simulation)
  by Pat David, Pavlov Dmitry and Michael Ezra. The films are made from it.
- [Barlow](https://github.com/jpt/barlow), the letters, by Jeremy Tribby, under the SIL Open Font
  License.
- The [photos](docs/photos/README.md) in these pages: Carol M. Highsmith, NASA, SpaceX, Rachel
  Michetti, Stefan van der Walt.

## License

[GPL-2.0-or-later](LICENSE), like the projects it builds on. The letters in `app/letters.c` are made
from Barlow and stay under the [SIL Open Font License](docs/OFL.txt). The film recipes in `films/` are
under [CC BY-SA 4.0](films/LICENSE.md).

Canon and EOS are trademarks of Canon Inc. The names of the films and their makers belong to their
owners, and so does the look of the real cartridges, which the ones here are a bow to. None of them has
anything to do with this or supports it. You use it at your own risk.
