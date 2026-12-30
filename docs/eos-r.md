# The camera

What Filmback relies on, and who found it out. All of it is about firmware 1.8.0, build 7.3.9. Most is
from [riz's Magic Lantern for the EOS R](https://github.com/rizmarino/magiclantern-eosr) and
[port of M-Film](https://github.com/rizmarino/mfilm-canon-film-simulation-eosr), read in their source and in
the logs their author published from a real camera. Filmback itself has been in
one since 2026-12-28, Adam's. It works great there, Adam said on 2026-12-30: no freeze so far, but the pages of the
first build came up slowly. What was done about that: [design.md](design.md#what-makes-it-quick). How long things take in there isn't measured yet;
the report says it now, under SPEED.

## The machine

| | |
|---|---|
| Processor | DIGIC 8. Two ARM Cortex-A9 cores, 32 KB of cache each for data and for program, 64-bit memory behind it. Filmback uses the first core only, as Magic Lantern does |
| Its unit for fractions | there, but no module of Magic Lantern uses it. Neither do we |
| Display | 2.1 million dots: 1024 x 682, each of three colors |
| Magic Lantern's layer | 960 x 540 dots of red, green, blue and see-through, of which 720 x 480 can be seen, at 120, 30. Canon's `XimrExe` lays it over the picture and stretches it to the display |
| What comes out | described at 0xBCE820: 1024 x 682, 6 bytes for two dots. Nobody has written there yet, see *Sharp pages* |
| Memory past the cache | the same address with 0x40000000 added |

## Canon's habits

- **Memory for photos.** Hundreds of megabytes, lent out in pieces of up to 32 MB by
  `shoot_malloc_suite_contig`. riz's tests took 16 MB in one piece, several times over. Nobody knows what
  a photo does while it is lent, so Filmback gives it back at the first touch of the shutter button.
- **Canon's own small memory** ends in `Err 70`. With 470 KB free a burst that filled the buffer passed,
  with 450 it didn't. Magic Lantern leaves about 512 KB there, as its author measured, and takes what else it needs from a
  second memory while that has more than 1.5 MB. A module lies in that second one, so a large one can push Magic Lantern's own
  small pieces into the first. On Adam's R, with nothing but Filmback on, there was less than 470 KB with a page open,
  2026-12-28. Since then Filmback is 25 KB smaller than what he had, counts while it is closed, and says both numbers in the
  report.
- **Right after a burst, leave the card alone.** A log written two seconds after one made the camera hang.
  Filmback waits until the last photo has its number, Canon's memory is as empty as before, and three
  seconds have passed.
- **A photo takes its room in Canon's memory before it has its number.** How long before is not known, and
  neither is how long a slow card needs for the last ones of a burst. So Filmback keeps in mind how much
  room there was while nobody touched the shutter, and waits until there is as much again. Until 2026-12-28 it
  could take the room in the middle of a burst for all there is, and begin one or two photos too early. Seen
  in the virtual R, with a slow card and late numbers (`counts_ms`, `photo_kbs`), before anybody had it.
- **How urgent a task is decides everything.** At 0x1a, as urgent as Magic Lantern's own, live view takes two
  thirds of the processor. At 0x14 M-Film develops three times as fast. At 0x12 and 0x0a the camera froze.
- **A task has to let go now and then,** or the others starve: 2 ms every 40, and 10 every 300.
- **`FIO_CreateDirectory` on a folder that exists makes a second one** with the same name. An empty folder
  on an exFAT card looks as if it weren't there. A list of files that ends with an odd number went wrong.
- **What is read from the card and written to it** has to go to memory past the cache.
- **Its buttons** go to whatever dialog is open. Magic Lantern opens number 0x68 under its menu, so that
  no dial changes the exposure meanwhile, and stops its timer. So do we.
- **Canon's app** sends a JPEG that lies beside its raw with the same name, once the camera has been switched
  off and on. Playback goes on showing the raw. (M-Film's author.)
- **RAW image processing** in Canon's playback hangs while Magic Lantern runs.
- **Nothing is known that keeps an R awake.** Hence the advice about *Auto power off*.

## The files

A CR3 is made of boxes in boxes, like a film from a phone. How it is built was found out by
[Laurent Clévy](https://github.com/lclevy/canon_cr3), and how the pictures in it are packed by Alexey
Danilchenko and Alex Tutubalin for [LibRaw](https://www.libraw.org).

| | |
|---|---|
| Full raw | 6888 x 4546 samples, the photo is 6720 x 4480 of them at 156, 58; two halves side by side, four streams each |
| Small raw | 1624 x 1080, the photo 1620 x 1080 |
| RAW | 14 bits, without loss, about 30 MB |
| C-RAW | a wavelet in three steps, rounded, about 17 MB. Ten streams for each color |
| Color balance | as shot and for the presets in Canon's list of notes 0x4001, version 17 |
| Black and white | 511 and 14008 at ISO 100, and they change with the ISO: from the same list |
| Color matrix | 8293 -1789 -1094 / -5025 12925 2327 / -1199 2769 6108, from XYZ, as Adobe has it |
| What Canon adds | its own JPEG is 0.7 stops lighter than the raw's numbers say. So is every print |

## Buttons

The codes that Magic Lantern gets, as far as Filmback needs them:

| | |
|---|---|
| Rear dial, or the ring | 0x02 back, 0x03 on |
| SET 0x04 · MENU 0x06 · INFO 0x08 · PLAY 0x0C · Trash 0x0E · AF point 0x15 | |
| Arrows | right 0x2D, left 0x2F, up 0x31, down 0x33 |
| Touch bar | 0x4F, 0x51, 0x55, 0x56 |
| Lamp of the top display | 0x3D |
| Finger | down 0xA4, up 0xA5, moves 0xA6, with its place in 720 x 480 |
| Shutter and the like | 0x20 to 0x22, 0x7D, 0x7E, 0x81, 0x82: Canon always gets them |

If yours does something else, please [say so](https://github.com/au12/Filmback-EOSR/issues).
