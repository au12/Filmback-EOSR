# How it works

## Rolls

A roll is a note on the card: this film, this length, and the number of the photo after which it
was loaded. Which photos are on it, how many frames are left and where the next roll begins are worked
out from the files in `DCIM` when you open Filmback. That is why nothing has to run while you shoot,
why the camera is as fast as ever, and why a roll can't get out of step with the card.

## Photos on their film, at once

A CR3 holds the photo twice: all of it, and once more with 1620 x 1080 dots, each put together from
about seventeen of the sensor's. That small one is unpacked in less than a second and kept in memory as a
*negative*: the light, before any film. Laying a film over it is a matter of looking up its colors, a few
hundredths of a second. So the shelf shows *your* photo on each film as you go along, and on all of them
side by side.

It goes through the same tables as the print, so it has the same colors, the same brightness and the
same glow round the lights.

## Developing a frame

A raw from the R holds 31 million numbers of 14 bits, one color each, packed without loss. A print needs
three colors for each of its 30 million dots, a film's idea of them, grain, and all of it packed again as
a JPEG. The part of the camera that Filmback runs on has one processor core at a few hundred
megahertz, and does without its unit for fractions.

1. **Read and meter.** The shooting data, the color balance, and from the small copy: how bright the
   photo is, where its lights are, and what its colors are where noise doesn't hide them.
2. **Unpack.** The photo lies in the file as two halves side by side, each as four streams of one color.
   Filmback has its own decoder for them, for RAW and for C-RAW. It never calls Canon's.
3. **Sixteen rows at a time:** take out hot pixels, fill in the missing colors, add the glow, calm the
   specks of color of a high ISO, look each color up in the film's table, add brightness through the
   film's curve, and grain, and pack the result.
4. **Write** it to the card, in large pieces, because each call to the card takes its time.

It needs 3 MB of memory for this, not the 60 that the whole raw would take.

The film's look costs almost nothing extra per dot, because all of a recipe goes into two tables first:
one with 17 x 17 x 17 colors, one with 6,016 steps of brightness. For the films that come with it, that
has been done ahead, on a computer.

Everything is worked out in whole numbers, on a logarithmic scale of light. Highlights and shadows get
the same care, and pushing a roll is an addition.

The loops that matter are written in ARM assembly and arranged around the processor's cache. Each has a
plain C version that the tests hold it to, bit for bit. A print from the camera and one made with the
same raw on a computer are identical, byte for byte.

## Cleaning up

It happens on the raw's own numbers, before the film and its grain.

- **Hot pixels** stand out from every neighbor of their color, and the pixels next to them know nothing
  of it. A star is softer than that and stays.
- **Specks of color** at a high ISO: the small copy has a quarter of the noise, so it knows what the colors
  have to be. What is off by no more than noise would be is put right. What is off by more is something
  small and colorful, and stays.
- **Noise in the brightness** stays. Under grain nobody can tell them apart, and taking it out takes
  detail along.

## Speed

**Nobody has measured it on a camera yet.** These numbers are counted: the real program, instruction by
instruction, with what is known of the processor, its caches and the card. They can be off by a third. The time for
reading the raw and writing the print is in them.

| | |
|---|---|
| Photo on another film | a few hundredths of a second |
| A full-size print, 6720 x 4480, from RAW | about 28 seconds |
| The same from C-RAW | about 55 |
| Half size, 3360 x 2240, from RAW; from C-RAW | about 20; 48 |
| A third, 2240 x 1493, from RAW; from C-RAW | about 18; 45 |
| A print for the phone, 1620 x 1080 | about 5 |
| A roll of 36 at full size | about 17 minutes |

M-Film's largest print on a real EOS R has 3360 x 2240 dots, a quarter of that, and takes 42 to 51
seconds, says [its author](https://github.com/rizmarino/mfilm-canon-film-simulation-eosr/blob/eosr/docs/eos-r.md).

## On the camera's side

- **Closed,** Filmback is a note taken when a button is pressed, and one look a second at whether there is
  a new photo.
- **Open,** there are two tasks. One watches over the page, the buttons and the way back. The other
  borrows 16 MB of the memory that Canon keeps for photos, for as long as nobody takes one, and does all
  the work there: it draws the page, makes the pictures and develops.
- **The shutter wins.** Canon gets every press of it at once. Then the memory goes back, and the
  picture and the buttons. Neither waits for the other. If one of the tasks ever hung, the camera would
  get its picture and its buttons back without it, after six seconds.
- **The pages** are drawn in memory, shapes and letters as outlines, for 1024 x 682 dots, which is what the
  display has. Magic Lantern's way to the display has 720 x 480, so that is what you see for now. *Sharp
  pages* under *Help and report* tries the rest of the way.
- **The cartridges** are labels rolled round a cylinder, with light from the left. The ones that come with
  Filmback are drawn ahead, by the same code.

[What is known about the camera](eos-r.md) has the addresses and habits.
