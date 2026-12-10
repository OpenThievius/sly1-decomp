# SPDX-License-Identifier: CC0-1.0
"""Build a version's executable.

    python3 tools/build.py [--version us] [-j N] [--clean [--vu-source FILE]]

Assembles every .s splat wrote under asm/<version>/, turns splat's binary
units into objects, and for the primary version (us) compiles the files of
src/ that changed and links them, in retail's order, with what is left of the
disassembly (tools/c_layout.py). Edited source builds too: whatever follows an
edit moves along, the program header takes the new sizes, and the game's four
code checksums are computed again, so build/us/SCUS_971.98 runs either way.
It ends with `built: build/us/SCUS_971.98`. Whether that is retail's executable
is tools/verify.py's question; it runs this build first. Needs
tools/setup_asm.py run first, and GNU binutils for mips (MIPS_PREFIX, default
mips-linux-gnu-).

--clean builds build/us/clean/SCUS_971.98, which takes no code from the
disassembly: the original assembly functions come from src/clean/, the
linker's remnants are left out, and the VU microprograms of .vutext are
assembled from src/clean/vu/section.vsm by tools/vu.py (docs/CLEAN_BUILD.md).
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

sys.path.insert(0, str(Path(__file__).resolve().parent))
import elf as elf_file  # noqa: E402
import versions  # noqa: E402

ROOT = versions.ROOT
PREFIX = os.environ.get("MIPS_PREFIX", "mips-linux-gnu-")
AS_FLAGS = ["-EL", "-march=r5900", "-mabi=eabi", "-G0", "-no-pad-sections", "-I", str(ROOT / "include")]


def tool(name):
    path = shutil.which(PREFIX + name)
    if not path:
        raise SystemExit("error: %s%s not found; install GNU binutils for mips (docs/BUILDING.md)" % (PREFIX, name))
    return path


def run(cmd):
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode:
        raise RuntimeError("%s\n%s%s" % (" ".join(map(str, cmd)), proc.stdout, proc.stderr))
    return proc


def objects_of(ld_script):
    """The object paths splat's linker script names, relative to the root."""
    return sorted(set(re.findall(r"^\s*(build/\S+?\.o)\(", ld_script.read_text(), re.M)))


def source_of(obj, key):
    """build/<v>/asm/...s.o -> asm/...s; build/<v>/assets/x.bin.o -> assets/x.bin."""
    rel = Path(obj).relative_to(Path("build") / key)
    return ROOT / str(rel)[:-2]


def build_object(obj, key):
    src = source_of(obj, key)
    out = ROOT / obj
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.exists() and out.stat().st_mtime >= src.stat().st_mtime:
        return
    if src.suffix != ".s":
        # A binary unit: wrap it in .incbin, so its object has the same ABI flags as the rest.
        wrapper = out.with_suffix(".s")
        wrapper.write_text('.section .data, "wa"\n.incbin "%s"\n' % src)
        src = wrapper
    run([tool("as")] + AS_FLAGS + [str(src), "-o", str(out)])


def build_run(src):
    out = src.with_suffix(".s.o")
    if not out.exists() or out.stat().st_mtime < src.stat().st_mtime:
        run([tool("as")] + AS_FLAGS + [str(src), "-o", str(out)])
        # GNU as aligns a MIPS .text to 16; a run starts wherever its first function does
        # (8-byte aligned, or 4 in the libraries), so its section asks for no more than that.
        import c_layout
        start = int(src.stem.split("_")[-1], 16)
        section = "." + src.parent.name if src.parent.name in ("rodata", "data", "bss") else ".text"
        align = c_layout.run_align(start, section)
        run([tool("objcopy"), "--set-section-alignment", "%s=%d" % (section, align), str(out)])


class BuildError(Exception):
    pass


