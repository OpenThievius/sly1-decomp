# SPDX-License-Identifier: CC0-1.0
"""Build a version's executable.

    python3 tools/build.py [--version us] [-j N]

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


def build(key, jobs):
    """Builds the version's executable. Returns (its path, the C functions placed, the C globals
    placed: tools/c_layout.py's lists, empty but for the primary version)."""
    v = versions.get(key)
    name = v["boot"]["name"]
    out_dir = ROOT / "build" / key
    ld_script = out_dir / ("%s.splat.ld" % name)
    if not ld_script.exists():
        raise BuildError("%s is missing; run python3 tools/setup_asm.py --version %s"
                         % (ld_script.relative_to(ROOT), key))
    placed, data_placed = [], []
    try:
        if key == versions.primary():
            import c_layout
            objects = c_layout.compile_sources(jobs)
            ld_script, runs, placed, data_placed = c_layout.layout(ld_script, objects)
        objs = [o for o in objects_of(ld_script) if not o.startswith(("build/%s/src/" % key, "build/%s/text/" % key, "build/%s/data/" % key,
                                                                "build/%s/bss/" % key, "build/%s/rodata/" % key))]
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
    args = parser.parse_args(argv)
    try:
        flat, _, _ = build(args.version, args.jobs)
    except BuildError as e:
        print("error: %s" % e)
        return 1
    print("built: %s" % flat.relative_to(ROOT))
    return 0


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
