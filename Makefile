# Filmback for the EOS R.
#
#     make host       the programs for the computer
#     make camera     the module for the camera, build/filmback.mo
#     make test       everything that can be tested without a camera
#
# Needs gcc, arm-none-eabi-gcc, arm-linux-gnueabihf-gcc, qemu-arm and python3; the
# tests also need numpy and pillow. The module needs the source of Magic Lantern for the
# EOS R as well, see ml/CORE. GPL-2.0-or-later.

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

.PHONY: all host camera test clean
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

# ---- the module. ML is where the source of Magic Lantern is: of its files only headers are used.
ML      ?= ../magiclantern-eosr
ARM     ?= arm-none-eabi-
CAM     := $(B)/cam
ARMCC   := $(ARM)gcc -march=armv5te -mlong-calls -fno-common -fno-strict-aliasing -ffp-contract=off -std=gnu11 -Wall -Wextra -fstack-usage $(VER)
# as its own modules are compiled
MLCC    := $(ARMCC) -Os -D__ARM__ -nostdlib -fomit-frame-pointer -fno-builtin-printf -DCONFIG_MAGICLANTERN=1 -DCONFIG_DEBUGMSG= -DMODULE -DMODULE_NAME=filmback -I$(CAM) -isystem $(ML)/include -isystem $(ML)/src
CAMOBJ  := $(patsubst %.c,$(CAM)/%.o,$(ENGINE) $(APP) $(wildcard ml/*.c)) $(patsubst %.S,$(CAM)/%.o,$(ENGASM))

# what runs for every dot of a print is to be quick, the rest small
ONCE    := bake cr3 exif film grain stamp
$(CAM)/engine/%.o: engine/%.c $(ENGH)
	@mkdir -p $(@D)
	$(ARMCC) $(if $(filter $*,$(ONCE)),-Os,-O3) -c -o $@ $<
$(CAM)/engine/arm/%.o: engine/arm/%.S
	@mkdir -p $(@D)
	$(ARM)gcc -march=armv5te -c -o $@ $<
$(CAM)/app/%.o: app/%.c $(APPH) $(ENGH) VERSION
	@mkdir -p $(@D)
	$(ARMCC) -Os -c -o $@ $<
$(CAM)/ml/%.o: ml/%.c ml/ml.h $(APPH) $(ENGH) VERSION $(CAM)/build/module_strings.h
	@mkdir -p $(@D)
	$(MLCC) -c -o $@ $<
# what Magic Lantern's menu says about it
$(CAM)/build/module_strings.h: tools/strings.py VERSION
	@mkdir -p $(@D)
	$(PY) tools/strings.py > $@
# All names but the module's own stay inside: hundreds of them could be another module's as well.
$(B)/filmback.mo: $(CAMOBJ)
	$(ARM)ld -r -o $(CAM)/all.o $^
	$(ARM)objcopy -w --keep-global-symbol='__module_*' $(CAM)/all.o $(CAM)/one.o
	$(ARM)strip --strip-debug --strip-unneeded --discard-all -o $@ $(CAM)/one.o
camera: $(B)/filmback.mo

test: $(B)/fbdev $(B)/fbdev-san $(B)/fbdev-arm $(B)/armtest
	qemu-arm $(B)/armtest 20000

clean:
	rm -rf $(B)
