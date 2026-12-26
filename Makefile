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

.PHONY: all host test clean
all: host

$(B)/%/: ; @mkdir -p $@

host: $(B)/fbdev

$(B)/fbdev: tools/fbdev.c $(ENGINE) $(ENGH) | $(B)/obj/
	$(HOSTCC) -O3 -Iengine -o $@ tools/fbdev.c $(ENGINE) -lm
$(B)/fbdev-san: tools/fbdev.c $(ENGINE) $(ENGH) | $(B)/obj/
	$(HOSTCC) -O1 -fsanitize=address,undefined -fno-sanitize-recover=undefined -Iengine -o $@ tools/fbdev.c $(ENGINE) -lm
$(B)/fbdev-arm: tools/fbdev.c $(ENGINE) $(ENGASM) $(ENGH) | $(B)/obj/
	$(QEMUCC) -O3 -Iengine -o $@ tools/fbdev.c $(ENGINE) $(ENGASM) -lm
$(B)/armtest: tests/armtest.c $(ENGINE) $(ENGASM) $(ENGH) | $(B)/obj/
	$(QEMUCC) -O2 -Iengine -o $@ tests/armtest.c $(ENGINE) $(ENGASM) -lm

test: $(B)/fbdev $(B)/fbdev-san $(B)/fbdev-arm $(B)/armtest
	qemu-arm $(B)/armtest 20000

clean:
	rm -rf $(B)
