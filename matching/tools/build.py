# SPDX-License-Identifier: CC0-1.0
"""Build the game in the original's layout: matching/build/layout/<version>/<executable>.

    python3 matching/tools/build.py [-j N] [--version eu] [--vu-source FILE]

Compiles the C and C++ of src/ that changed, each file with its compiler and
flags (matching/tools/mcompile.py), builds the hand-written files of src/asm/
(matching/config/asm_files.tsv), assembles the VU microprograms of src/vu/
(tools/vu.py), and links them at the original's addresses, with the runs of
the disassembly it has no source for (matching/tools/c_layout.py, from the
tables of matching/layout/us/). It takes nothing from a disc. Edited source
builds too: whatever follows an edit moves along, the program header takes
the new sizes, and the game's four code checksums are computed again. It ends
with `built: matching/build/layout/us/SCUS_971.98`. The game's own build is
`make` (docs/BUILDING.md); this one is the matching build's (matching/docs/LAYOUT.md).

Another version (PAL, `eu`) builds the same source in its own units, with
VERSION_EU defined (matching/tools/version_units.py), and the whole files only
it links (src/eu/only/), in its own layout (matching/layout/eu/)
(c_layout.VersionFlow).

Needs the compiler (python3 tools/toolchain.py finds it) and GNU binutils for
mips (MIPS_PREFIX, default mips-linux-gnu-).
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path[:0] = [str(Path(__file__).resolve().parent), str(Path(__file__).resolve().parents[2] / "tools")]
import elf as elf_file  # noqa: E402
import layout_tables  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
PREFIX = os.environ.get("MIPS_PREFIX", "mips-linux-gnu-")
AS_FLAGS = ["-EL", "-march=r5900", "-mabi=eabi", "-G0", "-no-pad-sections", "-I", str(ROOT / "include"), "-I", str(ROOT / "matching" / "include")]


def tool(name):
    path = shutil.which(PREFIX + name)
    if not path:
        raise SystemExit("error: %s%s not found; install GNU binutils for mips (docs/BUILDING.md)" % (PREFIX, name))
    return path


def run(cmd, cwd=None):
    proc = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd)
    if proc.returncode:
        raise RuntimeError("%s\n%s%s" % (" ".join(map(str, cmd)), proc.stdout, proc.stderr))
    return proc


def build_run(src):
    """Assemble a run the layout wrote (matching/tools/c_layout.py): code, data or the bytes between
    exception tables. Assembled again when its source changed or its section's alignment is not
    the one c_layout.run_align gives it now."""
    import c_layout
    out = src.with_suffix(".s.o")
    start = int(src.stem.split("_")[-1], 16)
    section = "." + src.parent.name if src.parent.name in ("rodata", "data", "bss") else ".text"
    align = c_layout.run_align(start, section)
    if out.exists() and out.stat().st_mtime >= src.stat().st_mtime:
        sec = elf_file.Elf(out.read_bytes()).section(section)
        if sec is None or sec["align"] == align:
            return
    run([tool("as")] + AS_FLAGS + [str(src), "-o", str(out)])
    # GNU as aligns a MIPS .text to 16; a run of code starts wherever its first function does
    # (8-byte aligned, or 4 in the libraries), and a run of data on what its address has: its
    # section asks for that, no more and no less.
    run([tool("objcopy"), "--set-section-alignment", "%s=%d" % (section, align), str(out)])


class BuildError(Exception):
    pass


def link(flow, ld_script, name, scripts=()):
    """Link the executable `name` in the flow's output folder, with the script (and any others
    after it) run from the flow's folder, where the script's paths start: (the ELF, the flat image
    objcopy makes of it)."""
    elf = flow.out / ("%s.elf" % name)
    flat = flow.out / name
    cmd = [tool("ld"), "-EL", "-o", str(elf), "-Map", str(flow.out / ("%s.map" % name)), "--no-check-sections"]
    for s in [ld_script] + list(scripts):
        cmd += ["-T", str(s)]
    run(cmd, cwd=flow.base)
    run([tool("objcopy"), "-O", "binary", str(elf), str(flat)])
    return elf, flat


def build(jobs, vu_source=None, flow=None, key=None):
    """Builds the game. Returns (its path, the C functions placed, the C globals placed:
    matching/tools/c_layout.py's lists). vu_source: the section source of the VU microprograms (VU_SOURCE
    by default); flow: the build's inputs and outputs (matching/tools/c_layout.py Flow by default, VersionFlow
    for a version other than the primary); key: the version (the primary by default)."""
    import c_layout
    key = key or versions.primary()
    layout_tables.select(key)
    flow = flow or (c_layout.Flow() if key == versions.primary() else c_layout.VersionFlow(key))
    flow.out.mkdir(parents=True, exist_ok=True)
    try:
        objects = c_layout.compile_sources(jobs, flow)
        check_hand_written(objects, flow)
        vutext = assemble_vutext(key, flow, Path(vu_source) if vu_source else VU_SOURCE)
        ld_script, runs, placed, data_placed = c_layout.layout(layout_tables.SCRIPT, objects, flow, vutext)
        own_headers(ld_script, flow)
        with ThreadPoolExecutor(jobs) as pool:
            list(pool.map(build_run, runs))
        elf, flat = link(flow, ld_script, versions.get(key)["boot"]["name"])
        flat.write_bytes(finish(flat.read_bytes(), elf_file.Elf(elf.read_bytes())))
    except Exception as e:  # LayoutError, RuntimeError, ValueError
        raise BuildError(str(e))
    return flat, placed, data_placed


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    parser.add_argument("--version", default=versions.primary(),
                        choices=[k for k in versions.versions() if (layout_tables.layout_dir(k) / "script.ld").exists()],
                        help="the version to build (default %(default)s)")
    parser.add_argument("--vu-source", metavar="FILE",
                        help="the VU microprograms' section source (default %s)" % VU_SOURCE.relative_to(ROOT))
    args = parser.parse_args(argv)
    try:
        flat, _, _ = build(args.jobs, args.vu_source, key=args.version)
    except BuildError as e:
        print("error: %s" % e)
        return 1
    print("built: %s" % flat.relative_to(ROOT))
    return 0


def check_hand_written(objects, flow):
    """The objects define every original assembly function (matching/layout/us/original_asm.tsv, kind
    handwritten, Flow.original_asm) and every function named by address outside the disassembly's
    labels (matching/layout/<version>/symbols.tsv), each once: one left to its retail address would point into nothing.
    The hand-written files of src/asm/ define them, or a shared file whose own object does
    (Flow.own_original_asm); those of a file the flow leaves out (Flow.replaced) nothing calls."""
    import c_layout
    hand = {src for src, _ in flow.hand_written()}
    owners = {}
    for src, obj in objects.items():
        if src not in hand and not flow.own_original_asm(src):
            continue
        for s in elf_file.Elf(obj.read_bytes()).symbols:
            if s["name"] and s["bind"] in (1, 2) and s["shndx"] not in (elf_file.SHN_UNDEF, 0xFFF1):
                owners.setdefault(s["name"], []).append(src.relative_to(ROOT))
    need = {n for n, kind in flow.original_asm().items() if kind == "handwritten"} - c_layout.replaced_functions(flow)
    need |= {l.split("=")[0].strip() for l in layout_tables.symbols_text("func").splitlines() if "=" in l}
    missing = sorted(n for n in need if n not in owners)
    twice = sorted(n for n, srcs in owners.items() if len(srcs) > 1)
    if missing or twice:
        raise c_layout.LayoutError("src/asm/ %s" % "; ".join(
            (["defines no %s" % ", ".join(missing[:8]) + (" (and %d more)" % (len(missing) - 8) if len(missing) > 8 else "")] if missing else []) +
            (["defines %s twice" % ", ".join(twice)] if twice else [])))


# The build's .vutext: our own microprograms (docs/VU_MICROCODE.md), assembled by tools/vu.py.
VU_SOURCE = ROOT / "src" / "vu" / "section.vsm"


def assemble_vutext(key, flow, source):
    """Assembles the VU microprograms' section source for `key` into the flow's vu/vutext.s.o.
    Each name the source exports goes by its address name (matching/config/names/: g_batchTransformProgram is
    D_000018C0): its section labels mark the EE's addresses in the section, its image labels are
    absolute symbols, the VU addresses the EE passes to MSCAL. Returns (the object as the script
    names it, {address name: section label or absolute})."""
    import c_layout
    import symbols
    import vu
    try:
        asm = vu.assemble(source.read_text(encoding="utf-8"), str(source), vu.version_defines(key))
    except OSError as e:
        raise BuildError("cannot read the VU section source %s: %s" % (source, e.strerror))
    except vu.AsmError as e:
        raise BuildError(str(e))
    names = {n: flow.version_name(symbols.canonical(n)) for n in asm.exports}
    unnamed = sorted(n for n, a in names.items() if a is None or not c_layout.ADDRESS_NAME.match(a))
    if unnamed:
        raise BuildError("%s exports %s, which matching/config/names/ gives no address name" % (source, ", ".join(unnamed)))
    src = flow.out / "vu" / "vutext.s"
    src.parent.mkdir(parents=True, exist_ok=True)
    text = asm.gas(".vutext", names)
    if not src.exists() or src.read_text() != text:
        src.write_text(text)
    obj = src.with_suffix(".s.o")
    if not obj.exists() or obj.stat().st_mtime < src.stat().st_mtime:
        run([tool("as")] + AS_FLAGS + [str(src), "-o", str(obj)])
    return (str(flow.rel(obj)),
            {a: "section" if n in asm.section_labels else "absolute" for n, a in names.items()})


# The build's ELF header, written from the ELF and MIPS ABI specifications instead of taken from
# the disassembly: a MIPS executable (EM_MIPS) for the R5900 (EF_MIPS_NOREORDER, the 5900 and
# EABI64 flags, MIPS III: 0x20924001, what the toolchain's linker writes) with one loaded segment of
# code and data at 0x100000, on a page after the 0x1000 bytes of headers. finish() fills in the
# entry (found by its retail address, 0x100008) and the segment's sizes; there is no section
# header table.
ELF_HEADER = """\
.section .data, "wa"
.byte 0x7F, 0x45, 0x4C, 0x46, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0
.half 2, 8
.word 1, 0x100008, 0x34, 0, 0x20924001
.half 0x34, 0x20, 1, 0, 0, 0
.word 1, 0x1000, 0x100000, 0x100000, 0, 0, 7, 0x1000
.space 0x1000 - 0x54
"""
# The skeleton's objects for the disassembly's ELF header and the section headers after the image.
ELF_HEADER_OBJECT = "asm/%(key)s/data/elf_header.s.o(.data);"
ELF_TAIL_OBJECT = "asm/%(key)s/data/elf_tail.s.o(.data);"


def own_headers(ld_script, flow):
    """The script with the build's own ELF header in place of the disassembly's, and without the
    section headers retail has after the image (finish() leaves them out of a build that moved).
    Every version's header is the same but for the sizes, which finish() writes."""
    import c_layout
    src = flow.out / "elf_header.s"
    if not src.exists() or src.read_text() != ELF_HEADER:
        src.write_text(ELF_HEADER)
    obj = src.with_suffix(".s.o")
    if not obj.exists() or obj.stat().st_mtime < src.stat().st_mtime:
        run([tool("as")] + AS_FLAGS + [str(src), "-o", str(obj)])
    text = ld_script.read_text()
    header, tail = c_layout.skeleton_object(ELF_HEADER_OBJECT), c_layout.skeleton_object(ELF_TAIL_OBJECT)
    if header not in text or tail not in text:
        raise BuildError("%s has no ELF header and tail objects to replace" % ld_script.relative_to(ROOT))
    text = text.replace(header, "%s(.data);" % flow.rel(obj)).replace(tail, "")
    ld_script.write_text(text)


