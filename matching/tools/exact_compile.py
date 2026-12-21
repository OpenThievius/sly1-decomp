# SPDX-License-Identifier: CC0-1.0
"""tools/compile.py with the assemblers that built retail: the game's build, word for word retail's.

    make COMPILE="python3 matching/tools/exact_compile.py" BUILD=matching/build/game/us

The game's build assembles with the toolchain's assembler as it is. Retail's code went through
assemblers that differ in two ways (matching/tools/mcompile.py): they never padded a short loop
that needs no padding, and Sony's libraries other than the graphics library had a volatile store
moved into the delay slot of the call after it. This compile makes the same two changes and
nothing else, so that a function the game's source shares with retail has retail's words
(matching/tools/address_check.py): the first by matching/tools/short_loops.py where the
assembler miscounts short loops, the second by assembling those files with the June-2000 ee-as
that built them, or where it is missing by volatile_slots.fill.
"""

import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import compile as cc  # noqa: E402
import short_loops  # noqa: E402
import volatile_slots  # noqa: E402


def compile_file(src, out, defines):
    src = Path(src).resolve()
    release = cc.compiler_for(src)
    own = volatile_slots.assembler(src, release)

    def rewrite(asm, unit):
        if volatile_slots.rewrites(src, unit.release, own):
            asm = volatile_slots.fill(asm)
        if short_loops.miscounts(unit):
            loops = short_loops.oracle(asm)
            asm = short_loops.rewrite(asm, short_loops.padding(unit.assemble(loops)) if loops else {})
        return asm

    cc.compile_file(src, out, defines=defines, rewrite=rewrite, depfile=True, release=release, assembler=own)


def main(argv=None):
    import argparse
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("src")
    parser.add_argument("out")
    parser.add_argument("-D", dest="defines", action="append", default=[])
    args = parser.parse_args(argv)
    try:
        Path(args.out).parent.mkdir(parents=True, exist_ok=True)
        compile_file(args.src, args.out, ["-D" + d for d in args.defines])
    except cc.CompileError as e:
        print("error: %s: %s" % (args.src, e), file=sys.stderr)
        Path(args.out).unlink(missing_ok=True)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
