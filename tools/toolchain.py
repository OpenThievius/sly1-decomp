# SPDX-License-Identifier: CC0-1.0
"""Find the compilers and the assembler, and the runner for them, and check that they work.

    python3 tools/toolchain.py               # report what is found and compile a test unit
    python3 tools/toolchain.py --stamp FILE  # record the programs in use (for the builds)

The game is C++ built with SN Systems' GCC 2.95.3, and Sony's libraries with Sony's GNU EE
compiler 2.9-ee-991111b and its Linux build 2.9-ee-991111-01 (docs/TOOLCHAIN.md). The compilers
are supplied by each contributor and never committed.

SLY1_TOOLCHAIN, or the `toolchain` link in the repository root, names where they are: a list of
folders separated by the path separator (`:`; `;` on Windows), each either

- a toolchain tree: a folder holding `lib/gcc-lib/ee/RELEASE/` (cpp, cc1, cc1plus) and maybe
  `ee/bin/as`, such as the `ee/gcc` directory of Sony's PlayStation 2 SDK 2.4; or
- a folder of such trees, one per release (each of its subfolders that is a tree is used).

A program is found with or without `.exe`: a Windows program runs under the runner (SLY1_RUNNER;
else a `wibo` link in the repository root, then `wibo` or `wine` from PATH), any other one
directly (a 32-bit x86 Linux program; elsewhere than x86 Linux in an i386 container,
SLY1_LINUX_RUNNER overrides it). Where two trees hold one release, the one whose compiler
announces the build the release must be (RELEASE_BANNERS) is used. The assembler is the
`ee/bin/as` of the tree that holds ASSEMBLER_RELEASE. slot_filling_assembler() finds, among every
tree's and package's `ee/bin/as`, Sony's June-2000 build of 2.9-ee-991111-01's by what it does
with a probe; both builds assemble most of Sony's libraries with it where it is here.

Sony's Linux build 2.9-ee-991111-01 may also be a folder of a tree as unpacked from its own
package (LINUX_TREES, or SLY1_LINUX_TOOLCHAIN): `cc1.bin`, `cc1plus.bin` and `ee/bin/as` run
through the package's loader `lib/ld-2.3.6.so`.
"""

import argparse
import functools
import os
import platform
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

import elf

ROOT = Path(__file__).resolve().parent.parent

# Each release the build uses (config/cflags.tsv), and what its compiler's -version banner must
# say: SN's 2.95.3 exists in several builds, and the game was built with 1.14.
RELEASE_BANNERS = {
    "2.95.3": "2.95.3 SN BUILD 1.14",
    "2.9-ee-991111": "2.9-ee-991111b",
    "2.9-ee-991111-01": "2.9-ee-991111-01",
}
# The release whose tree holds the assembler every file goes through: GNU as 2.9-ee-991111b
# (docs/TOOLCHAIN.md).
ASSEMBLER_RELEASE = "2.9-ee-991111"
# GNU as 2.9-ee-991111 of 2.9-ee-991111-01 exists in two builds that print the same --version:
# the released source's, which leaves the slot of a jump or a branch in reorder mode empty as
# 2.9-ee-991111b's does, and Sony's own of June 2000, which moves the instruction before it into
# the slot. The probe tells them apart: a store before a return, the return first in the
# June-2000 build's object.
SLOT_FILLING_VERSION = "GNU assembler 2.9-ee-991111"
PROBE = "\t.set\treorder\n\tsw\t$2,0($3)\n\tj\t$31\n"
PROBE_RETURN = 0x03E00008
# Releases whose preprocessor comes from another, and whose compilers fall back to that one's
# when they are missing (the build still works, but its code differs from retail's).
COMPANION = {"2.9-ee-991111-01": "2.9-ee-991111"}
# The releases that compile C files (config/cflags.tsv), and so need a cc1 besides their cc1plus.
C_RELEASES = ("2.9-ee-991111", "2.9-ee-991111-01")
# The folders of a tree Sony's Linux build may be unpacked to, as its own package.
LINUX_TREES = ("ee-gcc-2.9-991111-01", "ee-gcc-2.9-dtls13010")
LINUX_IMAGE = "i386/busybox:1.36"
# The flags of the test unit.
TEST_FLAGS = ["-O2", "-G0"]

