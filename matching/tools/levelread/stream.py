# SPDX-License-Identifier: CC0-1.0
"""The level stream: LZSS unpacking as UnpackBufferedStream does it, and the reads of
buffered_stream.cpp (ReadBufferedU8 and the others), little-endian.

A level is unpacked whole into bytes first; Stream then reads it front to back. Reading past the
end raises StreamError, where retail would mark the stream failed (remaining = -1).
"""

import struct

WINDOW = 0x2000          # UNPACK_WINDOW_BYTES
WINDOW_MASK = WINDOW - 1
COPY_OFFSET_BITS = 13    # UNPACK_COPY_OFFSET_BITS
COPY_MIN_LENGTH = 3      # UNPACK_COPY_MIN_LENGTH


class StreamError(Exception):
    pass


def unpack(packed):
    """The bytes UnpackBufferedStream gives for the whole packed input.

    Retail unpacks into an 8 KiB scratchpad window, carrying what overflows its end into the next
    call; a copy reads window[src & 0x1FFF]. Within one window, an index below the write position
    holds this window's byte and an index at or above it still holds the previous window's, which
    is what `out[base + src]` and `out[base - WINDOW + src]` give here.
    """
    out = bytearray()
    base = 0                 # the stream offset of window[0]
    pos = 0                  # the write position in the window (may run into the overflow)
    flags = 0
    i = 0
    n = len(packed)
    while True:
        if pos >= WINDOW:    # the window is full: its overflow opens the next one
            base += WINDOW
            pos -= WINDOW
        flags >>= 1
        if not flags & 0x100:
            if i >= n:
                break
            flags = packed[i] | 0xFF00
            i += 1
        if i >= n:
            break
        low = packed[i]
        i += 1
        if flags & 1:
            out.append(low)
            pos += 1
            continue
        high = packed[i] if i < n else 0
        i += 1
        copy = low | (high << 8)
        length = (copy >> COPY_OFFSET_BITS) + COPY_MIN_LENGTH
        src = copy & WINDOW_MASK
        for _ in range(length):
            s = src & WINDOW_MASK
            out.append(out[base + s] if s < pos else out[base - WINDOW + s])
            src += 1
            pos += 1
    return bytes(out)


_S8 = struct.Struct("<b")
_U16 = struct.Struct("<H")
_S16 = struct.Struct("<h")
_U32 = struct.Struct("<I")
_S32 = struct.Struct("<i")
_F32 = struct.Struct("<f")
_F32X3 = struct.Struct("<3f")
_F32X4 = struct.Struct("<4f")


class Stream:
    """Reads an unpacked level (or any bytes) front to back, as the BufferedStream reads do."""

    def __init__(self, data, pos=0):
        self.data = data
        self.pos = pos

    def _take(self, n):
        p = self.pos
        if p + n > len(self.data):
            raise StreamError("read of %d bytes at 0x%X runs past the end (0x%X)" % (n, p, len(self.data)))
        self.pos = p + n
        return p

    @property
    def left(self):
        return len(self.data) - self.pos

    def bytes(self, n):
        """ReadBufferedStreamBytes."""
        p = self._take(n)
        return self.data[p:p + n]

    def skip(self, n):
        self._take(n)

    def u8(self):
        return self.data[self._take(1)]

    def s8(self):
        return _S8.unpack_from(self.data, self._take(1))[0]

    def u16(self):
        return _U16.unpack_from(self.data, self._take(2))[0]

    def s16(self):
        return _S16.unpack_from(self.data, self._take(2))[0]

    def u32(self):
        return _U32.unpack_from(self.data, self._take(4))[0]

    def s32(self):
        return _S32.unpack_from(self.data, self._take(4))[0]

    def f32(self):
        return _F32.unpack_from(self.data, self._take(4))[0]

    def vec3(self):
        """ReadBufferedVector3: three floats."""
        return _F32X3.unpack_from(self.data, self._take(12))

    def vec4(self):
        """ReadBufferedVector4: four floats."""
        return _F32X4.unpack_from(self.data, self._take(16))

    def rotation3(self):
        """ReadBufferedRotation3: three rows of three floats."""
        return (self.vec3(), self.vec3(), self.vec3())

    def matrix4(self):
        """ReadBufferedMatrix4: four rows of three floats (the fourth column is implied)."""
        return (self.vec3(), self.vec3(), self.vec3(), self.vec3())

    def align(self, alignment):
        """AlignBufferedStreamPosition: retail aligns its window pointer, which the unpack window's
        alignment makes the same as aligning the stream offset."""
        self.pos = (self.pos + alignment - 1) & -alignment

    def string(self):
        """ReadBufferedString: a u16 length, then that many bytes (no terminator on the disc)."""
        return self.bytes(self.u16())

    def wide_string(self):
        """ReadBufferedWideString (PAL): a u16 count, then that many 16-bit characters."""
        return self.bytes(2 * self.u16()).decode("utf-16-le", "replace")

    def skip_block(self):
        """SkipBufferedBlock: a u16 length and that many bytes."""
        self.skip(self.u16())

    def key_record(self):
        """ReadOptionalKeyRecord: a 32-byte disc record; (sector, size) it names, or None when its
        size is 0 (wordB ^ maskB)."""
        return decode_key_record(self.bytes(32))


def decode_key_record(raw):
    """(start sector, size in bytes) of a 32-byte key record, or None when the size is 0: word 0 ^
    word 5 is the sector, word 1 ^ word 7 the size (include/key_record.h, docs/DISC.md)."""
    w = struct.unpack_from("<8I", raw)
    size = w[1] ^ w[7]
    if size == 0:
        return None
    return (w[0] ^ w[5], size)
