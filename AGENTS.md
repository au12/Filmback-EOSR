# Working on Filmback for the EOS R

Read `docs/development.md` first: what is where, how to build, how to test. Then
`docs/design.md`: why the pages are as they are, so that nobody argues it again.
How every Filmback looks, feels and works is in [the standard](https://github.com/au12/Filmback/blob/main/docs/standard.md);
what is here wins for this camera.

**The goal:** the EOS R as a film camera. Shoot raw at full speed, develop whole
rolls in the camera, at full size. Speed and dependability come before everything
else. It has to be simple to use without a manual, and it has to look as good as
the R's display lets it.

It is called **Filmback**, as on the 5D (`au12/Filmback-5DC`). The two share
their films, their words and their engine's ideas. Keep `engine/` free of
anything about the R's insides.

## Never

- **Never write to the camera:** no flash, no stored settings, no change of a
  property that isn't in `tests/proven.txt`. The start-up switch is Magic
  Lantern's installer's business. The risk of bricking has to stay essentially
  zero; that comes before any feature.
- **Never write to a raw,** and never replace or delete a file that Filmback
  didn't make.
- **Never call a function of Canon's or of Magic Lantern's that hasn't been called
  on a real EOS R before,** unless it is behind a setting that is off, and says
  so. Add it to `tests/proven.txt` with who called it. The same goes for how it is
  called.
- **Never commit Canon's code:** no ROM dump, no part of one, no firmware file.
  They can hold the owner's name and serial number too. The same goes for raws:
  a CR3 names the camera's owner.
- **Never commit people's photos** unless they are free to use and a README beside
  them says why.
- **Never offer code of this repository to Magic Lantern for the EOS R.** Its author
  doesn't take larger pieces that an AI has written. Nor send anybody there for help
  with Filmback.

## How it should stay

- Nothing runs while photos are taken. Closed, Filmback has no task, no memory and no
  file open: a note when a button is pressed, one look a second.
- **The shutter always wins,** from any page and in the middle of any step. Everything of
  Canon's is back within a tenth of a second. `tests/opening.py` tries it at hundreds of moments.
- It takes nothing from Canon's small memory (`malloc`) while the camera runs: less than 470 KB
  left there gives Err 70. The 16 MB for developing are borrowed from Canon's photo memory, and
  only once every photo is saved.
- Developing runs at 0x14. 0x12 and less urgent froze M-Film's camera or took three times as long.
- Trash opens and closes. SET does what the one filled button says. Everything works with a
  finger, and everything without one.
- *On film it waits. With a white paper border it is printed.* On every page.
- One color, the film's. Black, warm white, letters of 32 units and more. No sound, no fades.
- What is made ahead of time never takes the room of what is on the page: `want_soon()`.
  `tests/walk.py`.
- A new film in the middle of a roll begins a new roll, unlike on the 5D.
- A full roll develops by itself after a countdown of 20 seconds. Any button stops it.
- Assembly has a C version beside it that gives the same bits. Prints from the camera, from
  `fbdev` and from the Film Lab are the same, dot for dot.
- **The films come from [au12/Filmback](https://github.com/au12/Filmback)** and are changed there, for all
  cameras at once. `films/` here is a copy, and `tools/films.py test` fails if somebody changed it. If a film
  looks wrong on this camera only, this camera is what gets fixed. The master of `tools/films.py` is there too.
- `.github/workflows/films.yml` looks for new films once a week, tests them and opens a pull request. It is the
  one workflow that runs by a clock, and the one thing that comes as a pull request. Adam wanted it so. It takes
  over recipes and colors, never a program, and merges nothing.
- The card script never replaces a film that somebody has changed. `films-known.txt` in the zip tells it which.
- The films are the 5D's, the same files. Their real names, and cartridges that are honest replicas of
  the real ones as a bow to them; the letters are our own (Barlow), never a copy of a logo or a
  scan. The built-in Tri-X 400 is Adam's own recipe. Don't match it anew without asking.
- A print in a roll's folder is called `FB_0042.JPG`, on a second film `FB2_0042.JPG`: never like the camera's own
  JPEG. Beside its raw it has the raw's name, or Canon wouldn't know that they belong together. Adam asked for it.
- A film's file name has eight letters at most before the dot.
- A setting takes its byte from `spare`, so that old state files still fit.
- Grain is random, comes last, and every photo has its own. Hot pixels and color noise go before the
  film. Glow is light, added before the film; only the red in a light glows. Adam chose that: it goes into every release. The date is light on the film.
- The Film Lab is one page for all cameras, in au12/Filmback. `web/` is what this camera brings to it: the
  camera's own engine and its own app. No packages, no build tools but clang.
- The recipes are CC BY-SA 4.0 (`films/LICENSE.md`), the rest is GPL.
- Text on the pages, in the docs and in comments is short and plain, and says what it means for the
  person holding the camera.
- The icon is the back of an EOS R in front of the evening on its screen, the 5D's sister. Change
  `icon.svg`, then `rsvg-convert -w 512 -h 512 icon.svg -o icon.png`. No name or logo of Canon's.

## Before a push

`make -j4 test ML=...`, about fifteen minutes; CI doesn't run on a push. After a change to a page or a
film, `make screens`, and look at the pictures. After a change to `web/`, also `make test-lab` in au12/Filmback.

When a real EOS R does something that the virtual one doesn't, teach the virtual one first, then fix
Filmback. Write it down in `docs/eos-r.md`, with who saw it.

## Releases

A commit on `main` that changes `VERSION` and gives the version's section in `CHANGELOG.md` a date. CI builds
Magic Lantern from the commit in `ml/CORE`, tests, builds the zip, checks it with `tools/release.py`, and makes
the tag and the release. Every release is a full one, never a prerelease, whatever its number: Adam's word,
2026-12-30.

In the changelog, keep each paragraph and each bullet on one line. GitHub shows every line break in the notes
of a release.

## Adam's to decide

- Whether a new film in the middle of a roll should begin a new roll (now) or change the whole roll, as on
  the 5D.
- Whether a roll that is developed at 14 of 36 goes on (now) or ends.
- Whether full rolls develop by themselves from the start (now), once it is known if his camera stays awake.
- The rest is in `ROADMAP.md`.
