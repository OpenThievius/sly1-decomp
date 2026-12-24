# SPDX-License-Identifier: CC0-1.0
"""Find game data and proprietary material in the files git would commit.

    python3 tools/proprietary.py                 # scan this repository (tests/check_repository.py runs it)
    python3 tools/proprietary.py --since COMMIT  # and what each commit after COMMIT holds (CI)

It scans the files on disk and what is staged, where that is something else.

What it rejects:

- binaries, disc images and their sidecar files, archives, objects, libraries,
  executables (by name, and by an ELF or PE header), and any other binary file but an image;
- anything in a folder that holds game data, generated assembly, build output
  or a toolchain;
- includes of Sony SDK headers, files named like them, and Sony SDK
  copyright or confidentiality banners;
- splat disassembly (its address comments), wherever it is pasted;
- runs of hex literals (bytes or words, in C or in assembler directives) long enough to be a dump
  of retail data, except the KNOWN_DATA;
- files over 512 KiB, except the generated progress reports (up to 2.5 MB).

This file is shared with OpenThievius (tools/proprietary.py there); keep the
two copies identical (OpenThievius's shared/files.json lists them).
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

MAX_BYTES = 512 * 1024
# Generated reports that are large by nature: names, addresses and sizes of every function.
LARGE_OK = re.compile(r"^matching/progress/[a-z0-9_]+/report\.json$")
LARGE_MAX = 2_500_000

BINARY_SUFFIXES = {
    # disc images and their sidecars
    ".iso", ".img", ".bin", ".cue", ".ccd", ".sub", ".mdf", ".mds", ".nrg", ".chd", ".cso",
    # executables, objects, libraries, PS2 modules
    ".elf", ".irx", ".erx", ".o", ".obj", ".a", ".lib", ".so", ".dylib", ".dll", ".exe",
    # the game's archives
    ".wal", ".wac",
    # archives of anything
    ".7z", ".zip", ".gz", ".tgz", ".xz", ".bz2", ".rar", ".tar", ".zst",
}

IMAGE_SUFFIXES = {".png", ".jpg", ".jpeg", ".gif", ".webp", ".ico", ".icns"}

# Folders that only ever hold game data, generated assembly, build output or toolchains: the
# matching build's (your discs and what is made from them), and their older places at the top.
# A README.md directly inside one is allowed (matching/baserom/README.md, toolchains/README.md).
DATA_DIRS = ("matching/asm/", "matching/assets/", "matching/build/", "matching/baserom/",
             "asm/", "assets/", "build/", "baserom/", "toolchain/", "toolchains/", "venv/", ".venv/")

# Headers of Sony's PS2 SDK. Their contents are proprietary: never include, copy or recreate them
# under these names. The project writes its own declarations from the retail code.
SDK_HEADERS = {
    "eekernel.h", "eeregs.h", "eestruct.h", "eetypes.h", "libcdvd.h", "libdev.h", "libdma.h",
    "libgifpk.h", "libgraph.h", "libipu.h", "libmc.h", "libmpeg.h", "libpad.h", "libpc.h",
    "libpkt.h", "libscf.h", "libsdr.h", "libssyn.h", "libvifpk.h", "libvu0.h", "libmtap.h",
    "libnet.h", "libspu2m.h", "libsd.h", "sif.h", "sifcmd.h", "sifdev.h", "sifrpc.h",
    "devfont.h", "devgif.h", "devvif0.h", "devvif1.h", "devvu0.h", "devvu1.h", "libusbkb.h",
}

INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)
# Written in pieces so that this file does not match itself.
BANNERS = [
    re.compile("Sony" + r"\s+Computer\s+Entertainment\s+Inc", re.I),
    re.compile("SCE" + r"\s+CONFIDENTIAL", re.I),
    re.compile("Copyright" + r"\s*\(C\)[^\n]{0,40}\bSCEI\b", re.I),
]
# splat's per-instruction comment: /* file offset, address, instruction word */
SPLAT_LINE = re.compile("/[*]" + r" [0-9A-F]{1,8} [0-9A-F]{8} [0-9A-F]{8} " + "[*]/")
HEX_BYTE = re.compile(r"\b0x[0-9A-Fa-f]{2}\b")
# Hex literals of whole bytes, 1 to 8 each, with nothing between them but commas, white space,
# comments and data directives, however many a line holds.
HEX_RUN = re.compile(r"(?:\b0x(?:[0-9A-Fa-f]{16}|[0-9A-Fa-f]{8}|[0-9A-Fa-f]{4}|[0-9A-Fa-f]{2})\b"
                     r"(?:[\s,]|//[^\n]*|/\*[^*\n]*\*/|"
                     r"\.(?:byte|half|hword|short|2byte|word|int|long|4byte|dword|quad|8byte)\b)*)+")
HEX_DIGITS = re.compile(r"\b0x([0-9A-Fa-f]+)\b")
# The bytes from which a run counts as a dump.
RUN_BYTES = 128
# Files with longer runs, and the bytes of their longest: a longer one is still refused.
KNOWN_DATA = {
    # Public constants: the table of CRC-32, and the bits of 2/pi and the multiples of pi/2.
    "src/game/global_tables.cpp": 1024,
    "src/libm/reduce_by_half_pi.c": 198,
    # Retail's patches of the PS2's kernel, machine code the source holds as words. They were here
    # before this check saw words, and whether they stay is still to be decided.
    "src/sdk/alarm_patch.cpp": 1856,
    "src/sdk/launch_patch.cpp": 1960,
    "src/sdk/tlb_patch.cpp": 880,
}


def git(root, *args):
    """What a git command prints."""
    out = subprocess.run(["git", *args], cwd=root, capture_output=True)
    if out.returncode:
        raise SystemExit("error: git %s: %s" % (args[0], out.stderr.decode().strip()))
    return out.stdout


def tracked(root):
    """What git would commit: tracked files plus untracked ones that are not ignored."""
    out = git(root, "ls-files", "-z", "--cached", "--others", "--exclude-standard")
    return sorted({p for p in out.decode().split("\0") if p})


def raw_entries(out):
    """[(old mode, new mode, old blob, new blob, path)] of git's raw diff format with -z."""
    fields = out.decode().split("\0")
    return [tuple(meta[1:].split()[:4]) + (path,) for meta, path in zip(fields[::2], fields[1::2])]


