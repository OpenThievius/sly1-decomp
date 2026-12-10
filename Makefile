# SPDX-License-Identifier: CC0-1.0
# Build the game from the repository and your compiler (README.md, docs/BUILDING.md).
#
#   make                build/SCUS_971.98: compiles what changed, links it in retail's layout
#   make VERSION=eu     build/eu/SCES_509.17, the PAL version, the same way
#   make check          the source checks and the unit tests; no disc and no compiler needed
#   make clean          removes build/
#
# The build needs the compiler linked as `toolchain` (and `wibo`, or another runner) at the
# root, GNU binutils for mips (MIPS_PREFIX, default mips-linux-gnu-) and Python 3. tools/build.py
# decides what to compile again, so `make` always runs it. The matching build, which rebuilds
# retail's executable byte for byte from your disc, is separate: matching/README.md.

PYTHON ?= python3
JOBS ?= $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
VERSION ?= us

.PHONY: all check clean

all:
	$(PYTHON) tools/build.py -j $(JOBS) --version $(VERSION)

check:
	$(PYTHON) tools/headers.py check
	$(PYTHON) tools/modern_check.py --check
	$(PYTHON) -m unittest discover -s tests
	$(PYTHON) tests/check_repository.py

clean:
	rm -rf build
