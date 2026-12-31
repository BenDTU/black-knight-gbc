# Needs sdcc (which provides sdasgb/sdldgb) and Python 3 with Pillow.
PYTHON ?= python3
SDCC ?= sdcc
ASM ?= sdasgb

BUILD := build
ROM := ravenkeep.gbc
CFLAGS := -msm83 --disable-warning 182 --opt-code-speed --max-allocs-per-node 20000 -Isrc -I$(BUILD)
OBJS := $(addprefix $(BUILD)/,crt0.rel main.rel physics.rel rules.rel sound.rel gen.rel)

all: $(ROM) docs/ravenkeep.gbc

# the copy the browser version (GitHub Pages, served from docs/) loads
docs/ravenkeep.gbc: $(ROM)
	cp $< $@

$(BUILD)/gen.h $(BUILD)/gen.c: tools/gen.py
	$(PYTHON) tools/gen.py $(BUILD)

$(BUILD)/crt0.rel: src/crt0.s | $(BUILD)/gen.h
	$(ASM) -plosgff -o $@ $<

$(BUILD)/%.rel: src/%.c src/game.h src/hw.h $(BUILD)/gen.h
	$(SDCC) $(CFLAGS) -c -o $@ $<

$(BUILD)/gen.rel: $(BUILD)/gen.c $(BUILD)/gen.h
	$(SDCC) $(CFLAGS) -c -o $@ $<

$(BUILD)/ravenkeep.ihx: $(OBJS)
	$(SDCC) -msm83 --no-std-crt0 --code-loc 0x0200 --data-loc 0xC0A0 -Wl-j -o $@ $(OBJS)

$(ROM): $(BUILD)/ravenkeep.ihx tools/mkrom.py
	$(PYTHON) tools/mkrom.py $< $(BUILD) $@

clean:
	rm -rf $(BUILD) $(ROM)

.PHONY: all clean test

# needs PyBoy (pip install pyboy)
test: $(ROM)
	$(PYTHON) tests/test_game.py