EMPTY_TREE = "4b825dc642cb6eb9a060e54bf8d69288fbee4904"


def staged(root):
    """[(mode, blob, path)] of what is staged (the index holds it and the last commit does not) and
    is not what the disk holds."""
    head = subprocess.run(["git", "rev-parse", "-q", "--verify", "HEAD"], cwd=root, capture_output=True)
    base = head.stdout.decode().strip() or EMPTY_TREE
    not_on_disk = {entry[4] for entry in raw_entries(git(root, "diff-files", "-z"))}
    return [(mode, blob, path) for _, mode, _, blob, path
            in raw_entries(git(root, "diff-index", "--cached", "--no-renames", "-z", base)) if path in not_on_disk]


def committed(root, commit):
    """[(mode, blob, path)] of what a commit writes."""
    out = git(root, "diff-tree", "-r", "-m", "--root", "--no-renames", "--no-commit-id", "-z", commit)
    return [(mode, blob, path) for _, mode, _, blob, path in raw_entries(out)]


def check_file(rel, data):
    """The problems with one file, given its path relative to the root and its bytes."""
    errors = []
    low = rel.lower()
    name = low.rsplit("/", 1)[-1]
    suffix = "." + name.rsplit(".", 1)[-1] if "." in name else ""

    if suffix in BINARY_SUFFIXES:
        errors.append("a %s file: binaries, disc images and game data are never committed" % suffix)
    for d in DATA_DIRS:
        if low.startswith(d) and low != d + "readme.md":
            errors.append("in %s, which holds game data, generated files or a toolchain" % d.rstrip("/"))
    if data[:4] == b"\x7fELF":
        errors.append("an ELF file")
    if data[:2] == b"MZ" and b"PE\0\0" in data[:1024]:
        errors.append("a Windows executable")
    limit = LARGE_MAX if LARGE_OK.match(rel) else MAX_BYTES
    if len(data) > limit:
        errors.append("%d bytes; files over %d bytes are not committed" % (len(data), limit))
    if name in SDK_HEADERS:
        errors.append("named like a Sony SDK header")
    if b"\0" in data[:8192]:    # binary: the text checks below do not apply
        if not errors and suffix not in IMAGE_SUFFIXES:
            errors.append("a binary file that is no image")
        return errors

    text = data.decode("utf-8", "replace")
    for m in INCLUDE.finditer(text):
        if m.group(1).replace("\\", "/").rsplit("/", 1)[-1].lower() in SDK_HEADERS:
            errors.append("includes the Sony SDK header %s" % m.group(1))
    for pattern in BANNERS:
        if pattern.search(text):
            errors.append("carries a Sony SDK copyright or confidentiality banner")
    if SPLAT_LINE.search(text):
        errors.append("contains disassembly of the retail code (splat's address comments)")
    dense = sum(1 for line in text.splitlines() if len(HEX_BYTE.findall(line)) >= 16)
    if dense >= 8:
        errors.append("contains %d lines of hex byte literals: a dump of retail data?" % dense)
    longest = max((sum(len(d) // 2 for d in HEX_DIGITS.findall(m.group())) for m in HEX_RUN.finditer(text)), default=0)
    if longest >= RUN_BYTES and longest > KNOWN_DATA.get(rel, 0):
        errors.append("contains a run of %d bytes in hex literals: a dump of retail data?" % longest)
    return errors


SYMBOLIC_LINK = "a symbolic link (toolchain and disc links stay out of git)"


def check_blobs(root, entries, where):
    """The problems with files git holds, given as [(mode, blob, path)]; `where` says in what."""
    problems = []
    for mode, blob, rel in entries:
        if mode == "120000":
            problems.append("%s: %s (%s)" % (rel, SYMBOLIC_LINK, where))
        elif mode.startswith("100"):
            problems += ["%s: %s (%s)" % (rel, e, where)
                         for e in check_file(rel, git(root, "cat-file", "blob", blob))]
    return problems


def scan(root):
    root = Path(root)
    problems = []
    for rel in tracked(root):
        path = root / rel
        if path.is_file() and not path.is_symlink():
            problems += ["%s: %s" % (rel, e) for e in check_file(rel, path.read_bytes())]
        elif path.is_symlink():
            problems.append("%s: %s" % (rel, SYMBOLIC_LINK))
    return problems + check_blobs(root, staged(root), "staged")


def scan_commits(root, since):
    """The problems with what each commit after `since` writes: a later one that takes a file away
    leaves it in the history."""
    problems = []
    for commit in git(root, "rev-list", "--reverse", "%s..HEAD" % since).decode().split():
        problems += check_blobs(root, committed(root, commit), "commit %s" % commit[:9])
    return problems


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--since", metavar="COMMIT", help="scan what each commit after COMMIT holds too")
    args = ap.parse_args(argv)
    root = Path(__file__).resolve().parent.parent
    problems = scan(root) + (scan_commits(root, args.since) if args.since else [])
    for p in problems:
        print("error: " + p)
    print("%s: %d problem(s)" % ("FAIL" if problems else "ok", len(problems)))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
