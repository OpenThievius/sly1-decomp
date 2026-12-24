# SPDX-License-Identifier: CC0-1.0
"""Unit tests for tools/modern_check.py: the rewriting of g++'s operators and the sorting of errors."""
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import modern_check  # noqa: E402


class SanitizeTest(unittest.TestCase):
    def test_minimum_and_maximum_operators_keep_their_columns(self):
        src = "x = a <? b; y = c >? d; n >?= s; m <?= t;"
        out = modern_check.sanitize(src)
        self.assertEqual(len(out), len(src))
        self.assertNotIn("<?", out)
        self.assertNotIn(">?", out)

    def test_strings_comments_and_shifts_are_left_alone(self):
        for src in ('s = "<?";', "// a <? b\n", "/* c >? d */", "x = a << 2; y = b >> 1;", "c = '?';"):
            self.assertEqual(modern_check.sanitize(src), src)

    def test_a_string_broken_over_a_line_is_closed_and_reopened(self):
        self.assertEqual(modern_check.sanitize('s = "a\nb";'), 's = "a"\n"b";')


class ClassifyTest(unittest.TestCase):
    def test_the_ps2_helpers_errors_are_not_the_ports(self):
        self.assertTrue(modern_check.PS2.search("invalid output constraint '=j' in asm"))
        self.assertTrue(modern_check.PS2.search("unknown register name 'vf26' in asm"))
        self.assertFalse(modern_check.PS2.search("unknown type name 'BaseObject'"))
        self.assertIn("include/vu0.h", modern_check.HELPERS)


class CompileUnitTest(unittest.TestCase):
    def compile(self, clang, text):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "unit.cpp").write_text(text)
            return modern_check.compile_unit(clang, tmp, "unit.cpp")

    @unittest.skipUnless(os.environ.get("CLANG") or shutil.which("clang"), "needs clang")
    def test_a_missing_header_is_a_port_error(self):
        clang = os.environ.get("CLANG") or shutil.which("clang")
        errors = self.compile(clang, '#include "not_there.h"\nint x;\n')
        self.assertEqual([(line, kind) for _, _, line, kind, _ in errors], [(1, "port")])
        self.assertEqual(self.compile(clang, "int x;\n"), [])

    def test_a_clang_that_fails_is_no_clean_unit(self):
        with self.assertRaises(modern_check.ClangError):
            self.compile(shutil.which("false"), "int x;\n")


if __name__ == "__main__":
    unittest.main()
