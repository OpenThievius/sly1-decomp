# SPDX-License-Identifier: CC0-1.0
"""Read the levels of your disc the way retail's loaders do (docs/DISC.md, "Reading the levels").

    python3 matching/tools/levels.py list                      # the 46 levels of g_levelDefinitions
    python3 matching/tools/levels.py read LEVEL [--tree]       # one level: its parts, or its object tree
    python3 matching/tools/levels.py check                     # read every level; the first failure of each
    python3 matching/tools/levels.py census [--class 0x40]     # which levels hold which classes

Each takes --version us|eu (US by default) and, on PAL, --lang 0-4 (English, French, Italian,
German, Spanish: PAL keeps a copy of every level per language). LEVEL is a table index, a level id
(0x0100) or part of a name ("Stealthy"). The unpacked levels are cached in
matching/build/levels/<version>/; nothing is written into the repository.
"""

import argparse
import collections
import sys
import time
import traceback
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
from levelread import source, world  # noqa: E402


def cmd_list(args):
    for lv in source.read_levels(args.version, args.exe, args.lang):
        print("%2d  %s  sector %7d  %8d bytes  flags 0x%X  %s" % (lv.index, lv.code, lv.sector, lv.size, lv.flags, lv.name))


def _read(lv, image):
    data = source.unpacked(lv, image)
    return world.read_level(data, lv)


def cmd_read(args):
    image = source.find_image(args.version, args.disc)
    lv = source.find_level(source.read_levels(args.version, args.exe, args.lang), args.level)
    t = time.time()
    root, info = _read(lv, image)
    print("%s %s: read in %.1f s" % (lv.code, lv.name, time.time() - t))
    for k, v in info.items():
        print("  %s: %s" % (k, v))
    if args.tree:
        def show(o, depth):
            pos = o.position
            where = "" if pos is None else "  at (%.0f, %.0f, %.0f)" % tuple(pos)
            print("%s0x%02X id %d%s" % ("  " * depth, o.cls, o.id, where))
            for c in o.children:
                show(c, depth + 1)
        for o in root.children:
            show(o, 1)


def cmd_check(args):
    image = source.find_image(args.version, args.disc)
    failed = 0
    for lv in source.read_levels(args.version, args.exe, args.lang):
        if lv.size == 0:
            continue
        t = time.time()
        try:
            root, info = _read(lv, image)
            n = sum(1 for _ in root.walk()) - 1
            print("ok    %s %-28s %6d objects  %.1f s" % (lv.code, lv.name, n, time.time() - t))
        except Exception as e:  # report every level, then fail
            failed += 1
            print("FAIL  %s %-28s %s: %s" % (lv.code, lv.name, type(e).__name__, e))
            if args.verbose:
                traceback.print_exc()
    print("%d level(s) failed" % failed if failed else "every level read to its end")
    return 1 if failed else 0


def cmd_census(args):
    image = source.find_image(args.version, args.disc)
    want = int(args.cls, 0) if args.cls else None
    counts = collections.defaultdict(collections.Counter)
    for lv in source.read_levels(args.version, args.exe, args.lang):
        if lv.size == 0:
            continue
        root, _ = _read(lv, image)
        for o in root.walk():
            if o is root:
                continue
            counts[o.cls][(lv.code, lv.name)] += 1
            if want is not None and o.cls == want and args.positions:
                pos = o.position
                print("%s %s: id %d%s" % (lv.code, lv.name, o.id, "" if pos is None else " at (%.0f, %.0f, %.0f)" % tuple(pos)))
    for cls in sorted(counts):
        if want is not None and cls != want:
            continue
        per = counts[cls]
        print("0x%02X: %d object(s) in %d level(s)" % (cls, sum(per.values()), len(per)))
        if want is not None or args.levels:
            for (code, name), n in sorted(per.items()):
                print("    %s %-28s %d" % (code, name, n))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", choices=sorted(source.TABLES), default="us")
    ap.add_argument("--lang", type=int, default=0, help="PAL: the language's copy of the levels (0-4)")
    ap.add_argument("--disc", help="the disc image (default: the version's in matching/baserom/)")
    ap.add_argument("--exe", help="the executable (default: the version's in matching/baserom/)")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("list")
    p = sub.add_parser("read")
    p.add_argument("level")
    p.add_argument("--tree", action="store_true")
    p = sub.add_parser("check")
    p.add_argument("-v", "--verbose", action="store_true")
    p = sub.add_parser("census")
    p.add_argument("--class", dest="cls")
    p.add_argument("--levels", action="store_true", help="list the levels of every class")
    p.add_argument("--positions", action="store_true", help="with --class: each object's id and position")
    args = ap.parse_args(argv)
    return {"list": cmd_list, "read": cmd_read, "check": cmd_check, "census": cmd_census}[args.cmd](args) or 0


if __name__ == "__main__":
    sys.exit(main())
