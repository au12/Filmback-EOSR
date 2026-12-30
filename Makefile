# Filmback for the EOS R.
#
#     make host       the programs for the computer
#     make camera     the module for the camera, build/filmback.mo
#     make card       what goes into the folder FILMBACK on the card
#     make vr         the virtual EOS R, and that module linked for it
#     make lab        what this camera brings to the Film Lab of all cameras, build/lab
#     make zip        what gets published
#     make test       everything that can be tested without a camera
#     make screens    the pictures of the screens in docs/; make samples: those of the films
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

.PHONY: all host camera card raws vr test clean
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

# ---- what goes into FILMBACK on the card
FILMS   := $(wildcard films/*.FLM) films/ORDER.TXT
card: $(B)/card/FILMBACK/FILMS.PAK $(B)/card/FILMBACK/SAMPLE.NEG $(B)/card/FILMBACK/VERSION.TXT
# for the card programs on a phone or a computer; the camera doesn't read it
$(B)/card/FILMBACK/VERSION.TXT: FORCE $(B)/card/FILMBACK/FILMS.PAK
	$(PY) tools/release.py about Filmback-EOSR R 1.8.0 "$(shell sed -n 3p ml/CORE) $(shell sed -n 2p ml/CORE)" > $@
$(B)/card/FILMBACK/FILMS.PAK: $(B)/mkpack $(FILMS)
	@rm -rf $(B)/card/FILMBACK/FILMS; mkdir -p $(B)/card/FILMBACK/FILMS $(B)/card/DCIM
	cp $(FILMS) $(B)/card/FILMBACK/FILMS/
	$(B)/mkpack films $@
$(B)/sample.CR3: docs/photos/cat.jpg $(B)/mkcr3
	$(PY) -c "from PIL import Image; Image.open('$<').convert('RGB').save('$(B)/sample.ppm')"
	$(B)/mkcr3 $(B)/sample.ppm $@ --size 2100 1400
$(B)/card/FILMBACK/SAMPLE.NEG: $(B)/sample.CR3 $(B)/mkpack
	@mkdir -p $(@D)
	$(B)/mkpack --sample $< $@
raws: $(B)/mkcr3 | $(B)/raws/
	$(PY) tests/raws.py $(B)/raws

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
$(B)/filmback.mo: $(CAMOBJ) tools/one.ld
	$(ARM)ld -r -T tools/one.ld -o $(CAM)/all.o $(CAMOBJ)
	$(ARM)objcopy -w --keep-global-symbol='__module_*' $(CAM)/all.o $(CAM)/one.o
	$(ARM)strip --strip-debug --strip-unneeded --discard-all -o $@ $(CAM)/one.o
camera: $(B)/filmback.mo

# ---- the virtual EOS R: the module as it is on the card, linked by Magic Lantern's own linker.
# Needs a built Magic Lantern in ML.
SYM     := $(ML)/platform/R.180/build/R_180.sym
TCCX    := $(ML)/platform/R.180/build/tcc/libtccx.o
VRH     := vr/vr.h vr/cpu.h
$(B)/vr/ml: FORCE | $(B)/vr/
	@echo '$(abspath $(ML))' | cmp -s - $@ || echo '$(abspath $(ML))' > $@
FORCE:
$(B)/vr/link: vr/link.c $(B)/vr/ml
	$(ARM)gcc -march=armv5te -O1 -w -I$(ML)/tcc -Wl,-Ttext-segment=0x10000000 -o $@ $< $(TCCX) --specs=rdimon.specs -lc -lrdimon -lm
$(B)/vr/filmback.nm: $(B)/filmback.mo $(B)/vr/link vr/names.py
	qemu-arm -B 0x100000000 -cpu cortex-a9 $(B)/vr/link $(SYM) $(B)/vr/filmback $(B)/filmback.mo | tail -1
	$(PY) vr/names.py $(CAM)/one.o $(B)/vr/filmback > $@.new && mv $@.new $@
$(B)/vr/vr: vr/main.c vr/os.c vr/canon.c vr/card.c vr/cpu.c $(VRH) $(B)/vr/ml
	gcc -O3 -g -std=gnu11 -Wall -Wextra -DSYM='"$(abspath $(SYM))"' -o $@ $(filter %.c,$^) -lm
vr: $(B)/vr/vr $(B)/vr/filmback.nm

# ---- what this camera brings to the Film Lab of all cameras, in au12/Filmback
lab: card host
	sh web/lab.sh $(B)/lab

# ---- what gets published: Filmback, and the Magic Lantern it runs on, as its author's makefile packs it
NAME    := Filmback-EOSR-$(shell cat VERSION)
CORE    ?= $(ML)/platform/R.180/build/magiclantern.zip
zip: card camera
	rm -rf $(B)/$(NAME) $(B)/$(NAME).zip && mkdir -p $(B)/$(NAME)/card
	cd $(B)/$(NAME)/card && unzip -q $(abspath $(CORE)) autoexec.bin 'ML/*'
	mkdir -p $(B)/$(NAME)/card/ML/SETTINGS && cp $(B)/filmback.mo $(B)/$(NAME)/card/ML/modules/
	: > $(B)/$(NAME)/card/ML/SETTINGS/filmback.en
	cp -r $(B)/card/FILMBACK $(B)/$(NAME)/card/
	cp install/READ-ME-FIRST.txt install/prepare-card.sh LICENSE $(B)/$(NAME)/
	sed 1d ml/CORE | tr '\n' ' ' | sed 's|^|autoexec.bin and ML/ are Magic Lantern, GPL 2 or later: $(shell head -1 ml/CORE) |' > $(B)/$(NAME)/SOURCES.txt
	printf "\nFILMBACK/ and ML/modules/filmback.mo are Filmback, GPL 2 or later: https://github.com/au12/Filmback-EOSR\n" >> $(B)/$(NAME)/SOURCES.txt
	cp docs/OFL.txt $(B)/$(NAME)/LICENSE-letters.txt
	cp films/LICENSE.md $(B)/$(NAME)/LICENSE-films.md
	cp films/SHIPPED.TXT $(B)/$(NAME)/films-known.txt
	chmod +x $(B)/$(NAME)/prepare-card.sh
	cd $(B) && find $(NAME) -type f | sort | zip -q -X $(NAME).zip -@
	$(PY) tools/release.py check $(B)/$(NAME).zip
	@echo "$(B)/$(NAME).zip"

# ---- the tests. Each part stands for itself: make -j4 test
TESTS   := engine films crx walk web card opening rolls trouble
.PHONY: $(addprefix test-,$(TESTS)) lab zip screens samples
test: $(addprefix test-,$(TESTS))
test-engine: $(B)/armtest
	qemu-arm $(B)/armtest 20000
test-films: host
	$(PY) tools/films.py test
test-crx: host $(B)/fbdev-san $(B)/fbdev-arm raws
	$(PY) tests/crx.py
test-walk: host card raws
	$(PY) tests/walk.py 100
	$(PY) tests/kept.py
test-web: host card raws
	$(PY) tests/web.py
test-card:
	$(PY) tests/card.py
test-opening test-rolls test-trouble: test-%: vr host card raws
	$(PY) tests/$*.py

# ---- the pictures in docs/
screens: vr host card
	$(PY) tools/screens.py $(ONLY)
samples: host
	$(PY) tools/screens.py samples

clean:
	rm -rf $(B)
