# Film Lab

A web page for a computer or a phone. It runs the camera's own engine in your browser. Nothing is
uploaded: your photos never leave your device.

It goes online with the first release. Until then, from the source:

```sh
make site && python3 -m http.server -d build/site
```

and open `http://localhost:8000`.

## Develop photos

![A roll in the Film Lab](screenshots/lab-desktop.jpg)

1. **Film.** Choose one from the shelf. The photo and all the small ones change with it.
2. **Photos.** *Add photos*, *Add a folder*, or drop them on the page. The whole card is fine: it takes
   the raws, leaves out JPEGs that have a raw beside them, and leaves out prints that the camera has made.
3. **Prints.** One photo: *Save this print*. More than one: *Develop 36 photos* gives a zip with all of
   them, or *Into a folder* writes them where you say, in Chrome and Edge.

**What works.** Raws from the EOS R, RAW and C-RAW, get the very print that the camera would make, dot for
dot, with the camera's grain for each photo. JPEGs and other finished pictures from any camera get the film
on top of what they are, no larger than 6720 x 4480. A CR3 of another Canon may open, but its colors are
taken for the EOS R's.

**How long.** One to two seconds a raw at full size, up to four at the same time.

**For one photo**

| | |
|---|---|
| Click a small one, or the arrow keys | look at it |
| Hold the photo | the loupe: one dot of the print, one dot of your screen |
| Drag *Plain* | compare with a print without a film |
| *Brightness*, or `+` and `-` | lighter or darker, in thirds of a stop |
| *Leave it out*, a double click, or `X` | no print of this one |

**For all of them** there are the camera's own settings: white balance, evening out, grain, glow, the date
in the corner, and the size.

## Make a film

![Making a film](screenshots/lab-make.jpg)

*Make a film*, or *Change this film* under the cartridge, opens the knobs: curves, colors, grain, glow, the
name and the cartridge. Below the photo is an EOS R with your film on its shelf.

*Save film* gives you a file for `FILMBACK/FILMS` on the card. *Share* copies a link that holds the whole
film. *Open* takes films from Filmback and from Soup Engine. [What the lines in the file
mean.](films.md#your-own) Films from the 5D's Filmback work as they are.

## Try the camera

![An EOS R on the page](screenshots/lab-camera.jpg)

This is Filmback, not a film of it: the same program that the camera runs, with a memory card in your
browser's memory. Load a film, close Filmback, press the shutter a few times, open it again and develop.
*Save the prints on its card* gives you what it has made.

| | |
|---|---|
| **Trash**, or Backspace | opens and closes Filmback |
| The dial, or `,` and `.` | the next film, the next frame |
| Arrows, SET, MENU, INFO, PLAY | arrow keys, Enter, Esc, `i`, `p` |
| The shutter, or the space bar | takes the photo that you see |
| The display | takes a finger or the mouse |

It develops about ten times as quickly as a camera would. Everything about timing, memory and Canon's side is
left out here; that is what the [virtual EOS R](development.md#the-virtual-eos-r) is for.