TEST_UNIT = "class Counter { public: int value; int Above(char limit); };\nint Counter::Above(char limit) { return value > limit; }\n"


def roots():
    """The folders SLY1_TOOLCHAIN (or the `toolchain` link) names that exist."""
    env = os.environ.get("SLY1_TOOLCHAIN")
    paths = [Path(p).expanduser() for p in env.split(os.pathsep) if p] if env else [ROOT / "toolchain"]
    return [p for p in paths if p.exists()]


def is_tree(path):
    return (path / "lib" / "gcc-lib" / "ee").is_dir() or (path / "ee" / "bin").is_dir()


def trees():
    """The toolchain trees, in the order SLY1_TOOLCHAIN gives them."""
    out = []
    for root in roots():
        if is_tree(root):
            out.append(root)
        elif root.is_dir():
            out += sorted(p for p in root.iterdir() if p.is_dir() and is_tree(p))
    return out


def find_file(folder, name):
    """folder/name if it is an executable file, else folder/name.exe if it is a file. (The SDK's
    release folders also hold old Linux builds of some programs without the executable bit,
    which are skipped.)"""
    native, windows = folder / name, folder / (name + ".exe")
    if native.is_file() and os.access(native, os.X_OK):
        return native
    return windows if windows.is_file() else None


def runner(tool):
    """The command prefix that runs a Windows program (empty for any other one), or None when
    nothing here can run it."""
    if tool is None or Path(tool).suffix != ".exe":
        return []
    env = os.environ.get("SLY1_RUNNER")
    if env:
        return [env]
    local = ROOT / "wibo"
    if local.exists():
        return [str(local)]
    for name in ("wibo", "wine"):
        found = shutil.which(name)
        if found:
            return [found]
    return None


def linux_runner(mounts):
    """What runs a 32-bit x86 Linux program here: nothing on x86 Linux, else a container that sees
    each of `mounts` at its own path. SLY1_LINUX_RUNNER overrides it."""
    env = os.environ.get("SLY1_LINUX_RUNNER")
    if env is not None:
        return env.split()
    if sys.platform.startswith("linux") and platform.machine() in ("x86_64", "i386", "i686"):
        return []
    cmd = ["docker", "run", "--rm", "--platform", "linux/386"]
    for path in mounts:
        cmd += ["-v", "%s:%s" % (path, path)]
    return cmd + ["-w", str(ROOT.resolve()), LINUX_IMAGE]


def command(tool):
    """The command that runs a program, or None when nothing here can run it."""
    if tool.suffix == ".exe":
        run = runner(tool)
        return None if run is None else run + [str(tool)]
    real = tool.resolve()
    return linux_runner([ROOT.resolve(), real.parent, Path(tempfile.gettempdir()).resolve()]) + [str(real)]


def temporary_directory(prefix):
    """A temporary folder for a program's files, by its real path: the container linux_runner makes
    sees that alone, and macOS' temporary folder is under a link."""
    return tempfile.TemporaryDirectory(prefix=prefix, dir=Path(tempfile.gettempdir()).resolve())


def banner(cmd):
    """The first line a compiler prints for -version."""
    with temporary_directory("sly1-banner-") as tmp:
        src = Path(tmp) / "empty.c"
        src.write_text("")
        proc = subprocess.run(cmd + ["-version", "-quiet", str(src), "-o", str(Path(tmp) / "empty.s")],
                              capture_output=True, text=True, timeout=120)
    lines = (proc.stderr or proc.stdout).strip().splitlines()
    return lines[0] if lines else ""


@functools.lru_cache(maxsize=None)
def release_tree(release):
    """The tree whose lib/gcc-lib/ee/RELEASE/ holds the release's compilers, or None. With
    several, the first whose compiler announces RELEASE_BANNERS[release]."""
    found = []
    for tree in trees():
        folder = tree / "lib" / "gcc-lib" / "ee" / release
        tool = find_file(folder, "cc1plus") or find_file(folder, "cc1")
        if tool:
            found.append((tree, tool))
    if len(found) > 1 and release in RELEASE_BANNERS:
        for tree, tool in found:
            cmd = command(tool)
            if cmd and RELEASE_BANNERS[release] in banner(cmd):
                return tree
    return found[0][0] if found else None


