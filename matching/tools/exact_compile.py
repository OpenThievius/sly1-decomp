# SPDX-License-Identifier: CC0-1.0
"""tools/compile.py with the assemblers that built retail: the game's build, word for word retail's.

    make COMPILE="python3 matching/tools/exact_compile.py" BUILD=matching/build/game/us

The game's build assembles with the toolchain's assemblers as they are. Those that built retail
never padded a short loop that needs no padding, and the one that built Sony's libraries, all but
the graphics library, moved a volatile store into the delay slot of the call after it. Some
toolchains hold assemblers that do the same, some do not: correct() tests the one a unit goes
through and changes the unit's text only where it differs, by matching/tools/short_loops.py for the
first and matching/tools/volatile_slots.py for the second. So a function the game's source shares
with retail has retail's words with either toolchain (matching/tools/address_check.py), and with
retail's assemblers this compile is tools/compile.py's. The matching build's own compile
(matching/tools/mcompile.py) corrects its units with correct() too.
"""

import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import compile as cc  # noqa: E402
import short_loops  # noqa: E402
import volatile_slots  # noqa: E402


def correct(asm, unit):
    """The assembly of `unit` (tools/compile.py's Unit), changed where its assembler would not
    make of it what the one that built retail did."""
    if volatile_slots.needed(unit):
        asm = volatile_slots.fill(asm)
    if short_loops.miscounts(unit):
        loops = short_loops.oracle(asm)
        asm = short_loops.rewrite(asm, short_loops.padding(unit.assemble(loops)) if loops else {})
    return asm


def compile_file(src, out, defines):
    cc.compile_file(src, out, defines=defines, rewrite=correct, depfile=True)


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
