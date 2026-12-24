# SPDX-License-Identifier: CC0-1.0
# Build the game from this repository and your compiler (README.md, docs/BUILDING.md).
#
#   make                build/us/SCUS_971.98, the NTSC-U version
#   make VERSION=eu     build/eu/SCES_509.17, the PAL version
#   make check          the source checks and the unit tests; not the game's compiler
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
# What every object depends on besides its source and headers: the flags, the compile's scripts
# and the toolchain. COMPILE_DEPS names any more files another COMPILE is made of.
OBJECT_DEPS := config/cflags.tsv tools/compile.py tools/toolchain.py $(COMPILE_DEPS) $(BUILD)/toolchain.txt

.PHONY: all check clean FORCE
.SUFFIXES:
.DELETE_ON_ERROR:

all: $(BUILD)/$(TARGET)
	@echo "built: $<"

# The assembler's own objects take their flags from this file, and GNU as is one of the programs
# toolchain.txt records.
ASSEMBLED_DEPS := Makefile $(BUILD)/toolchain.txt

# The toolchain's programs, written again only when they change. `+`: a dry run writes it too, or
# it would take every object for out of date.
$(BUILD)/toolchain.txt: FORCE
	+@$(PYTHON) tools/toolchain.py --stamp $@

$(BUILD)/%.cpp.o: %.cpp $(OBJECT_DEPS)
	$(COMPILE) $< $@ $(DEFINES)

$(BUILD)/%.c.o: %.c $(OBJECT_DEPS)
	$(COMPILE) $< $@ $(DEFINES)

$(BUILD)/%.s.o: %.s $(ASSEMBLED_DEPS)
	@mkdir -p $(@D)
	$(AS) $(ASFLAGS) --MD $(@:.o=.d) $< -o $@

$(BUILD)/src/vu/section.vsm.o: $(wildcard src/vu/*.vsm) tools/vu.py $(ASSEMBLED_DEPS)
	@mkdir -p $(@D)
	$(PYTHON) tools/vu.py asm src/vu/section.vsm --version $(VERSION) -o $(@:.o=.bin) --gas $(@:.o=.s)
	$(AS) $(ASFLAGS) $(@:.o=.s) -o $@

# The constructor, destructor and frame-information lists the start-up code walks.
C_SOURCES := $(filter %.c %.cpp,$(SOURCES))
$(BUILD)/constructors.s: $(C_SOURCES:%=$(BUILD)/%.o) link/$(VERSION).txt tools/constructors.py tools/elf.py tools/units.py
	$(PYTHON) tools/constructors.py -o $@ --version $(VERSION) --sources $(C_SOURCES) --objects $(C_SOURCES:%=$(BUILD)/%.o)

$(BUILD)/constructors.o: $(BUILD)/constructors.s $(ASSEMBLED_DEPS)
	$(AS) $(ASFLAGS) $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJECTS) $(BUILD)/constructors.o link/$(VERSION).txt $(wildcard link/*.ld)
	$(LD) -EL -L link -T link/sly1.ld -Map $(BUILD)/$(TARGET).map -o $@ $(OBJECTS) $(BUILD)/constructors.o

$(BUILD)/$(TARGET): $(BUILD)/$(TARGET).elf tools/checksums.py tools/elf.py
	$(PYTHON) tools/checksums.py $< $@

check:
	$(PYTHON) tools/modern_check.py --check
	$(PYTHON) -m unittest discover -s tests
	$(PYTHON) tests/check_repository.py

clean:
	rm -rf build

-include $(OBJECTS:.o=.d)
