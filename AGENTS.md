# Working on Filmback for the EOS R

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
