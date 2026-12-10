# SPDX-License-Identifier: CC0-1.0
"""The pre-commit check: no game data or proprietary material, license headers present.

    python3 tests/check_repository.py

CI runs it on every push. It looks at what git would commit (tracked files and
untracked ones that are not ignored), and needs no disc and no compiler.

1. tools/proprietary.py: no binaries, disc images, game data, generated
   assembly, toolchains, Sony SDK headers or banners, or dumps of retail data.
2. Every source file starts with the CC0-1.0 SPDX line.
3. LICENSE is CC0 1.0 Universal.
"""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import proprietary  # noqa: E402

SPDX = "SPDX-License-Identifier: CC0-1.0"
NEEDS_SPDX = {".py", ".sh", ".c", ".cpp", ".h", ".hpp", ".s", ".inc", ".ld", ".vsm"}


def main():
    errors = proprietary.scan(ROOT)
    for rel in proprietary.tracked(ROOT):
        path = ROOT / rel
        if path.is_file() and path.suffix in NEEDS_SPDX and SPDX not in path.read_text(errors="replace")[:400]:
            errors.append("%s: no '%s' line at the top" % (rel, SPDX))
    if "CC0 1.0 Universal" not in (ROOT / "LICENSE").read_text()[:200]:
        errors.append("LICENSE: not CC0 1.0 Universal")
    for e in errors:
        print("error: " + e)
    print("%s: %d problem(s)" % ("FAIL" if errors else "ok", len(errors)))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
