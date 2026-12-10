## What changed

<!-- What you matched or changed, and why. -->

## What you verified

<!-- The commands you ran and what they printed: tools/toolchain.py, make, the checks, and with your disc matching/tools/verify.py. -->

- [ ] `make check` (or `python3 -m unittest discover -s tests` and `python3 tests/check_repository.py`)
- [ ] `python3 -m unittest discover -s matching/tests -t matching/tests`
- [ ] `make` builds `build/SCUS_971.98`
- [ ] With your disc: `python3 matching/tools/verify.py` prints `MATCH` (after a change to `src/`)
- [ ] No game data, generated assembly or toolchain files in the diff
