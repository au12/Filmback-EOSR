/* Does the engine in the browser make the same prints as the camera's?
 *     node web/test.mjs print LAB PHOTO.CR3 FILM.FLM PRINT.JPG SEED [EV WB EVEN STAMP SIZE]
 *     node web/test.mjs camera LAB FILM.FLM OUT PHOTO.CR3...
 * LAB is what web/lab.sh makes. PRINT.JPG comes from fbdev, which the tests hold to the camera,
 * dot for dot. camera: loads the film, takes the photos and develops them, as somebody does it
 * with the buttons; the prints go to OUT. Everything about the page is tested where the page
 * is, in https://github.com/au12/Filmback, lab/.
 * GPL-2.0-or-later. Part of Filmback. */
import { readFileSync, writeFileSync } from "node:fs";
const [, , what, lab, ...rest] = process.argv;
const { instance: { exports: core } } = await WebAssembly.instantiate(readFileSync(lab + "/engine.wasm"), { page: { now: () => performance.now(), rest() {} } });
const mem = () => new Uint8Array(core.memory.buffer), text = (at) => { const m = mem(); let e = at; while (m[e]) e++; return Buffer.from(m.subarray(at, e)).toString(); };
const put = (b) => { const at = core.lab_room(b.length + 1); mem().set(b, at); mem()[at + b.length] = 0; return at; };
/* the picture: from the start-of-scan on. In front of it are the notes. */
const scan = (b) => Buffer.from(b).subarray(Buffer.from(b).lastIndexOf(Buffer.from([0xFF, 0xDA])));
let bad = 0; const check = (ok, name, more = "") => { if (!ok) { bad++; console.log("  FAILED:", name, more); } };

if (what === "print") {
  const [raw, film, print, seed, ev = 0, wb = 0, even = 0, stamp = 0, size = 0] = rest, b = readFileSync(raw), f = readFileSync(film), want = readFileSync(print);
  const self = JSON.parse(readFileSync(lab + "/camera.json")), side = 240;
  check(core.lab_api() === self.api && self.sizes.every((s, i) => core.lab_wide(i) === s.w && Math.round(s.w * 2 / 3) === s.h) && !core.lab_wide(self.sizes.length), "what it says about itself");
  check(self.models.some((m) => b.subarray(0, 65536).includes(m + "\0")), "it knows its own raws");
  check(core.lab_film(put(f), f.length) === 0, "it reads the film");
  core.lab_opts(+ev, +wb, +even, 0, 0, +stamp, +size);
  const at = put(b), room = core.lab_print_room(+size), out = core.lab_room(room), n = core.lab_develop(at, b.length, out, room, 92, +seed);
  check(n > 0 && scan(mem().slice(out, out + n)).equals(scan(want)), "the same print", [n, want.length]);
  const small = core.lab_room(side * side * 4);
  check(core.lab_look(at, b.length, small, side) === 0 && Math.max(core.lab_looked_w(), core.lab_looked_h()) === side && /^20\d\d:\d\d:\d\d \d\d:\d\d:\d\d$/.test(text(core.lab_date())), "a small one, and when it was taken");
  check(core.lab_seed(101, 4, 0) === 101 * 10000 + 4, "the camera's own grain for each photo");
}

if (what === "camera") {
  const [film, out, ...photos] = rest, SET = 7, file = (name, b) => core.cam_file(put(Buffer.from(name)), put(b), b.length);
  const settle = (most = 4000) => { let quiet = 0; while (most-- && quiet < 30) quiet = core.cam_round() ? 0 : quiet + 1; };
  const key = (k) => { core.cam_key(k, 0, 0); settle(); };
  file("B:/FILMBACK/FILMS/YOURFILM.FLM", readFileSync(film)); file("B:/FILMBACK/SAMPLE.NEG", readFileSync(lab + "/raw/SAMPLE.NEG"));
  core.cam_on((26 << 9) | (12 << 5) | 27); core.cam_open(0); settle();
  key(SET); if (core.cam_is_open()) { core.cam_close(); settle(); }
  for (const p of photos) { const b = readFileSync(p); core.cam_shoot(put(b), b.length); }
  check(core.cam_frame() === photos.length && core.cam_frames() === 36, "a film is in, and the photos are on it", [core.cam_frame(), core.cam_frames()]);
  core.cam_open(0); settle();
  let names = []; for (let tries = 0; tries < 4 && names.length < photos.length; tries++) { key(SET); settle(100000); names = []; for (let n = 0; text(core.cam_print(n)); n++) names.push(text(core.cam_print(n))); }
  check(names.length === photos.length, "every photo has a print", names);
  for (const name of names) { const p = put(Buffer.from(name)), size = core.cam_size(p), at = core.lab_room(size), got = core.cam_read(p, at, size); check(got === size, name); writeFileSync(`${out}/${name.split("/").pop()}`, mem().slice(at, at + size)); }
  console.log(text(core.cam_film()), names.join(" "));
}
process.exit(bad ? 1 : 0);
