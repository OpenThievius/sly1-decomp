# SPDX-License-Identifier: CC0-1.0
"""Unit tests for the build's tools (tools/). They need no disc and no compiler."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import compile  # noqa: E402
import proprietary  # noqa: E402


class CompileTest(unittest.TestCase):
    def test_c_units_get_the_c_predefines(self):
        for cxx in ("-lang-c++", "-D__cplusplus", "-D__GNUG__=2"):
            self.assertIn(cxx, compile.CPP_DEFINES)
            self.assertNotIn(cxx, compile.C_DEFINES)
        self.assertIn("-D__GNUC__=2", compile.C_DEFINES)


class ProprietaryTest(unittest.TestCase):
    def setUp(self):
        self.check = proprietary.check_file

    def test_clean_source_passes(self):
        src = b"// SPDX-License-Identifier: CC0-1.0\n#include \"common.h\"\nint Add(int a, int b) { return a + b; }\n"
        self.assertEqual(self.check("src/add.cpp", src), [])
        self.assertEqual(self.check("matching/baserom/README.md", b"# discs\n"), [])
        self.assertEqual(self.check("toolchains/README.md", b"# compilers\n"), [])

    def test_binaries_and_data_dirs(self):
        self.assertTrue(self.check("SCUS_971.98.iso", b"x"))
        self.assertTrue(self.check("dump/disc.cue", b"FILE"))
        self.assertTrue(self.check("tools/cc1plus.exe", b"x"))
        self.assertTrue(self.check("matching/asm/us/text.s", b"x"))
        self.assertTrue(self.check("matching/baserom/us/notes.txt", b"x"))
        self.assertTrue(self.check("toolchains/gcc/README.md", b"x"))
        self.assertTrue(self.check("SCUS_971.98", b"\x7fELF" + bytes(60)))
        self.assertTrue(self.check("big.json", b"{}" + b" " * (600 * 1024)))

    def test_sdk_material(self):
        self.assertTrue(self.check("src/gs.cpp", b"#include <eekernel.h>\n"))
        self.assertTrue(self.check("src/gs.cpp", b'#include "sdk/libgraph.h"\n'))
        self.assertTrue(self.check("include/sifrpc.h", b"int x;\n"))
        self.assertTrue(self.check("src/x.c", b"/* Copyright (C) 2001 Sony " + b"Computer Entertainment Inc. */\n"))
        self.assertTrue(self.check("src/x.c", b"/* SCE " + b"CONFIDENTIAL */\n"))

    def test_retail_dumps(self):
        asm = b"glabel func_00100008\n    /* 1008 00100008 27BDFFF0 " + b"*/  addiu $sp, $sp, -0x10\n"
        self.assertTrue(self.check("notes/func.md", asm))
        line = b", ".join(b"0x%02X" % i for i in range(16)) + b"\n"
        self.assertTrue(self.check("src/table.c", line * 8))
        self.assertEqual(self.check("src/table.c", line * 7), [])


class ExitNoteTest(unittest.TestCase):
    """A failed compile step says its exit code, and names a crash of the compiler's stack."""

    def test_the_note_says_the_code_and_names_a_stack_crash(self):
        self.assertEqual(compile.exit_note(0), "")
        self.assertEqual(compile.exit_note(1), " (exit 1)")
        self.assertIn("1 MiB stack", compile.exit_note(-11))
        self.assertIn("1 MiB stack", compile.exit_note(0xC00000FD))


if __name__ == "__main__":
    unittest.main()
