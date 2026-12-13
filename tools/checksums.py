# SPDX-License-Identifier: CC0-1.0
"""Write the words that bring the game's code checks to zero, and the executable.

    python3 tools/checksums.py LINKED.elf OUT

The game checks its own code four times (VerifyCodeChecksum, the movie player, the CodeChecksum
object and StepMemoryChecksum): each reads a CRC-32 of the image from a fixed start to the end of
its word of g_codeChecksumWords, and the check passes when it comes to zero. The length each
reads is the address of a symbol link/sly1.ld sets (its word's end less its start), so every
link gives the checks their ranges; this writes each word so that its range's CRC-32 is zero, in
the order the words lie (each range takes in the words before its own), and checks the result.
"""

import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import elf  # noqa: E402

WORDS = "g_codeChecksumWords"
# Each word's length symbol, in the order of the words.
LENGTHS = ("g_codeChecksumSize", "g_movieChecksumLength", "g_codeChecksumLength", "g_memoryChecksumLength")


def file_offset(image, addr):
    """The file offset of a loaded address: the segment of the program header that holds it."""
    phoff, = struct.unpack_from("<I", image, 0x1C)
    phentsize, phnum = struct.unpack_from("<HH", image, 0x2A)
    for i in range(phnum):
        kind, offset, vaddr, _, filesz, _ = struct.unpack_from("<IIIIII", image, phoff + i * phentsize)
        if kind == 1 and vaddr <= addr < vaddr + filesz:
            return offset + addr - vaddr
    raise ValueError("0x%X is in no loaded segment" % addr)


def fix(image):
    image = bytearray(image)
    syms = {s["name"]: s["value"] for s in elf.Elf(bytes(image)).symbols if s["name"]}
    missing = [n for n in (WORDS,) + LENGTHS if n not in syms]
    if missing:
        raise ValueError("the link defines no %s" % ", ".join(missing))
    for i, length in enumerate(LENGTHS):
        word = syms[WORDS] + 4 * i
        start = word + 4 - syms[length]
        lo, at = file_offset(image, start), file_offset(image, word)
        if at - lo != word - start:
            raise ValueError("the range of %s spans more than one segment" % length)
        crc = zlib.crc32(bytes(image[lo:at])) ^ 0xFFFFFFFF
        struct.pack_into("<I", image, at, crc)
        if zlib.crc32(bytes(image[lo:at + 4])) ^ 0xFFFFFFFF:
            raise ValueError("the check of %s does not come to zero" % length)
    return bytes(image)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if len(argv) != 2:
        print(__doc__.split("\n\n")[1].strip())
        return 2
    try:
        Path(argv[1]).write_bytes(fix(Path(argv[0]).read_bytes()))
    except ValueError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
