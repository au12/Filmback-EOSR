# Film Lab

A web page that develops your raws with the camera's own engine, makes films, and has an EOS R on it to try. There is one for all cameras, in [au12/Filmback](https://github.com/au12/Filmback/blob/main/docs/film-lab.md): how to open it, what it does and what it can't.

## What this repository brings to it

`make lab` puts into `build/lab`:

| | |
|---|---|
| `engine.wasm` | this Filmback, built for a browser: `engine/`, `app/`, and `web/lab.c`, `cam.c` and `mem.c` in the place of the camera |
| `camera.json` | what the page says about the EOS R, and what its prints can be |
| `body.js`, `screen.js`, `screen.css` | the camera to try: its body, its buttons, its display |
| `raw/`, `view/` | photos to take with it |

The Film Lab uses the commit that it names in its `lab/cameras.json`, and tests the prints against `fbdev` before it goes online. A change here shows there once somebody takes it over.

`web/lab.c` says at the top which calls the page may make. The 5D's has the same ones.

`make test-web` tries the engine and the camera without the page.