def program(release, name):
    """The command running the release's program `name` (cpp, cc1, cc1plus), or None."""
    tree = release_tree(release)
    tool = find_file(tree / "lib" / "gcc-lib" / "ee" / release, name) if tree else None
    if tool:
        return command(tool)
    if name in ("cc1", "cc1plus"):
        return packaged_linux(release, name)
    return None


def packages():
    """The folders of Linux releases unpacked as their own package (LINUX_TREES folders of the
    trees, or SLY1_LINUX_TOOLCHAIN)."""
    env = os.environ.get("SLY1_LINUX_TOOLCHAIN")
    return [Path(env).expanduser()] if env else [t / f for t in trees() for f in LINUX_TREES]


def packaged(folder, tool):
    """The command running a program of a package folder through the package's loader."""
    folder = folder.resolve()
    lib = folder / "lib"
    return (linux_runner([ROOT.resolve(), folder, Path(tempfile.gettempdir()).resolve()])
            + [str(lib / "ld-2.3.6.so"), "--library-path", str(lib), str(tool.resolve())])


def packaged_linux(release, name):
    """The command running cc1 or cc1plus of a Linux release unpacked as its own package."""
    for folder in packages():
        tool = folder / "lib" / "gcc-lib" / "ee" / release / (name + ".bin")
        if tool.exists():
            return packaged(folder, tool)
    return None


def assembler():
    """The command running the assembler (ee/bin/as of ASSEMBLER_RELEASE's tree), or None."""
    tree = release_tree(ASSEMBLER_RELEASE)
    tool = find_file(tree / "ee" / "bin", "as") if tree else None
    return command(tool) if tool else None


def assemblers():
    """The commands running every `ee/bin/as` here: the trees', then the packages'."""
    out = []
    for tree in trees():
        tool = find_file(tree / "ee" / "bin", "as")
        cmd = command(tool) if tool else None
        if cmd:
            out.append(cmd)
    for folder in packages():
        tool = folder / "ee" / "bin" / "as"
        if tool.is_file():
            out.append(packaged(folder, tool))
    return out


@functools.lru_cache(maxsize=None)
def fills_slots(cmd):
    """Whether the assembler `cmd` (a tuple) is the June-2000 build of 2.9-ee-991111-01's: it says
    SLOT_FILLING_VERSION and moves the probe's store into its return's slot."""
    proc = subprocess.run(list(cmd) + ["--version"], capture_output=True, text=True, cwd=ROOT)
    if (proc.stdout.splitlines() or [""])[0].strip() != SLOT_FILLING_VERSION:
        return False
    with temporary_directory("sly1-as-") as tmp:
        src, obj = Path(tmp) / "probe.s", Path(tmp) / "probe.o"
        src.write_text(PROBE)
        if subprocess.run(list(cmd) + [str(src), "-o", str(obj)], capture_output=True, cwd=ROOT).returncode:
            return False
        found = elf.Elf(obj.read_bytes())
        text = found.section(".text")
        return text is not None and found.contents(text)[:4] == struct.pack("<I", PROBE_RETURN)


def slot_filling_assembler():
    """The command running the June-2000 build of 2.9-ee-991111-01's assembler, or None."""
    return next((cmd for cmd in assemblers() if fills_slots(tuple(cmd))), None)


def has_compiler(release):
    """Whether the release's own compilers are here (not its COMPANION's)."""
    return program(release, "cc1plus") is not None or program(release, "cc1") is not None


def binutils(name):
    """The command running a program of GNU binutils for mips (MIPS_PREFIX), or None."""
    path = shutil.which(os.environ.get("MIPS_PREFIX", "mips-linux-gnu-") + name)
    return [path] if path else None