def build(key, jobs, clean=False, retail_asm=(), vu_source=None):
    """Builds the version's executable. Returns (its path, the C functions placed, the C globals
    placed: tools/c_layout.py's lists, empty but for the primary version). clean: the clean build
    (the primary version only), in build/<key>/clean/; retail_asm: shared files whose original
    assembly it takes from the disassembly after all (c_layout.compile_sources); vu_source: the
    clean build's section source of the VU microprograms (VU_SOURCE by default)."""
    v = versions.get(key)
    name = v["boot"]["name"]
    out_dir = ROOT / "build" / key
    ld_script = out_dir / ("%s.splat.ld" % name)
    if clean and key != versions.primary():
        raise BuildError("the clean build is the primary version's (%s)" % versions.primary())
    if clean:
        # Retail's layout as config/us/clean/ gives it (tools/clean_layout.py): no splat output.
        ld_script = CLEAN_SCRIPT
    elif not ld_script.exists():
        raise BuildError("%s is missing; run python3 tools/setup_asm.py --version %s"
                         % (ld_script.relative_to(ROOT), key))
    placed, data_placed = [], []
    try:
        if key == versions.primary():
            import c_layout
            objects = c_layout.compile_sources(jobs, clean=clean, retail_asm=retail_asm)
            vutext = None
            if clean:
                out_dir = out_dir / "clean"
                out_dir.mkdir(parents=True, exist_ok=True)
                check_clean(objects, retail_asm)
                vutext = clean_vutext(key, out_dir, Path(vu_source) if vu_source else VU_SOURCE)
            ld_script, runs, placed, data_placed = c_layout.layout(ld_script, objects, out_dir, clean, vutext)
            if clean:
                clean_headers(ld_script, out_dir)
        objs = [o for o in objects_of(ld_script) if not o.startswith(("build/%s/src/" % key, "build/%s/text/" % key, "build/%s/data/" % key,
                                                                "build/%s/bss/" % key, "build/%s/rodata/" % key,
                                                                "build/%s/clean/" % key))]
        with ThreadPoolExecutor(jobs) as pool:
            list(pool.map(lambda o: build_object(o, key), objs))
            if key == versions.primary():
                list(pool.map(build_run, runs))
        elf = out_dir / ("%s.elf" % name)
        flat = out_dir / name
        # The primary version's script defines splat's names itself, relative to the image.
        scripts = [ld_script] + ([] if key == versions.primary() else
                                 [p for p in (out_dir / "undefined_syms_auto.txt", out_dir / "undefined_funcs_auto.txt")
                                  if p.exists()])
        cmd = [tool("ld"), "-EL", "-o", str(elf), "-Map", str(out_dir / ("%s.map" % name)), "--no-check-sections"]
        for s in scripts:
            cmd += ["-T", str(s)]
        run(cmd)
        run([tool("objcopy"), "-O", "binary", str(elf), str(flat)])
        if key == versions.primary():
            flat.write_bytes(finish(key, flat.read_bytes(), elf_file.Elf(elf.read_bytes())))
    except Exception as e:  # LayoutError, RuntimeError, ValueError
        raise BuildError(str(e))
    return flat, placed, data_placed


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--version", default=versions.primary(), choices=sorted(versions.versions()))
    parser.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 4)
    parser.add_argument("--clean", action="store_true", help="build without code from the disassembly")
    parser.add_argument("--retail-asm", action="append", default=[], metavar="FILE",
                        help="with --clean: take FILE's original assembly from the disassembly after all")
    parser.add_argument("--vu-source", metavar="FILE",
                        help="with --clean: the VU microprograms' section source (default %s)"
                        % VU_SOURCE.relative_to(ROOT))
    args = parser.parse_args(argv)
    try:
        flat, _, _ = build(args.version, args.jobs, args.clean, args.retail_asm, args.vu_source)
    except BuildError as e:
        print("error: %s" % e)
        return 1
    print("built: %s" % flat.relative_to(ROOT))
    return 0


def check_clean(objects, retail_asm=()):
    """The clean build's objects define every original assembly function (config/us/original_asm.tsv,
    kind handwritten) and every function splat names by address (config/us/clean/symbols.tsv),
    each once: one left to its retail address would point into nothing. Those of the files taken
    with their retail assembly (retail_asm) count as defined."""
    import csv
    import clean_layout
    kept = {(ROOT / f).resolve() for f in retail_asm}
    clean = {src: obj for src, obj in objects.items()
             if (ROOT / "src" / "clean") in src.parents or src.resolve() in kept}
    owners = {}
    for src, obj in clean.items():
        for s in elf_file.Elf(obj.read_bytes()).symbols:
            if s["name"] and s["bind"] in (1, 2) and s["shndx"] not in (elf_file.SHN_UNDEF, 0xFFF1):
                owners.setdefault(s["name"], []).append(src.relative_to(ROOT))
    with open(ROOT / "config" / "us" / "original_asm.tsv") as f:
        need = {r["name"] for r in csv.DictReader(f, delimiter="\t") if r["kind"] == "handwritten"}
    need |= {l.split("=")[0].strip() for l in clean_layout.symbols_text("func").splitlines() if "=" in l}
    missing = sorted(n for n in need if n not in owners)
    twice = sorted(n for n, srcs in owners.items() if len(srcs) > 1)
    if missing or twice:
        raise BuildError("src/clean/ %s" % "; ".join(
            (["defines no %s" % ", ".join(missing[:8]) + (" (and %d more)" % (len(missing) - 8) if len(missing) > 8 else "")] if missing else []) +
            (["defines %s twice" % ", ".join(twice)] if twice else [])))


CLEAN_SCRIPT = ROOT / "config" / "us" / "clean" / "script.ld"


# The clean build's .vutext: our own microprograms (docs/VU_MICROCODE.md), assembled by tools/vu.py.
VU_SOURCE = ROOT / "src" / "clean" / "vu" / "section.vsm"


