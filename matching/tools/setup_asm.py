# SPDX-License-Identifier: CC0-1.0
"""Generate matching/asm/<version>/ from your boot executable with splat.

    python3 matching/tools/setup_asm.py [--version us]

Needs matching/tools/requirements.txt installed and matching/tools/setup.py run first. matching/asm/,
matching/assets/ and matching/build/ are generated from game data, so git ignores them.
"""

import argparse
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import paths  # noqa: E402
import versions  # noqa: E402


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--version", default=versions.primary(), choices=sorted(versions.versions()))
    parser.add_argument("--clean", action="store_true", help="remove matching/asm/<version>/ first")
    args = parser.parse_args(argv)

    v = versions.get(args.version)
    boot = paths.boot_path(args.version)
    config = paths.splat_config(args.version)
    if not config.exists():
        print("error: %s has no splat configuration yet (%s)" % (args.version, config.relative_to(versions.ROOT)))
        return 1
    if not boot.exists():
        print("error: %s is missing; run python3 matching/tools/setup.py first" % boot.relative_to(versions.ROOT))
        return 1
    if hashlib.sha1(boot.read_bytes()).hexdigest() != v["boot"]["sha1"]:
        print("error: %s is not the retail %s" % (boot.relative_to(versions.ROOT), v["serial"]))
        return 1

    asm = paths.ASM / args.version
    if args.clean and asm.exists():
        shutil.rmtree(asm)
    (paths.BUILD / args.version).mkdir(parents=True, exist_ok=True)
    return subprocess.call([sys.executable, "-m", "splat", "split", str(config)], cwd=versions.ROOT)


if __name__ == "__main__":
    sys.exit(main())
