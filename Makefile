# Filmback for the EOS R.
#
#     make host       the programs for the computer
#     make test       everything that can be tested without a camera
#
# Needs gcc, arm-none-eabi-gcc, arm-linux-gnueabihf-gcc, qemu-arm and python3; the
# tests also need numpy and pillow. GPL-2.0-or-later.

B       := build
PY      := python3

# -fno-strict-aliasing: the engine looks at pairs of samples as words
HOSTCC  := gcc -g -std=gnu11 -fno-strict-aliasing -ffp-contract=off -Wall -Wextra
# the same code as on the camera, as programs that qemu-arm runs
QEMUCC  := arm-linux-gnueabihf-gcc -static -marm -march=armv7-a -mfpu=vfpv3-d16 -std=gnu11 -fno-strict-aliasing -ffp-contract=off -Wall -Wextra

ENGINE  := $(wildcard engine/*.c)
ENGASM  := $(wildcard engine/arm/*.S)
ENGH    := $(wildcard engine/*.h)
APP     := $(wildcard app/*.c app/pages/*.c)
APPH    := $(wildcard app/*.h)
DRAW    := app/can.c app/draw.c app/letters.c app/lib.c
VER     := -DVERSION='"$(shell cat VERSION)"'

.PHONY: all host test clean
all: host

$(B)/%/: ; @mkdir -p $@

host: $(B)/fbdev $(B)/desk $(B)/mkpack $(B)/mkcr3

$(B)/fbdev: tools/fbdev.c $(ENGINE) $(ENGH) | $(B)/obj/
	$(HOSTCC) -O3 -Iengine -o $@ tools/fbdev.c $(ENGINE) -lm
$(B)/fbdev-san: tools/fbdev.c $(ENGINE) $(ENGH) | $(B)/obj/
	$(HOSTCC) -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -Iengine -o $@ tools/fbdev.c $(ENGINE) -lm
$(B)/fbdev-arm: tools/fbdev.c $(ENGINE) $(ENGASM) $(ENGH) | $(B)/obj/
	$(QEMUCC) -O3 -Iengine -o $@ tools/fbdev.c $(ENGINE) $(ENGASM) -lm
$(B)/armtest: tests/armtest.c $(ENGINE) $(ENGASM) $(ENGH) | $(B)/obj/
	$(QEMUCC) -O2 -Iengine -o $@ tests/armtest.c $(ENGINE) $(ENGASM) -lm

# Filmback itself, as a program: its pages as pictures, see tools/desk.c
$(B)/desk: tools/desk.c $(APP) $(APPH) $(ENGINE) $(ENGH) VERSION | $(B)/obj/
	$(HOSTCC) -O2 $(VER) -o $@ tools/desk.c $(APP) $(ENGINE) -lm
$(B)/desk-san: tools/desk.c $(APP) $(APPH) $(ENGINE) $(ENGH) VERSION | $(B)/obj/
	$(HOSTCC) -O1 -Wno-format-truncation -fsanitize=address,undefined -fno-sanitize-recover=undefined $(VER) -o $@ tools/desk.c $(APP) $(ENGINE) -lm
# the drawings and tables that go on the card
$(B)/mkpack: tools/mkpack.c $(DRAW) $(APPH) $(ENGINE) $(ENGH) VERSION | $(B)/obj/
	$(HOSTCC) -O2 $(VER) -o $@ tools/mkpack.c $(DRAW) $(ENGINE) -lm
# an EOS R raw from any picture, for the tests and the screenshots
$(B)/mkcr3: tools/mkcr3.c | $(B)/obj/
	$(HOSTCC) -O3 -fopenmp -o $@ tools/mkcr3.c -lm

test: $(B)/fbdev $(B)/fbdev-san $(B)/fbdev-arm $(B)/armtest
	qemu-arm $(B)/armtest 20000

clean:
	rm -rf $(B)
