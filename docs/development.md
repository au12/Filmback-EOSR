# Development

## Building

On Linux:

```sh
sudo apt install gcc make clang lld nodejs zip gcc-arm-none-eabi libnewlib-arm-none-eabi \
    gcc-arm-linux-gnueabihf qemu-user python3-numpy python3-pil python3-docutils dosfstools exfatprogs mtools
make                            # the programs for the computer
make card                       # what goes into FILMBACK on the card
make lab                        # what this camera brings to the Film Lab: build/lab
make camera ML=~/magiclantern   # the module: build/filmback.mo
make -j4 test ML=~/magiclantern
make zip ML=~/magiclantern      # what gets published
```

`ML` is where the source of Magic Lantern for the EOS R is, the very commit in `ml/CORE`, and built:
`make` in its `platform/R.180`. Its author builds it with the Arm GNU toolchain 12.3; so does this.
For the module alone it needn't be built.

`build/fbdev FILM.FLM IMG_0001.CR3 print.jpg` develops a raw on the computer. `build/desk` is Filmback
itself as a program that takes pictures of its pages. `build/vr/vr` is the virtual EOS R.

## What is where

| | |
|---|---|
| `engine/` | Raw in, film print out. Knows nothing about cameras' insides |
| `engine/cr3.c`, `crx.c` | What is in a CR3, and how its numbers are unpacked, RAW and C-RAW |
| `engine/light.c`, `show.c` | What the small raw says about a photo, and a photo on the display |
| `engine/less.c` | Half-size prints |
| `engine/clean.c`, `steady.c`, `glow.c`, `grain.c`, `stamp.c` | Hot pixels; specks of color; halation; grain; the date |
| `engine/arm/` | The loops that matter, in assembly |
| `app/` | Filmback: rolls, the darkroom, the card, the pages. It asks for everything through `app/sys.h` |
| `app/pages/` | One file a page |
| `app/maker.c`, `cache.c` | What the pages ask for, one thing after another, and where it is kept |
| `app/warm.c` | The first page's pictures, on the card for the next time |
| `ml/` | The EOS R's side of `app/sys.h`: Magic Lantern and Canon |
| `films/` | The recipes, a copy of those in [au12/Filmback](https://github.com/au12/Filmback) |
| `web/` | What this camera brings to the [Film Lab](film-lab.md). `web/cam.c` is the browser's side of `app/sys.h` |
| `vr/` | The virtual EOS R |
| `tools/` | Raws from photos, letters, packing, the pictures for these pages |
| `tests/` | `tests/proven.txt` is what may be called |
| `install/` | The card script and the note in the zip |

## Adding things

**A film:** in [au12/Filmback](https://github.com/au12/Filmback), for all cameras. `films/` here is a copy of
it. `python3 tools/films.py update` fetches the newest, `python3 tools/films.py test` says whether they are as
they came and look here as on the other cameras. Once a week a workflow does both and opens a pull request.
[The words of a recipe.](films.md#your-own)

**A setting:** a field in `settings` in `app/app.h` (take it from `spare`, so that old state files still
fit), a line in the table in `app/pages/setup.c`, and the code that looks at it.

**A page:** a file in `app/pages/` with a `page_def`, and its name in `app/app.h`. `ui_go(&it)` opens
it. A page is drawn in units of 1024 x 682 with the `d_...` functions, whatever the display has. It
doesn't wait for anything: `want_photo()` and `want_can()` give the thing or nothing, and the page is
drawn again when it is there. What may be wanted next goes through `want_soon()`. Its `draw` is called more
than once, and only the parts that have changed are really drawn, so it has to do the same each time.

**Something new of Magic Lantern's or Canon's:** find a program that has called it on a real EOS R, in
the same way. Then a line in `tests/proven.txt` that says whose, and what it does in `vr/`. If nobody
has: a setting that is off, and says so.

**A key for recipes:** a field in `fb_film` in `engine/filmback.h`, a line in `engine/film.c`, and the
arithmetic in `engine/bake.c`. If it can go into the tables, it costs nothing per frame. The Film Lab,
in au12/Filmback, needs a control in `lab/page/lab.js` and a line in `recipe.js`.

**The letters** come from Barlow: `tools/mkletters.py`.

## Three rules

1. **Nothing is ever written to the camera.** No flash, no stored settings.
2. **Nothing new is asked of it.** What isn't in `tests/proven.txt`, the virtual EOS R doesn't know, and it
   stops.
3. **Raws are read, never written.** Every test compares them afterwards.

## The virtual EOS R

`vr/` runs the file that goes on the card. It is loaded by Magic Lantern's own linker, against Magic
Lantern's own list of names, and runs on an ARM processor with caches, a cost for each instruction, tasks
that interrupt each other, and stand-ins for what it calls. There is no Canon code in it and none of Magic
Lantern's besides that linker, which is taken from your copy of the source.

```sh
build/vr/vr build/vr/filmback < script
```

A script is one command a line:

```
card build/card
boot
run 2000
shoot build/raws/t0.CR3
press trash
until quiet 20000
show page.ppm
```

`vr/main.c` lists them all. `tests/rig.py` drives it from Python. It can refuse any use of the card, be slow,
hang in the middle of a call, cut the power at any moment and go on with what is on the card, lend no memory,
have a full card, take photos at any moment, and make a copy of itself at each of hundreds of moments and try
the same thing in all of them.

It is stricter than the real one. It stops at a write to memory that isn't Filmback's own, at a read of memory
given back, at a function that isn't on the list or is called from another task or in another way than it says,
at a task that holds something Canon needs for too long, and at anything open or held once Filmback is closed.

What it can't tell you is where it is wrong. It was built from the source of Magic Lantern and of its Doom, and
from the notes of M-Film's author, who has an EOS R. **When a real one does something else, teach it to the
virtual one first, then fix Filmback.** Write it down in [eos-r.md](eos-r.md), with who saw it.

## The tests

| | |
|---|---|
| `make test-engine` | Assembly against C, bit for bit |
| `make test-films` | The films are as they came, and look as on the other cameras: 192 colors each |
| `make test-crx` | The numbers in a raw against LibRaw's; prints from the ARM program against the computer's; damaged files under a memory checker. Give it real raws: `python3 tests/crx.py IMG_0001.CR3` |
| `make test-walk` | Somebody presses this and that for a long time: every photo comes up |
| `make test-opening` | Opening, closing, the shutter button at hundreds of moments, Canon in between |
| `make test-rolls` | From loading a film to the prints. Every print is the computer's, byte for byte |
| `make test-trouble` | The battery out, a full card, a card that fails. `LONG=1` for every moment |
| `make test-card` | The card script, with stand-ins for a Mac's commands, on images of cards |
| `make test-web` | The browser's prints are the camera's, dot for dot, and its camera takes photos and develops them. The page itself is tried in au12/Filmback |

All of them side by side take about fifteen minutes on four cores.

## Releases

A release is a commit on `main` that changes `VERSION` and gives the version's section in `CHANGELOG.md` its
date: `## v0.1.0 — 2027-01-05`. Without a date there, nothing is published. The workflow builds Magic Lantern
from the commit in `ml/CORE`, runs the tests, builds the zip, looks into it, and makes the tag and the
release. It is the same in every repository of Filmback.

The zip is all that a card needs, Magic Lantern too. `card/` in it goes on the card as it is, and
`card/FILMBACK/VERSION.TXT` says which camera and which version it is for, so that other programs know it
whatever the file is called. `tools/release.py` writes that and checks the zip. It comes from
[au12/Filmback](https://github.com/au12/Filmback), like `tools/films.py`: change it there.