def in_use():
    """One line for each program that shapes the objects: its path, size and time, or `missing`;
    then the settings that change what they are asked to do."""
    commands = [("%s %s" % (release, name), program(release, name))
                for release in RELEASE_BANNERS for name in ("cpp", "cc1", "cc1plus")]
    commands += [("assembler", assembler()), ("June-2000 as", slot_filling_assembler())]
    commands += [("GNU " + name, binutils(name)) for name in ("as", "objcopy")]
    lines = []
    for what, cmd in commands:
        files = [Path(word).resolve() for word in cmd or () if Path(word).is_file()]
        lines.append("%s: %s" % (what, ", ".join("%s %d %d" % (f, f.stat().st_size, f.stat().st_mtime_ns)
                                                 for f in files) or "missing"))
    return lines + ["%s=%s" % (v, os.environ.get(v, "")) for v in ("SLY1_COMPILER", "SLY1_ASFLAGS")]


def stamp(path):
    """Write in_use() to `path` where it says something else, so that the file is newer than the
    objects another toolchain compiled, and only than those."""
    path, text = Path(path), "\n".join(in_use()) + "\n"
    if not path.exists() or path.read_text() != text:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--stamp", metavar="FILE", help="only record the programs in use in FILE, if they changed")
    args = parser.parse_args(argv)
    if args.stamp:
        stamp(args.stamp)
        return 0
    found = trees()
    if not found:
        print("toolchain: not found. Set SLY1_TOOLCHAIN to the compilers' folder (the ee/gcc directory")
        print("           of the PS2 SDK, or a folder of toolchain trees), or link it as ./toolchain")
        print("           (docs/TOOLCHAIN.md).")
        return 1
    for tree in found:
        print("tree:      %s" % tree)
    ok = True
    with temporary_directory("sly1-test-") as tmp:
        src = Path(tmp) / "test.cpp"
        src.write_text(TEST_UNIT)
        for release, expected in RELEASE_BANNERS.items():
            cmd = program(release, "cc1plus")
            if cmd is None:
                optional = release in COMPANION
                print("%-17s missing%s" % (release + ":", " (optional: %s builds its files, but not as retail;"
                                           " docs/TOOLCHAIN.md)" % COMPANION[release] if optional else ""))
                ok = ok and optional
                continue
            out = Path(tmp) / ("%s.s" % release)
            proc = subprocess.run(cmd + ["-version", "-quiet"] + TEST_FLAGS + [str(src), "-o", str(out)],
                                  capture_output=True, text=True)
            lines = (proc.stderr or proc.stdout).strip().splitlines()
            print("%-17s %s" % (release + ":", lines[0] if lines else "(no banner)"))
            print("%-17s %s" % ("", " ".join(cmd)))
            if proc.returncode or not out.exists():
                print("error: the test unit did not compile:\n%s" % proc.stderr)
                ok = False
            elif expected not in (lines[0] if lines else ""):
                print("error: this is not %s" % expected)
                ok = False
            base = COMPANION.get(release, release)
            if release in C_RELEASES and program(release, "cc1") is None:
                if base != release and program(base, "cc1"):
                    print("%-17s its cc1 is missing (optional: %s builds its C files, but not as retail;"
                          " docs/TOOLCHAIN.md)" % ("", base))
                else:
                    print("error: no cc1 for %s" % release)
                    ok = False
            if program(base, "cpp") is None:
                print("error: no cpp for %s" % base)
                ok = False
    ee_as = assembler()
    print("%-17s %s" % ("assembler:", " ".join(ee_as) if ee_as else "missing (ee/bin/as of the %s tree)"
                        % ASSEMBLER_RELEASE))
    if not ee_as:
        ok = False
    filling = slot_filling_assembler()
    print("%-17s %s" % ("June-2000 as:", " ".join(filling) if filling else
                        "missing (optional: Sony's libraries build, with other delay slots than retail's)"))
    if any(program(r, "cc1plus") is None and find_file(t / "lib" / "gcc-lib" / "ee" / r, "cc1plus")
           for r in RELEASE_BANNERS for t in found):
        print("runner:    none for the Windows programs. Install wibo (github.com/decompals/wibo) or Wine,"
              " or set SLY1_RUNNER.")
    print("ok: the compilers run" if ok else "error: the toolchain is incomplete")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