ANCHOR = re.compile(r"^__layout_(?:section_)?([0-9A-F]{8})$")


def finish(image, linked):
    """The linked executable as the loader takes it. Its headers start as the ones the link gave
    (the build's own, or the disassembly's elf_header.s): the program header gets the entry point
    and the sizes of the link, the loaded part ending before the zeros at its end; the game's code
    checksum words are computed again (matching/layout/<version>/checksums.tsv). The section header table after
    the image (the disassembly's elf_tail.s) describes retail's layout: where anything moved, it is
    left out."""
    import c_layout
    image = bytearray(image)
    syms = {s["name"]: s["value"] for s in linked.symbols if s["name"]}
    phoff, = struct.unpack_from("<I", image, 0x1C)
    _, offset, vaddr, _, old_filesz, old_memsz = struct.unpack_from("<IIIIII", image, phoff)
    # The header names the entry by the address it had there: the function of that address name.
    entry, = struct.unpack_from("<I", image, 0x18)
    names = [n for n in syms if c_layout.ADDRESS_NAME.match(n) and n.startswith("func_")
             and int(c_layout.ADDRESS_NAME.match(n).group(1), 16) == entry]
    if not names:
        raise ValueError("no function at the entry point 0x%X" % entry)
    load_end, image_end = syms["__layout_load_end"], syms["__layout_image_end"]
    while load_end > vaddr and image[offset + load_end - vaddr - 1] == 0:
        load_end -= 1  # the loader clears what follows the loaded part
    load_end = (load_end + 3) & -4
    struct.pack_into("<I", image, 0x18, syms[names[0]])
    struct.pack_into("<II", image, phoff + 16, load_end - vaddr, image_end - vaddr)
    moved = (load_end - vaddr, image_end - vaddr) != (old_filesz, old_memsz) or any(
        value != int(m.group(1), 16) for m, value in ((ANCHOR.match(n), v) for n, v in syms.items()) if m)
    if moved:
        del image[offset + load_end - vaddr:]
        struct.pack_into("<I", image, 0x20, 0)           # e_shoff
        struct.pack_into("<HHH", image, 0x2E, 0, 0, 0)    # e_shentsize, e_shnum, e_shstrndx
    # Each word closes its own range, which takes in the words before it: in address order.
    checksums = layout_tables.checksums()
    for start, length, word in sorted(checksums, key=lambda c: c[2]):
        at = syms[c_layout.checksum_word(word)]
        crc = zlib.crc32(bytes(image[offset + start - vaddr:offset + at - vaddr])) ^ 0xFFFFFFFF
        struct.pack_into("<I", image, offset + at - vaddr, crc)
    for start, length, _ in checksums:
        if zlib.crc32(bytes(image[offset + start - vaddr:offset + start - vaddr + syms[length]])) ^ 0xFFFFFFFF:
            raise ValueError("the code checksum from 0x%X does not come to zero" % start)
    return bytes(image)


if __name__ == "__main__":
    sys.exit(main())
