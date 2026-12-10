# Third-party notices

The decompilation holds **no third-party code** and takes none in: everything is written by its
contributors ([LEGAL.md](LEGAL.md#our-own-work-only)). Library code in the retail executable is
decompiled from retail like the rest.

## Tools

decomp-permuter (MIT) is fetched by each contributor into `matching/tools/ext/` and is never part of the
repository; `matching/tools/permuter_setup.py` and `matching/tools/permuter_compile.py`, which connect it to this
build, are ours.

The Python packages in `matching/tools/requirements.txt` (splat64, spimdisasm, rabbitizer, PyYAML) are
installed by each contributor and are not distributed with the repository. The compiler is
proprietary and never part of it ([docs/TOOLCHAIN.md](docs/TOOLCHAIN.md)).
