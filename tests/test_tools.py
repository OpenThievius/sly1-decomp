# SPDX-License-Identifier: CC0-1.0
"""Unit tests for the build's tools (tools/). They need no disc and no compiler."""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import compile  # noqa: E402
import constructors  # noqa: E402
import proprietary  # noqa: E402
import toolchain  # noqa: E402


class CompileTest(unittest.TestCase):
    def test_c_units_get_the_c_predefines(self):
        for cxx in ("-lang-c++", "-D__cplusplus", "-D__GNUG__=2"):
            self.assertIn(cxx, compile.CPP_DEFINES)
            self.assertNotIn(cxx, compile.C_DEFINES)
        self.assertIn("-D__GNUC__=2", compile.C_DEFINES)

    def test_a_warning_keeps_its_place_and_an_ignored_one_takes_its_own_away(self):
        ignored = ("In file included from a.cpp:3:\ninclude/system.h: In function `void F(int)':\n"
                   "include/system.h:67: warning: asm operand 1 probably doesn't match constraints\n")
        real = "a.cpp: In function `void G()':\na.cpp:9: warning: unused\n"
        self.assertEqual(compile.warnings_of(ignored), "")
        self.assertEqual(compile.warnings_of(ignored + real), real.strip())


class ToolchainTest(unittest.TestCase):
    """tools/toolchain.py finds each release's programs in a folder of toolchain trees; the
    programs here are shell scripts that print a compiler's banner."""

    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="sly1-tc-"))
        self.addCleanup(shutil.rmtree, self.tmp)
        env = mock.patch.dict(os.environ, {"SLY1_TOOLCHAIN": str(self.tmp), "SLY1_LINUX_RUNNER": ""})
        env.start()
        self.addCleanup(env.stop)
        toolchain.release_tree.cache_clear()
        self.addCleanup(toolchain.release_tree.cache_clear)

    def program(self, path, banner="", executable=True):
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("#!/bin/sh\necho 'GNU C version %s (ee)' >&2\n" % banner)
        path.chmod(0o755 if executable else 0o644)
        return path

    def release(self, tree, release, banner):
        folder = self.tmp / tree / "lib" / "gcc-lib" / "ee" / release
        for name in ("cpp", "cc1", "cc1plus"):
            self.program(folder / name, banner)
        return folder

    def test_the_sn_build_is_picked_by_its_banner(self):
        self.release("a-sn-1.36", "2.95.3", "2.95.3 SN BUILD 1.36 for Playstation2")
        good = self.release("b-sn-1.14", "2.95.3", "2.95.3 SN BUILD 1.14 for Playstation2")
        self.assertEqual(toolchain.program("2.95.3", "cc1plus")[-1], str((good / "cc1plus").resolve()))

    def test_the_assembler_is_the_one_of_the_991111_tree(self):
        self.release("a-01", "2.9-ee-991111-01", "2.9-ee-991111-01")
        self.program(self.tmp / "a-01" / "ee" / "bin" / "as")
        self.release("b-991111b", "2.9-ee-991111", "2.9-ee-991111b/r4")
        good = self.program(self.tmp / "b-991111b" / "ee" / "bin" / "as")
        self.assertEqual(toolchain.assembler()[-1], str(good.resolve()))

    def test_the_libraries_take_the_assembler_that_built_them(self):
        self.release("b-991111b", "2.9-ee-991111", "2.9-ee-991111b/r4")
        own = str(self.program(self.tmp / "b-991111b" / "ee" / "bin" / "as").resolve())

        def assembler(rel, release="2.9-ee-991111"):
            return compile.tools(release, compile.ROOT / rel).assembler[-1]
        with mock.patch.object(toolchain, "slot_filling_assembler", return_value=["june"]):
            self.assertEqual(assembler("src/sdk/pad.c"), "june")
            self.assertEqual(assembler("src/sdk/graph.c"), own)
            self.assertEqual(assembler("src/libm/sine.c", "2.9-ee-991111-01"), own)
        self.assertEqual(assembler("src/sdk/pad.c"), own)   # a toolchain without it

    def test_the_stamp_changes_with_the_programs_alone(self):
        folder = self.release("a", "2.95.3", "2.95.3 SN BUILD 1.14 for Playstation2")
        stamp = self.tmp / "out" / "toolchain.txt"
        toolchain.stamp(stamp)
        os.utime(stamp, (1, 1))
        toolchain.stamp(stamp)
        self.assertEqual(stamp.stat().st_mtime, 1)
        self.program(folder / "cc1plus", "2.95.3 SN BUILD 1.14, built again")
        toolchain.stamp(stamp)
        self.assertGreater(stamp.stat().st_mtime, 1)

    def test_a_temporary_folder_is_named_by_its_real_path(self):
        real, link = self.tmp / "real", self.tmp / "link"
        real.mkdir()
        link.symlink_to(real)
        with mock.patch.object(tempfile, "tempdir", str(link)), toolchain.temporary_directory("x-") as tmp:
            self.assertEqual(Path(tmp).parent, real.resolve())

    def test_a_windows_program_is_used_over_a_linux_file_that_cannot_run(self):
        folder = self.tmp / "sdk" / "lib" / "gcc-lib" / "ee" / "2.95.3"
        self.program(folder / "cc1plus", executable=False)
        windows = self.program(folder / "cc1plus.exe")
        with mock.patch.dict(os.environ, {"SLY1_RUNNER": "runner"}):
            self.assertEqual(toolchain.program("2.95.3", "cc1plus"), ["runner", str(windows)])


