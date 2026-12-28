# Why it is the way it is

Five designers argued this out in three rounds before anything was built: one for the look, one for the
hands, one for the engine, one for the camera, and one whose job was to find fault. Where they didn't
agree they drew it and measured it, and then voted. This is what came out, with the reasons, so that
nobody has to have the same argument again. Adam can change any of it.

## What it looks like

| Decided | Because |
|---|---|
| Black ground, warm white letters, one color: the film's | The film is the interface: its cartridge, the strip that comes out of it, your photos on that. Nothing else should have a color |
| *On film it waits. With a white paper border it is printed* | One rule that explains every picture on every page without a word |
| Letters in four sizes, never smaller than 32 of 1024 | The display is read at arm's length and in the sun. M-Film's smallest are half of that |
| One filled button on a page, in the film's color. It is what SET does | Nobody has to learn which button does what. It moves with the dial |
| Photos in color on their film, from the raw, not the camera's little JPEG | They show what the print will be. It costs less than a second a photo, once |
| The shelf is one page: your photo, the film's name, the length, *Load* | On the 5D it is three steps. You choose a film by looking at it, not by reading about it |
| First the kind of film, then only those on the shelf | Adam's wish, after a day with it in his camera: 35 cartridges in a row are too many. A film's kind is what somebody knows before anything else. Empty kinds don't show, and with one kind only there is no such page |
| All films of a kind side by side, with INFO | The question at the shelf is "which one?", and that answers it |
| No sound, no fades | They cost time, and the shutter has to win at any moment |
| Drawn for 1024 x 682, shown in 720 x 480 for now | What the display could do has never been tried from here. It is behind a switch, and when it works on a real one, every page is sharp at once |

## What makes it quick

| Decided | Because |
|---|---|
| Only what has changed is drawn. A page is gone through once to note what is where, then once more for the parts that differ | Adam's camera felt slow: each press, and each photo that came up, drew all of the page. The pages are still written as if they were drawn whole, and a test compares the two after every press |
| The first page's pictures are kept on the card, in `HOME.DAT` | They are what it mostly shows again, and all memory goes back to Canon in between. Nothing depends on that file |
| A soft photo first, the sharp one when it is there | Unpacking takes most of a second. The small photos for the contact sheet are there already |
| A raw is unpacked once, for every size that is wanted, and the last photo larger than that | Unpacking is what takes the time, not making one more size of it |

## What the hands do

| Decided | Because |
|---|---|
| Trash opens and closes, from anywhere | One button to know. It has no other use while the scene is on the display |
| The shutter button always wins | It is a camera |
| Everything by touch, and everything without | Gloves, the finder, and a dirty display |
| Loading a film in the middle of a roll begins a new roll | A photo never changes its film without being asked. The 5D changes the whole roll; here that is *Another film* on the contact sheet |
| *Develop* at 14 of 36 opens the contact sheet, and the roll goes on afterwards | With a full roll it is one press. With a roll that isn't full it may be a slip, so it takes one more |
| The contact sheet is a place, not a setting | On the 5D it can be switched on. Here it is where a tap on the film leads, and it is never in the way |
| *Print this one* | One photo to show, now, without ending the roll |
| A full roll says so in a small plate, and counts there | Adam wants it to develop by itself. The plate leaves the scene to be seen, and any button sends it away |
| It only counts down if the camera would stay on for all of it | Falling asleep in the middle, every time, would be worse than waiting |
| The number after a photo stays for two seconds, once the photo is saved | It answers "did that count?", and is gone before the next one |

## What it is made of

| Decided | Because |
|---|---|
| A module of Magic Lantern, not a program of its own as on the 5D | On the R nobody has started anything else. It brings the start-up, the buttons and the card, and others can go on using it |
| Its core unchanged: v5.130, built with the compiler that reproduces the author's last published version | Whatever goes wrong in there is known to its author, and can be looked up |
| **A new engine for the sensor and the processor, with the 5D's film math** | The raw is another format with other noise, and the processor another one. The films had to stay the same, so the recipes, the tables, the curves, the grain and the glow are the same idea in the same numbers |
| Our own decoder for CR3, RAW and C-RAW | Canon's is quicker, but it took M-Film's author many versions to get it right, and it isn't known how to have it take C-RAW. Ours runs on a computer as well, so tests and the Film Lab have it |
| 16 MB lent by Canon, only while it is open | A photo needs that memory more than we do |
| Three print sizes: full, half, and 1620 x 1080 for the phone | Half takes 20 seconds to the full print's 28, with fewer specks of color. No more than that, because all of the raw has to be unpacked anyway; from C-RAW it is 48 to 55 |
| Everything saved in two files, written in turn | A battery can go at any moment |
| Films made ready on a computer, in one file | Half a second each in the camera otherwise |

## Tried and left out

- **A page for the full roll,** as on the 5D. It hides the scene, and on the R there is always a scene.
- **Winding on, a mirror that closes, finder digits.** M-Film has them, and they are charming. They stand
  between a photo and the next one.
- **Changing ISO, white balance or picture style with the film,** as M-Film does. They stay in the camera
  when Filmback is gone.
- **Canon's decoder.** Perhaps later, for a quicker C-RAW. It isn't needed.
- **Prints of a third of the size.** 18 seconds, only two less than half size.
- **For half size, the nearest red, green and blue for each dot.** Quick, but fine stripes turned pink
  and green. **And all colors made as on a full print, then put together:** clean, but 24 seconds. `engine/less.c`
  has the third way, which is as clean and quicker.
