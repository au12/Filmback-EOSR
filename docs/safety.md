# What can go wrong, and what then

The short version: Filmback never writes to Canon's firmware and never writes to the camera's
settings. Take the card out and you have the EOS R you always had. What is left is the one start-up
switch, and Canon's own command turns it on and off.

**Filmback has only been tried in one real EOS R, since 2026-12-28.** It has run many thousand times in a
[virtual one](development.md#the-virtual-eos-r), with the very file that goes on the card, linked
by Magic Lantern's own code. That one is stricter than the real camera: it stops at anything that
nobody has seen a real R do. But it is not a camera.

## What it does to the camera

| | |
|---|---|
| Canon's firmware | Never written. Filmback doesn't know a function that could |
| Canon's settings | Never changed. Filmback's own settings are a file on the card |
| The start-up switch | Not touched by Filmback. You turn it on once, with Canon's command |
| Your raws | Opened for reading only |
| The camera's own JPEGs | Never replaced, never deleted |
| Everything else | Lives in memory, and is gone when you switch off |

Everything Filmback asks of the camera, other programs have asked of a real EOS R before: Magic
Lantern itself, its Doom, M-Film. [The list](../tests/proven.txt) says who, for each. Two entries are
marked *nobody*. They are used only while *Sharp pages* is switched on under *Help and report*. It is off.

**Magic Lantern** is a larger program than Filmback, and runs all the time, also while you take
photos. Filmback comes with [v5.130 of riz's version for the EOS R](https://github.com/rizmarino/magiclantern-eosr),
unchanged. Its author calls it experimental, has tested it on one camera, and lists
[what is known to go wrong](https://github.com/rizmarino/magiclantern-eosr/blob/main/docs/eos-r/known-limitations.md):
freezes, rarely, mostly around raw video, which Filmback has nothing to do with. Taking the battery
out ends each of them. **Use an ordinary card for photos you can't take twice.**

## What happens if ...

| If | then |
|---|---|
| the card is taken out | the camera starts as a plain EOS R |
| another card is in | a plain EOS R |
| `filmback.mo` is missing or damaged | Magic Lantern alone |
| the battery was pulled, or it crashed | at the next start Magic Lantern leaves its modules out, and Filmback is one. The start after that is as always |
| Filmback hangs while it is open | after six seconds the picture and the buttons are Canon's again. The shutter works all the time |
| you press the shutter button while it develops | the camera takes the photo. Developing waits |
| the battery dies while a roll develops | that one frame is done again. The others are safe, and so are the raws |
| the battery dies while it saves its own state | there are two copies, written in turn |
| the card is full | developing stops and says so. No half print is left |
| the card stops answering | the same. The roll waits |
| a raw is damaged | it is left out and counted; the others are developed |
| Canon has little memory left | Filmback opens and says so, and asks for nothing |
| the firmware is another one | Magic Lantern checks for that before it starts, and stays away |
| the card is formatted in the camera | Filmback is gone from it. The camera is a plain EOS R with that card |
| `autoexec.bin` is deleted, but the card is still marked | the camera doesn't start with that card. Take it out, and it does |

## How it gets along with Canon

- **Closed, it is next to nothing:** a note when a button is pressed, and one look a second at
  whether there is a new photo. No task, no memory, no card.
- **Memory.** To develop, it needs 16 MB. That is a small part of what Canon keeps for photos on
  their way to the card, and Canon has a function for lending it. Filmback asks only when every
  photo is saved, and gives it back at the first touch of the shutter button. In the virtual
  camera that took a tenth of a second at the most, at 288 different moments.
- **From Canon's small memory,** the one that ends in `Err 70` when it runs out, it takes nothing at
  all while the camera runs. The program itself takes 431 KB when the camera is switched on.
  Magic Lantern chooses from where, and leaves Canon at least 512 KB of the small memory.
- **The screen** is drawn into Magic Lantern's own layer, over one of Canon's dialogs that takes the
  buttons meanwhile. Magic Lantern's menu works the same way.

## What the tests look at

All of them check that Filmback wrote only to memory of its own, asked for nothing that isn't on the
list, changed no raw and no file that it didn't make. Beyond that:

- opening, closing and the shutter at every moment, over and over
- the battery pulled while a roll develops and while something is saved
- every read, write and open of the card refused, once and again and again; a card that is full
- photos in the middle of everything
- each print byte for byte the one that a computer makes from the same raw
- damaged raws, under a memory checker

What remains is on [the first-run list](first-run.md): the things that only a real EOS R can answer.