class ConstructorsTest(unittest.TestCase):
    def test_the_marked_functions_are_those_the_version_compiles(self):
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "unit.cpp"
            src.write_text("void Plain(void) __attribute__((constructor));\n"
                           "void Listed(void) __attribute__((unused, __constructor__));\n"
                           "void Last(s32 a) __attribute__((destructor));\n"
                           "void Quiet(void) __attribute__((noreturn));\n"
                           "// void Said(void) __attribute__((constructor));\n"
                           "/* void Told(void)\n   __attribute__((constructor)); */\n"
                           "#ifdef VERSION_EU\nvoid Pal(void) __attribute__((constructor));\n#endif\n")
            self.assertEqual(constructors.attributed(src),
                             {"constructor": ["Plain", "Listed"], "destructor": ["Last"]})
            self.assertEqual(constructors.attributed(src, "eu")["constructor"], ["Plain", "Listed", "Pal"])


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
        self.assertTrue(self.check("notes/text.dat", b"\x01\0\x02\0"))
        self.assertEqual(self.check("branding/icon.png", b"\x89PNG\r\n\x1a\n\0\0"), [])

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

    def test_a_dump_is_found_in_any_layout(self):
        for form, size in (("0x%02x", 1), ("0x%04X", 2), ("0x%08X", 4)):
            for per_line in (1, 8, 12, 1000):
                def dump(total):
                    words = [form % i for i in range(total // size)]
                    return ",\n".join(", ".join(words[i:i + per_line])
                                      for i in range(0, len(words), per_line)).encode()
                self.assertTrue(self.check("src/table.c", dump(128)), (form, per_line))
                self.assertEqual(self.check("src/table.c", dump(120)), [], (form, per_line))
        self.assertTrue(self.check("src/code.s", b"\t.word 0x27BDFFF0 # x\n".replace(b" # x", b" /* x */") * 32))

    def test_known_data_may_not_grow(self):
        path, size = "src/game/global_tables.cpp", proprietary.KNOWN_DATA["src/game/global_tables.cpp"]
        self.assertEqual(self.check(path, b"0x00000000, " * (size // 4)), [])
        self.assertTrue(self.check(path, b"0x00000000, " * (size // 4 + 1)))


class ProprietaryScanTest(unittest.TestCase):
    """What proprietary.py finds in a repository's index and commits, whatever the disk holds."""

    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="sly1-git-"))
        self.addCleanup(shutil.rmtree, self.root)
        self.git("init", "-q")
        (self.root / "a.txt").write_text("text\n")
        self.commit("first")

    def git(self, *args):
        subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false", *args],
                       cwd=self.root, check=True, capture_output=True)

    def commit(self, message):
        self.git("add", "-A")
        self.git("commit", "-q", "-m", message)

    def test_a_staged_file_is_checked_whatever_the_disk_holds(self):
        dump = self.root / "notes"
        dump.write_bytes(b"\x7fELF" + bytes(60))
        self.git("add", "notes")
        dump.write_text("clean\n")
        self.assertEqual(len(proprietary.scan(self.root)), 1)
        dump.unlink()
        self.assertEqual(len(proprietary.scan(self.root)), 1)
        self.git("rm", "-q", "--cached", "notes")
        self.assertEqual(proprietary.scan(self.root), [])

    def test_what_a_file_no_longer_holds_is_not_staged(self):
        # Committed before, taken out on disk: the index still has the last commit's.
        (self.root / "notes").write_bytes(b"\x7fELF" + bytes(60))
        self.commit("second")
        (self.root / "notes").write_text("clean\n")
        self.assertEqual(proprietary.scan(self.root), [])

    def test_a_repository_without_a_commit(self):
        shutil.rmtree(self.root / ".git")
        self.git("init", "-q")
        (self.root / "notes").write_bytes(b"\x7fELF" + bytes(60))
        self.git("add", "notes")
        (self.root / "notes").unlink()
        self.assertEqual(len(proprietary.scan(self.root)), 1)

    def test_a_commit_is_checked_though_a_later_one_removes_the_file(self):
        (self.root / "notes").write_bytes(b"\x7fELF" + bytes(60))
        (self.root / "link").symlink_to("a.txt")
        self.commit("second")
        (self.root / "notes").unlink()
        (self.root / "link").unlink()
        self.commit("third")
        self.assertEqual(proprietary.scan(self.root), [])
        self.assertEqual(len(proprietary.scan_commits(self.root, "HEAD~2")), 2)
        self.assertEqual(proprietary.scan_commits(self.root, "HEAD~1"), [])


class ExitNoteTest(unittest.TestCase):
    """A failed compile step says its exit code, and names a crash of the compiler's stack."""

    def test_the_note_says_the_code_and_names_a_stack_crash(self):
        self.assertEqual(compile.exit_note(0), "")
        self.assertEqual(compile.exit_note(1), " (exit 1)")
        self.assertIn("1 MiB stack", compile.exit_note(-11))
        self.assertIn("1 MiB stack", compile.exit_note(0xC00000FD))


if __name__ == "__main__":
    unittest.main()
