# SPDX-License-Identifier: CC0-1.0
# Build the game from this repository and your compiler (README.md, docs/BUILDING.md).
#
#   make                build/us/SCUS_971.98, the NTSC-U version
#   make VERSION=eu     build/eu/SCES_509.17, the PAL version
#   make check          the source checks and the unit tests; no compiler needed
#   make clean          removes build/
#
# The build needs the compilers (SLY1_TOOLCHAIN, or a `toolchain` link at the root, with `wibo`
# or another runner for Windows ones: docs/TOOLCHAIN.md), GNU binutils for mips (MIPS_PREFIX,
# default mips-linux-gnu-) and Python 3.

PYTHON ?= python3
COMPILE ?= $(PYTHON) tools/compile.py
MIPS_PREFIX ?= mips-linux-gnu-
AS := $(MIPS_PREFIX)as
LD := $(MIPS_PREFIX)ld
VERSION ?= us

ifeq ($(VERSION),us)
TARGET := SCUS_971.98
DEFINES :=
else ifeq ($(VERSION),eu)
TARGET := SCES_509.17
DEFINES := -D VERSION_EU
else
$(error VERSION is us or eu)
endif

BUILD ?= build/$(VERSION)
SOURCES := $(shell grep -v '^[[:punct:]]' link/$(VERSION).txt)
OBJECTS := $(SOURCES:%=$(BUILD)/%.o)
ASFLAGS := -EL -march=r5900 -mabi=eabi -G0 -no-pad-sections -I include

.PHONY: all check clean
.SUFFIXES:
.DELETE_ON_ERROR:

all: $(BUILD)/$(TARGET)
	@echo "built: $<"

$(BUILD)/%.cpp.o: %.cpp config/cflags.tsv
	$(COMPILE) $< $@ $(DEFINES)

$(BUILD)/%.c.o: %.c config/cflags.tsv
	$(COMPILE) $< $@ $(DEFINES)

$(BUILD)/%.s.o: %.s
	@mkdir -p $(@D)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/src/vu/section.vsm.o: $(wildcard src/vu/*.vsm)
	@mkdir -p $(@D)
	$(PYTHON) tools/vu.py asm src/vu/section.vsm --version $(VERSION) -o $(@:.o=.bin) --gas $(@:.o=.s)
	$(AS) $(ASFLAGS) $(@:.o=.s) -o $@

# The constructor, destructor and frame-information lists the start-up code walks.
C_SOURCES := $(filter %.c %.cpp,$(SOURCES))
$(BUILD)/constructors.s: $(C_SOURCES:%=$(BUILD)/%.o) tools/constructors.py
	$(PYTHON) tools/constructors.py -o $@ --sources $(C_SOURCES) --objects $(C_SOURCES:%=$(BUILD)/%.o)

$(BUILD)/constructors.o: $(BUILD)/constructors.s
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJECTS) $(BUILD)/constructors.o link/$(VERSION).txt $(wildcard link/*.ld)
	$(LD) -EL -L link -T link/sly1.ld -Map $(BUILD)/$(TARGET).map -o $@ $(OBJECTS) $(BUILD)/constructors.o

$(BUILD)/$(TARGET): $(BUILD)/$(TARGET).elf tools/checksums.py
	$(PYTHON) tools/checksums.py $< $@

check:
	$(PYTHON) tools/headers.py check
	$(PYTHON) tools/modern_check.py --check
	$(PYTHON) -m unittest discover -s tests
	$(PYTHON) tests/check_repository.py

clean:
	rm -rf build

-include $(OBJECTS:.o=.d)