def clean_vutext(key, out_dir, source):
    """Assembles the VU microprograms' section source for `key` into build/<key>/clean/vu/vutext.s.o.
    Each name the source exports goes by its address name (config/names/: g_flushBatchProgram is
    D_000018C0): its section labels mark the EE's addresses in the section, its image labels are
    absolute symbols, the VU addresses the EE passes to MSCAL. Returns (the object, relative to
    the root, {address name: section label or absolute})."""
    import c_layout
    import symbols
    import vu
    try:
        asm = vu.assemble(source.read_text(encoding="utf-8"), str(source), vu.version_defines(key))
    except OSError as e:
        raise BuildError("cannot read the VU section source %s: %s" % (source, e.strerror))
    except vu.AsmError as e:
        raise BuildError(str(e))
    names = {n: symbols.canonical(n) for n in asm.exports}
    unnamed = sorted(n for n, a in names.items() if not c_layout.ADDRESS_NAME.match(a))
    if unnamed:
        raise BuildError("%s exports %s, which config/names/ gives no address name" % (source, ", ".join(unnamed)))
    src = out_dir / "vu" / "vutext.s"
    src.parent.mkdir(parents=True, exist_ok=True)
    text = asm.gas(".vutext", names)
    if not src.exists() or src.read_text() != text:
        src.write_text(text)
    obj = src.with_suffix(".s.o")
    if not obj.exists() or obj.stat().st_mtime < src.stat().st_mtime:
        run([tool("as")] + AS_FLAGS + [str(src), "-o", str(obj)])
    return (str(obj.relative_to(ROOT)),
            {a: "section" if n in asm.section_labels else "absolute" for n, a in names.items()})


# The clean build's ELF header, written from the ELF and MIPS ABI specifications instead of taken
# from the disassembly: a MIPS executable (EM_MIPS) for the R5900 (EF_MIPS_NOREORDER, the 5900 and
# EABI64 flags, MIPS III: 0x20924001, what the toolchain's linker writes) with one loaded segment of
# code and data at 0x100000, on a page after the 0x1000 bytes of headers. finish() fills in the
# entry (found by its retail address, 0x100008) and the segment's sizes; there is no section
# header table.
CLEAN_ELF_HEADER = """\
.section .data, "wa"
.byte 0x7F, 0x45, 0x4C, 0x46, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0
.half 2, 8
.word 1, 0x100008, 0x34, 0, 0x20924001
.half 0x34, 0x20, 1, 0, 0, 0
.word 1, 0x1000, 0x100000, 0x100000, 0, 0, 7, 0x1000
.space 0x1000 - 0x54
"""
ELF_HEADER_OBJECT = "build/us/asm/us/data/elf_header.s.o(.data);"
ELF_TAIL_OBJECT = "build/us/asm/us/data/elf_tail.s.o(.data);"


def clean_headers(ld_script, out_dir):
    """The clean build's script with its own ELF header in place of the disassembly's, and without
    the section headers retail has after the image (finish() leaves them out of a build that moved)."""
    src = out_dir / "elf_header.s"
    if not src.exists() or src.read_text() != CLEAN_ELF_HEADER:
        src.write_text(CLEAN_ELF_HEADER)
    obj = src.with_suffix(".s.o")
    if not obj.exists() or obj.stat().st_mtime < src.stat().st_mtime:
        run([tool("as")] + AS_FLAGS + [str(src), "-o", str(obj)])
    text = ld_script.read_text()
    if ELF_HEADER_OBJECT not in text or ELF_TAIL_OBJECT not in text:
        raise BuildError("%s has no ELF header and tail objects to replace" % ld_script.relative_to(ROOT))
    text = text.replace(ELF_HEADER_OBJECT, "%s(.data);" % obj.relative_to(ROOT)).replace(ELF_TAIL_OBJECT, "")
    ld_script.write_text(text)


ANCHOR = re.compile(r"^__layout_(?:section_)?([0-9A-F]{8})$")


def finish(key, image, linked):
    """The linked executable as the loader takes it. Its headers start as the ones the disassembly
    gave (asm/<key>/data/elf_header.s): the program header gets the entry point and the sizes of
    the link, the loaded part ending before the zeros at its end; the game's code checksum words
    are computed again (tools/c_layout.py CHECKSUMS). The section header table after the image
    (elf_tail.s) describes the disassembly's layout: where anything moved, it is left out."""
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
    for start, length, word in sorted(c_layout.CHECKSUMS, key=lambda c: c[2]):
        at = syms[c_layout.checksum_word(word)]
        crc = zlib.crc32(bytes(image[offset + start - vaddr:offset + at - vaddr])) ^ 0xFFFFFFFF
        struct.pack_into("<I", image, offset + at - vaddr, crc)
    for start, length, _ in c_layout.CHECKSUMS:
        if zlib.crc32(bytes(image[offset + start - vaddr:offset + start - vaddr + syms[length]])) ^ 0xFFFFFFFF:
            raise ValueError("the code checksum from 0x%X does not come to zero" % start)
    return bytes(image)


if __name__ == "__main__":
    sys.exit(main())
