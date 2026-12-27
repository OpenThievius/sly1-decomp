## What changed

<!-- What you changed, and why. -->

## What you verified

<!-- The commands you ran and what they printed. -->

- [ ] `make check`
- [ ] `make` builds `build/us/SCUS_971.98` (and `make VERSION=eu` builds `build/eu/SCES_509.17`, if PAL is affected)
- [ ] If you changed `src/` (other than `src/asm/` and `src/vu/`) or `matching/`: the matching build's checks (`matching/README.md`), and `matching/tools/address_check.py` for both versions: the game's build is still retail's code (AGENTS.md, "Rules")
- [ ] No game data, generated assembly or toolchain files in the diff
