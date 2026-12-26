<h1 align="center">Filmback for the EOS R</h1>

<p align="center">
Turns the Canon EOS R into a film camera.<br>
Load a film, shoot raw at full speed, develop the whole roll in the camera.<br>
Every print is a full-size JPEG, 6720 x 4480, made from the raw.
</p>

**This is being built. There is nothing to install yet, and none of it has run in
a real EOS R.** The film engine works on a computer: it opens RAW and C-RAW files
of the R and prints them on 21 films.

It is the sister of [Filmback for the first EOS 5D](https://github.com/au12/Filmback-5DC),
with the same films and the same idea of a roll, and with screens drawn for the
R's sharper display. It will run as a module of [Magic Lantern](https://www.magiclantern.fm).

## Try the engine

```
cc -O3 -std=gnu11 -fno-strict-aliasing -Iengine -o fbdev tools/fbdev.c engine/*.c -lm
./fbdev films/PORTR400.FLM IMG_0001.CR3 print.jpg
```

## License

GPL-2.0-or-later. The film recipes in `films/` are CC BY-SA 4.0. The names of
films and cameras belong to their owners, none of whom has anything to do with
this.
