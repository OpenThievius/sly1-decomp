# Third-party notices

The repository holds **no third-party code** and takes none in: its contributors write everything
([LEGAL.md](LEGAL.md#our-own-work-only)). Library code in the retail executable is decompiled
from retail like the rest.

## Tools

Each contributor installs the tools the project runs; none of them is distributed with the
repository.

- The game's build needs only Python's standard library, GNU binutils for MIPS, and wibo or Wine
  to run the compiler. `tools/modern_check.py` uses Clang.
- The compiler is proprietary and never part of the repository
  ([docs/TOOLCHAIN.md](docs/TOOLCHAIN.md)).
- The matching build installs the Python packages in `matching/tools/requirements.txt` (splat64,
  spimdisasm, rabbitizer, PyYAML). decomp-permuter (MIT) is fetched into
  `matching/tools/ext/`; `matching/tools/permuter_setup.py` and
  `matching/tools/permuter_compile.py`, which connect it to that build, are ours.
