#!/usr/bin/env python3
"""card.py - tries install/prepare-card.sh on memory cards that are only files.

The script runs as it is, in the shells that are here. Only the commands that reach a real
card are stand-ins: df, diskutil, sudo, umount, uname. One card is formatted FAT32 and one
exFAT, as the camera does it. Needs dosfstools and exfatprogs.

GPL-2.0-or-later. Part of Filmback.
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "..", "install", "prepare-card.sh")
bad = 0


def check(ok, what, more=""):
    global bad
    if not ok:
        bad += 1
        print("  WRONG", what, more)


def exfat_sum(b):
    s = 0
    for i, x in enumerate(b[:11 * 512]):
        if i not in (106, 107, 112):
            s = (((s & 1) << 31) + (s >> 1) + x) & 0xFFFFFFFF
    return s


STANDINS = {
    "uname": 'echo "$SYSTEM"',
    "sudo": 'exec "$@"',
    "umount": 'echo "umount $*" >> "$LOG"',
    "diskutil": '''echo "diskutil $*" >> "$LOG"
[ "$1" = info ] && printf '   File System Personality:  %s\\n   Device Location:  External\\n' "$KIND"
exit 0''',
    "df": '''f=$KIND; [ "$KIND" = FAT32 ] && f=vfat; [ "$KIND" = ExFAT ] && f=exfat
case $1 in
-PT) printf 'x\\n%s %s 9 9 %s 1%% %s\\n' "$DEVICE" "$f" "${FREE:-999999}" "$MOUNTED" ;;
*) printf 'x\\n%s 9 9 %s 1%% %s\\n' "$DEVICE" "${FREE:-999999}" "$MOUNTED" ;;
esac''',
}


class Card:
    def __init__(self, at, kind, shell, system):
        self.dir, self.shell = at, shell
        self.image, self.files, self.home = (os.path.join(at, x) for x in ("card.img", "EOS_DIGITAL", "home"))
        os.makedirs(self.files + "/DCIM/100EOS_R")
        os.makedirs(self.home)
        with open(self.files + "/DCIM/100EOS_R/IMG_0001.CR3", "wb") as f:
            f.write(b"a photo")
        with open(self.image, "wb") as f:
            f.truncate(80 << 20)
        cmd = ["mkfs.vfat", "-F", "32"] if kind == "FAT32" else ["mkfs.exfat"]
        subprocess.run([*cmd, self.image], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        os.makedirs(at + "/bin")
        for name, text in STANDINS.items():
            with open(f"{at}/bin/{name}", "w") as f:
                f.write("#!/bin/sh\n" + text + "\n")
            os.chmod(f"{at}/bin/{name}", 0o755)
        # what is in the zip, in small
        self.kit = at + "/kit"
        for name in ("autoexec.bin", "ML/modules/filmback.mo", "ML/modules/R_180.sym", "ML/modules/doom.hid", "ML/SETTINGS/filmback.en", "ML/fonts/a font.rbf", "FILMBACK/FILMS.PAK", "FILMBACK/FILMS/GOLD200.FLM"):
            os.makedirs(os.path.dirname(f"{self.kit}/card/{name}"), exist_ok=True)
            with open(f"{self.kit}/card/{name}", "wb") as f:
                f.write(b"" if name.endswith((".hid", ".en")) else os.urandom(3000))
        shutil.copy(SCRIPT, self.kit + "/prepare-card.sh")
        # two versions of a film that once came with Filmback, and one that is gone
        self.known = {n: os.urandom(500) for n in ("GOLD200.FLM", "HONEY200.FLM")}
        with open(self.kit + "/films-known.txt", "w") as f:
            for n, text in self.known.items():
                f.write(" ".join(subprocess.run(["cksum"], input=text, capture_output=True, check=True).stdout.decode().split()) + f" {n}\n")
        self.env = dict(os.environ, PATH=f"{at}/bin:{os.environ['PATH']}", SYSTEM=system, KIND=kind, DEVICE=self.image, MOUNTED=self.files, LOG=at + "/log", HOME=self.home)

    def run(self, *words, **env):
        p = subprocess.run([*self.shell, self.kit + "/prepare-card.sh", *words], env=dict(self.env, **env), capture_output=True, text=True, check=False)
        return p.returncode, p.stdout + p.stderr

    def head(self):
        with open(self.image, "rb") as f:
            return f.read(24 * 512)


def one(kind, shell, system):
    with tempfile.TemporaryDirectory() as at:
        c = Card(at, kind, shell, system)
        old = c.head()
        with open(c.image, "rb") as f:
            rest = f.read()[24 * 512:]

        # for scripts: only a FAT32 card
        rc, said = c.run("on", c.files)
        if kind == "FAT32":
            new = c.head()
            check(rc == 0 and new[496:502] == b"SCRIPT", "marked for a script", said)
            check(open(c.files + "/script.req").read() == "for DC_scriptdisk" and "EnableBootDisk()" in open(c.files + "/extend.m").read(), "the script")
        else:
            check(rc == 1 and "32 GB" in said and c.head() == old and not os.path.exists(c.files + "/extend.m"), "no script on exFAT", said)

        # Magic Lantern by itself, and Filmback added to it later
        with tempfile.TemporaryDirectory() as at2:
            m = Card(at2, kind, shell, system)
            rc, said = m.run("ml", m.files)
            here = sorted(os.path.relpath(os.path.join(d, f), m.files) for d, _, fs in os.walk(m.files) for f in fs)
            check(rc == 0 and here == ["DCIM/100EOS_R/IMG_0001.CR3", "ML/fonts/a font.rbf", "ML/modules/R_180.sym", "ML/modules/doom.hid", "autoexec.bin"], "Magic Lantern alone", said + str(here))
            check(b"BOOTDISK" in m.head() and b"EOS_DEVELOP" in m.head(), "marked for Magic Lantern alone")
            rc, said = m.run(m.files)
            check(rc == 0 and "marked already" in said and subprocess.run(["diff", "-r", m.kit + "/card", m.files], capture_output=True, text=True, check=False).stdout == f"Only in {m.files}: DCIM\n", "Filmback added to it", said)
            rc, said = m.run("ml", m.files)
            check(rc == 1 and "Filmback is on this card" in said, "Magic Lantern alone needs a card without Filmback", said)
            os.remove(m.kit + "/films-known.txt")
            shutil.rmtree(m.kit + "/card/FILMBACK")
            os.remove(m.kit + "/card/ML/modules/filmback.mo")
            os.remove(m.files + "/ML/modules/filmback.mo")
            rc, said = m.run(m.files)
            check(rc == 1 and "from Filmback's zip" in said, "a zip without Filmback says so", said)
            rc, said = m.run("ml", m.files)
            check(rc == 0, "Magic Lantern from a zip without Filmback", said)

        # Filmback
        rc, said = c.run(c.files + "/")
        new = c.head()
        check(rc == 0 and "ready" in said, "Filmback on the card", said)
        if kind == "FAT32":
            check(new[71:82] == b"EOS_DEVELOP" and new[92:100] == b"BOOTDISK", "the words")
            there = {*range(71, 82), *range(92, 100), *range(496, 502)}
        else:
            for i in (0, 6144):
                check(new[i + 0x7A:i + 0x82] == b"BOOTDISK" and new[i + 0x82:i + 0x8D] == b"EOS_DEVELOP", "the words")
                check(new[i + 5632:i + 6144] == struct.pack("<I", exfat_sum(new)) * 128, "the sum")
            there = {*range(122, 141), *range(6144 + 122, 6144 + 141), *range(5632, 6144), *range(11776, 12288)}
            check(subprocess.run(["fsck.exfat", "-n", c.image], capture_output=True, check=False).returncode == 0, "fsck finds nothing wrong")
        check(all(a == b or i in there for i, (a, b) in enumerate(zip(old, new))), "nothing else has changed")
        with open(c.image, "rb") as f:
            check(f.read()[24 * 512:] == rest, "nor behind it")
        check(subprocess.run(["diff", "-r", c.kit + "/card", c.files], capture_output=True, text=True, check=False).stdout == f"Only in {c.files}: DCIM\n", "all files are there, and no others")
        check(open(c.files + "/DCIM/100EOS_R/IMG_0001.CR3", "rb").read() == b"a photo", "the photo stays")

        # once more, as an update: settings stay, the sectors as well
        for name, text in (("ML/SETTINGS/magic.cfg", "x"), ("FILMBACK/STATE1.DAT", "rolls"), ("ML/SETTINGS/lua.en", ""), ("ML/modules/LOADING.LCK", "x")):
            with open(f"{c.files}/{name}", "w") as f:
                f.write(text)
        rc, said = c.run(c.files)
        check(rc == 0 and "marked already" in said and c.head() == new, "an update", said)
        check('"lua" is switched on' in said, "it says that another module is on", said)
        check(open(c.files + "/FILMBACK/STATE1.DAT").read() == "rolls" and not os.path.exists(c.files + "/ML/modules/LOADING.LCK"), "rolls stay")

        # films: an old version is replaced, an old film goes, and what somebody changed or made stays
        there, ours = c.files + "/FILMBACK/FILMS/", open(c.kit + "/card/FILMBACK/FILMS/GOLD200.FLM", "rb").read()
        for changed in (b"", b"GRAIN 40\n"):
            for n, text in {**c.known, "MINE.FLM": b"NAME Mine\n"}.items():
                with open(there + n, "wb") as f:
                    f.write(text + changed)
            rc, said = c.run(c.files)
            now = {n: open(there + n, "rb").read() for n in os.listdir(there)}
            check(rc == 0 and now["MINE.FLM"] == b"NAME Mine\n" + changed, "a film of one's own stays", said)
            if changed:
                check(now["GOLD200.FLM"] == c.known["GOLD200.FLM"] + changed and "HONEY200.FLM" in now and "You have changed GOLD200.FLM" in said, "a film that somebody changed stays, and it says so", said)
            else:
                check(now["GOLD200.FLM"] == ours and "HONEY200.FLM" not in now and "changed" not in said, "an old version is replaced, an old film goes", said)

        # what must not work
        rc, said = c.run("on", c.files)
        check(rc == 1 and "on this card" in said or kind != "FAT32", "no script on a card with Magic Lantern", said)
        rc, said = c.run(c.files, FREE="100")
        check(rc == 1 and "full" in said, "a full card", said)
        rc, said = c.run(c.files, MOUNTED="/")
        check(rc == 1 and "folder, not a card" in said, "a folder is no card", said)
        with open(c.image, "r+b") as f:
            f.seek(510)
            f.write(b"\0\0")
        shutil.rmtree(c.files + "/FILMBACK")
        rc, said = c.run(c.files)
        check(rc == 1 and not os.path.exists(c.files + "/FILMBACK"), "another disk: nothing is copied", said)

        # what the camera wrote
        rc, said = c.run("read", c.files)
        check(rc == 1 and "not written anything" in said, "nothing to read yet", said)
        with open(c.files + "/CAM_INFO.XML", "w") as f:
            f.write("<FirmwareVer>\n<Internal>0.7.4.0</Internal>\n")
        os.makedirs(c.files + "/FILMBACK")
        with open(c.files + "/FILMBACK/REPORT.TXT", "w") as f:
            f.write("Filmback 0\r\n\r\nSUMMARY\r\n  nothing looks wrong\r\n\r\nROLLS\r\n  1\r\n")
        rc, said = c.run("read", c.files)
        check(rc == 0 and "7.4.0. Filmback needs the older" in said and "nothing looks wrong" in said and "ROLLS" not in said, "it reads", said)
        check(any(x.startswith("filmback-report-") for x in os.listdir(c.home)), "a copy of the report")
        log = open(at + "/log").read()
        check(("unmount" in log and "eject" in log) if system == "Darwin" else "umount" in log, "it lets go of the card first", log)


if __name__ == "__main__":
    shells = [s for s in (["sh"], ["bash", "--posix"], ["busybox", "sh"], ["zsh", "--emulate", "sh"]) if shutil.which(s[0])]
    for kind_ in ("FAT32", "ExFAT"):
        for shell_ in shells:
            for system_ in ("Darwin", "Linux"):
                was = bad
                one(kind_, shell_, system_)
                print("ok    " if bad == was else "FAILED", kind_, " ".join(shell_), system_)
    sys.exit(bad > 0)
