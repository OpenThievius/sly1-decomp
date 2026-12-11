# SPDX-License-Identifier: CC0-1.0
"""Unit tests for the build's tools (tools/). They need no disc and no compiler."""

import contextlib
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
import c_layout  # noqa: E402
import compile  # noqa: E402
import layout_tables  # noqa: E402
import short_loops  # noqa: E402
import versions  # noqa: E402
import volatile_slots  # noqa: E402


class VersionsTest(unittest.TestCase):
    def test_table(self):
        table = versions.versions()
        self.assertIn(versions.primary(), table)
        for key, v in table.items():
            for field in ("title", "region", "serial", "role", "boot", "disc"):
                self.assertIn(field, v, key)
            self.assertIn(v["role"], ("primary", "secondary", "reference"))
            self.assertRegex(v["boot"]["sha1"], "^[0-9a-f]{40}$")
        self.assertEqual(table[versions.primary()]["role"], "primary")

    def test_asm_files_counts_only_source_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            asm, game = root / "src" / "asm", root / "src" / "game"
            asm.mkdir(parents=True)
            game.mkdir(parents=True)
            (game / "a.cpp").write_text("")
            (asm / "a.s").write_text("")
            # an editor's swap file and backup, a dotfile and a folder are not the build's
            for name in (".a.s.swp", "a.s~", ".keep"):
                (asm / name).write_text("")
            (asm / "notes").mkdir()
            table = root / "asm_files.tsv"
            table.write_text("file\tshared\nsrc/asm/a.s\tsrc/game/a.cpp\n")
            with mock.patch.object(versions, "ROOT", root), mock.patch.object(versions, "ASM_FILES", table):
                self.assertEqual(versions.asm_files(), [(asm / "a.s", game / "a.cpp")])
                (asm / "b.cpp").write_text("")
                with self.assertRaisesRegex(ValueError, r"has no row for src/asm/b\.cpp$"):
                    versions.asm_files()

    def test_sources_take_c_files(self):
        found = versions.sources()
        self.assertIn(versions.ROOT / "src" / "sdk" / "throw.c", found)
        self.assertTrue(all(p.suffix in (".cpp", ".c") for p in found))

    def test_c_units_get_the_c_predefines(self):
        for cxx in ("-lang-c++", "-D__cplusplus", "-D__GNUG__=2"):
            self.assertIn(cxx, compile.CPP_DEFINES)
            self.assertNotIn(cxx, compile.C_DEFINES)
        self.assertIn("-D__GNUC__=2", compile.C_DEFINES)


class VersionUnitTest(unittest.TestCase):
    def test_a_file_that_never_names_the_version_is_still_built_as_its_unit(self):
        """PAL's build compiles every file it links with VERSION_EU defined: a type or a constant of
        a header may differ though the file's own text never names PAL."""
        src = versions.ROOT / "src" / "game" / "agent.cpp"
        self.assertNotIn("VERSION_", src.read_text())
        flow = c_layout.VersionFlow("eu")
        with tempfile.TemporaryDirectory() as tmp, mock.patch.object(c_layout.cc, "compile_file") as cc:
            flow.out = Path(tmp)
            flow.compile(src, Path(tmp) / "agent.o")
            unit = Path(cc.call_args[0][0])
            self.assertEqual(unit.read_text(), "#define VERSION_EU 1\n" + src.read_text())


class ProprietaryTest(unittest.TestCase):
    def setUp(self):
        sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))
        import proprietary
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


class AbsoluteAliasTest(unittest.TestCase):
    def test_short_names_get_their_eight_digit_spelling(self):
        text = "D_10 = 0x10;\nD_FA0 = 0xFA0;\nD_00000FD8 = 0xFD8;\nsomething_else = 0x20;\n"
        self.assertEqual(c_layout.absolute_aliases(text), {"D_00000010": "D_10", "D_00000FA0": "D_FA0"})


class RunAlignmentTest(unittest.TestCase):
    def test_a_run_needs_only_the_alignment_its_directives_ask_for(self):
        self.assertEqual(c_layout.run_alignment(["glabel a", "nop"]), 4)
        self.assertEqual(c_layout.run_alignment([".align 3", "glabel a", ".align 2", "nop"]), 8)
        self.assertEqual(c_layout.run_alignment(["  .align 4"]), 16)

    def test_a_data_run_keeps_the_alignment_of_its_address_up_to_a_sections(self):
        self.assertEqual(c_layout.run_align(0x2BE510, ".bss"), 16)
        self.assertEqual(c_layout.run_align(0x27B340, ".data"), 64)
        self.assertEqual(c_layout.run_align(0x27B300, ".bss"), c_layout.SECTION_ALIGN)
        self.assertEqual(c_layout.run_align(0x2BE48C, ".rodata"), 4)
        self.assertEqual(c_layout.run_align(0x2BE48D, ".data"), 1)

    def test_a_code_run_asks_for_8_or_4(self):
        self.assertEqual(c_layout.run_align(0x100100, ".text"), 8)
        self.assertEqual(c_layout.run_align(0x100104, ".text"), 4)

    def test_the_script_aligns_addresses_not_offsets_in_the_output_section(self):
        script = c_layout.Script(c_layout.Flow())
        lines = script.place(0x27B340, "build/bss/run_0027B340.s.o", ".bss")
        self.assertEqual(lines[0].strip(), ". = ALIGN(64);")
        self.assertEqual(script.anchors, [(0x27B340, "__layout_0027B340")])


class RelocatorTest(unittest.TestCase):
    ANCHORS = [(0x100000, "__layout_00100000"), (0x200000, "__layout_section_00200000"),
               (0x200040, "__layout_00200040"), (0x200040, "__layout_section_00200040")]
    # nested and touching spans: D_00200010 holds D_00200020, which ends where D_00200030 starts
    DEFINED = {"D_00200010": (".data", 0x40), "D_00200020": (".data", 0x10), "D_00200030": (".data", 4),
               "D_00200080": (".data", 8), "D_00200090": (".data", 0), "D_002000A0": ("common", 0),
               "D_002000C0": (".data", 4)}

    def linear(self, relocator, addr):
        """The search the relocator made before bisect: every span and anchor, one by one."""
        inside = [s for s in relocator.spans if s[0] <= addr < s[1]]
        if inside:
            start, _, name = max(inside)
        else:
            before = [a for a in relocator.anchors if a[0] <= addr]
            if not before:
                raise c_layout.LayoutError("no anchor before 0x%08X" % addr)
            start, name = before[-1]
        return name if addr == start else "%s + 0x%X" % (name, addr - start)

    def test_bisect_finds_what_a_scan_of_every_span_and_anchor_finds(self):
        with mock.patch.object(layout_tables, "functions", return_value={}):
            relocator = c_layout.Relocator(self.DEFINED, self.ANCHORS, 0x200100)
        for addr in range(0x1FFFF0, 0x200100):
            self.assertEqual(relocator.expression(addr), self.linear(relocator, addr), hex(addr))
        self.assertEqual(relocator.expression(0x200024), "D_00200020 + 0x4")
        self.assertEqual(relocator.expression(0x200030), "D_00200030")
        self.assertEqual(relocator.expression(0x200034), "D_00200010 + 0x24")
        self.assertEqual(relocator.expression(0x20004C), "D_00200010 + 0x3C")
        self.assertEqual(relocator.expression(0x200060), "__layout_section_00200040 + 0x20")
        self.assertEqual(relocator.expression(0x200088), "__layout_section_00200040 + 0x48")

    def test_an_address_before_every_anchor_is_an_error(self):
        with mock.patch.object(layout_tables, "functions", return_value={}):
            relocator = c_layout.Relocator({}, [(0x200000, "__layout_00200000")], 0x200100)
        with self.assertRaises(c_layout.LayoutError):
            relocator.expression(0x1FFFFC)
        self.assertEqual(relocator.expression(0x400), "0x400")


class UnfinishedObjectTest(unittest.TestCase):
    class Flow(c_layout.Flow):
        """A flow whose compile writes an object and whose finish refuses it, as VersionFlow.finish
        refuses a name the version does not have."""

        def compile(self, src, obj, **kw):
            Path(obj).write_bytes(b"object")

        def finish(self, src, obj):
            raise c_layout.LayoutError("x.o names func_00100000, which eu does not have")

    def test_a_failed_finish_leaves_no_object_to_link(self):
        with tempfile.TemporaryDirectory() as tmp:
            obj = Path(tmp) / "x.o"
            obj.write_bytes(b"stale")
            with self.assertRaises(c_layout.LayoutError):
                c_layout.build_object(self.Flow(), Path(tmp) / "x.cpp", obj, whole=True)
            self.assertFalse(obj.exists())


@contextlib.contextmanager
def noted(test):
    """Asserts that the layout notes something (a global that no longer ends at retail's label)."""
    c_layout.NOTES.clear()
    yield
    test.assertTrue(c_layout.NOTES)
    c_layout.NOTES.clear()


class DataPlanTest(unittest.TestCase):
    CHUNKS = [("D_00000100", 0x100, ["a"]), ("D_00000104", 0x104, ["b"]), ("D_00000108", 0x108, ["c"]),
              ("D_00000110", 0x110, ["d"])]

    def test_a_c_global_replaces_the_labels_it_covers(self):
        d = (0x104, 12, "x.o", ".data.D_00000104", "D_00000104")
        plan, covered = c_layout.data_plan(self.CHUNKS, [d])
        self.assertEqual([k for k, _ in plan], ["run", "c", "run"])
        self.assertEqual(plan[1][1], d)
        self.assertEqual([c[0] for c in plan[2][1]], ["D_00000110"])
        self.assertEqual(covered, {"D_00000104": 0x104, "D_00000108": 0x108})

    def test_a_run_is_cut_at_each_label_aligned_further_than_its_start(self):
        chunks = [("D_002BE510", 0x2BE510, ["a"]), ("D_002BE540", 0x2BE540, ["b"]),
                  ("D_002C2B00", 0x2C2B00, ["c"]), ("D_002C3B00", 0x2C3B00, ["d"]),
                  ("D_002CBB40", 0x2CBB40, ["e"])]
        plan, _ = c_layout.data_plan(chunks, [])
        runs = [[c[0] for c in item] for _, item in plan]
        self.assertEqual(runs, [["D_002BE510"], ["D_002BE540"], ["D_002C2B00", "D_002C3B00", "D_002CBB40"]])
        for run in plan:
            start = run[1][0][1]
            for _, addr, _ in run[1]:
                align = c_layout.run_align(addr, ".bss")
                self.assertLessEqual(align, c_layout.run_align(start, ".bss"))
                self.assertEqual((addr - start) % align, 0)

    def test_a_c_global_must_start_and_end_at_labels(self):
        with self.assertRaises(c_layout.LayoutError):
            c_layout.data_plan(self.CHUNKS, [(0x102, 2, "x.o", ".data.D_00000102", "D_00000102")])
        with noted(self):
            c_layout.data_plan(self.CHUNKS, [(0x104, 6, "x.o", ".data.D_00000104", "D_00000104")])


class WholeFileTest(unittest.TestCase):
    def test_a_whole_section_may_end_in_the_padding_before_the_next_label(self):
        chunks = [("jtbl_002492F0", 0x2492F0, ["a"]), ("D_00249428", 0x249428, ["b"])]
        whole = (0x2492F0, 0x134, "value.o", ".rodata", "D_002492F0")
        plan, covered = c_layout.data_plan(chunks, [whole])
        self.assertEqual([k for k, _ in plan], ["c", "run"])
        with noted(self):  # a global of its own may not, before a word
            c_layout.data_plan([("D_002492F0", 0x2492F0, ["a"]), ("D_0024942C", 0x24942C, ["b"])],
                               [(0x2492F0, 0x134, "x.o", ".rodata.D_002492F0", "D_002492F0")])

    def test_a_whole_file_may_end_in_the_padding_before_a_16_aligned_file(self):
        chunks = [("D_00000098", 0x98, ["a"]), ("D_000000B0", 0xB0, ["b"]), ("D_000000B8", 0xB8, ["c"])]
        plan, _ = c_layout.data_plan(chunks[:2], [(0x98, 0x10, "f.o", ".data", "D_00000098")])
        self.assertEqual([k for k, _ in plan], ["c", "run"])
        with noted(self):  # not before a label only 8-aligned
            c_layout.data_plan([chunks[0], chunks[2]], [(0x98, 0x10, "f.o", ".data", "D_00000098")])

    def test_a_global_may_end_in_the_padding_before_an_8_aligned_label(self):
        chunks = [("D_00000100", 0x100, ["a"]), ("D_00000108", 0x108, ["b"])]
        plan, _ = c_layout.data_plan(chunks, [(0x100, 4, "x.o", ".data.D_00000100", "D_00000100")])
        self.assertEqual([k for k, _ in plan], ["c", "run"])
        with noted(self):  # not from the middle of a word
            c_layout.data_plan(chunks, [(0x100, 2, "x.o", ".data.D_00000100", "D_00000100")])

    def test_a_global_may_end_in_the_padding_before_a_more_aligned_global(self):
        chunks = [("D_00000100", 0x100, ["a"]), ("D_00000110", 0x110, ["b"]), ("D_00000120", 0x120, ["c"])]
        first = (0x100, 4, "x.o", ".data.D_00000100", "D_00000100")
        second = (0x110, 16, "x.o", ".data.D_00000110", "D_00000110")
        aligns = dict(c_layout.ALIGNS)
        try:
            c_layout.ALIGNS[0x110] = 16
            plan, _ = c_layout.data_plan(chunks, [first, second])
            self.assertEqual([k for k, _ in plan], ["c", "c", "run"])
            c_layout.ALIGNS[0x110] = 8  # a 12-byte gap is more than an 8-aligned global leaves
            with noted(self):
                c_layout.data_plan(chunks, [first, second])
        finally:
            c_layout.ALIGNS.clear()
            c_layout.ALIGNS.update(aligns)

    def test_a_files_row_gives_each_sections_start(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "files.tsv"
            path.write_text(
                "file\ttext\tend\trodata\tdata\tbss\nsrc/game/value.cpp\t0011AE78\t0011C128\t002492F0\t0025C250\t-\n")
            row = layout_tables.read_whole_files(path)["src/game/value.cpp"]
        self.assertEqual((row["text"], row["end"], row["rodata"]), (0x11AE78, 0x11C128, 0x2492F0))
        self.assertIsNone(row["bss"])


class GeneratedNameTest(unittest.TestCase):
    ASM = ("\t.section .text.__static_initialization_and_destruction_0,\"ax\",@progbits\n"
           "__static_initialization_and_destruction_0:\n"
           "\t.globl\t_GLOBAL_$I$func_00193288__FP12State_193288i\n"
           "\tjal\t__static_initialization_and_destruction_0\n")

    def test_the_compilers_names_and_sections_take_retails(self):
        got = compile.rename_generated(self.ASM, {"__static_initialization_and_destruction_0": "func_001930B8",
                                                  "_GLOBAL_$I$*": "func_001931F0"})
        self.assertIn(".section .text.func_001930B8,", got)
        self.assertIn("jal\tfunc_001930B8\n", got)
        self.assertIn(".globl\tfunc_001931F0\n", got)
        self.assertNotIn("_GLOBAL_", got)

    def test_a_name_the_compiler_did_not_make_is_an_error(self):
        with self.assertRaises(compile.CompileError):
            compile.rename_generated(self.ASM, {"_GLOBAL_$D$*": "func_00100000"})

    def test_a_function_only_one_version_has_is_renamed_where_that_version_builds_it(self):
        ctor = "__13PalTextReaderPUcP4Fonti"
        self.assertEqual(compile.rename_generated(self.ASM, {ctor: "func_eu_0015DC58"}), self.ASM)
        asm = "\t.globl\t%s\n%s:\n" % (ctor, ctor)
        self.assertEqual(compile.rename_generated(asm, {ctor: "func_eu_0015DC58"}),
                         "\t.globl\tfunc_eu_0015DC58\nfunc_eu_0015DC58:\n")


class StaticNamesTest(unittest.TestCase):
    # What GCC 2.95 writes for `static Cfg cfg;` (a constructor) inside func_001D5FA8, with
    # -fdata-sections: the variable in .bss, its guard in a section of its own, then the code.
    ASM = ("\t.end\tfunc_001D5678__Fv\n"
           "\t.section\t.bss\ncfg.6:\n\t.align\t3\n\t.space\t128\n\t.previous\n"
           "\t.section .data._$tmp_0,\"aw\",@progbits\n\t.align\t2\n"
           "\t.type\t _$tmp_0.7,@object\n\t.size\t _$tmp_0.7,4\n_$tmp_0.7:\n\t.space\t4\n"
           "\t.section .text.func_001D5FA8__FPv,\"ax\",@progbits\n"
           "\t.ent\tfunc_001D5FA8__FPv\nfunc_001D5FA8__FPv:\n"
           "\tlui\t$20,%hi(_$tmp_0.7) # high\n\tlui\t$18,%hi(cfg.6) # high\n"
           "\tlw\t$2,%lo(_$tmp_0.7)($20)\n\taddiu\t$16,$18,%lo(cfg.6) # low\n"
           "\t.end\tfunc_001D5FA8__FPv\n")
    ROW = [("func_001D5FA8", "cfg", "D_00605550", "D_00275130")]

    def test_the_static_and_its_guard_take_retails_labels(self):
        got = compile.rename_statics(self.ASM, self.ROW)
        self.assertIn("D_00605550:\n", got)
        self.assertIn("%lo(D_00605550)", got)
        self.assertIn(".section .data.D_00275130,", got)
        self.assertIn("%lo(D_00275130)($20)", got)
        self.assertNotIn("cfg.6", got)
        self.assertNotIn("_$tmp_0", got)

    def test_a_function_still_in_assembly_is_skipped(self):
        self.assertEqual(compile.rename_statics(self.ASM, [("func_001D60B0", "cfg", "D_006055D0", "-")]),
                         self.ASM)

    def test_a_static_the_compiler_did_not_make_is_an_error_in_src(self):
        with self.assertRaises(compile.CompileError):
            compile.rename_statics(self.ASM, [("func_001D5FA8", "ring", "D_00605550", None)])
        self.assertEqual(compile.rename_statics(self.ASM, [("func_001D5FA8", "ring", "D_00605550", None)],
                                                strict=False), self.ASM)

    def test_a_static_without_a_guard_keeps_the_temporaries(self):
        got = compile.rename_statics(self.ASM, [("func_001D5FA8", "cfg", "D_00605550", None)])
        self.assertIn("_$tmp_0.7", got)
        self.assertNotIn("cfg.6", got)


class BssPlacementTest(unittest.TestCase):
    def obj(self, symbols):
        class Obj:
            pass
        o = Obj()
        o.symbols = [{"shndx": 7, "name": n, "value": v} for n, v in symbols]
        return o

    def test_statics_sit_at_their_addresses_offsets(self):
        sec = {"index": 7, "size": 0x84}
        got = c_layout.bss_placement(self.obj([("D_00604780", 0x80), ("D_00604700", 0)]), sec, "x.o", c_layout.ROOT / "x.cpp")
        self.assertEqual(got, (0x604700, 0x84, "x.o", ".bss", "D_00604700"))
        with self.assertRaises(c_layout.LayoutError):
            c_layout.bss_placement(self.obj([("D_00604700", 0), ("D_00604790", 0x80)]), sec, "x.o", c_layout.ROOT / "x.cpp")
        with self.assertRaises(c_layout.LayoutError):
            c_layout.bss_placement(self.obj([("counter", 0)]), sec, "x.o", c_layout.ROOT / "x.cpp")


class VolatileSlotTest(unittest.TestCase):
    def test_a_based_store_moves_into_the_call_slot(self):
        asm = "\t#.set\tvolatile\n\tsw\t$3,0($2)\n\t#.set\tnovolatile\n\tjal\tf\n\tlw\t$4,0($sp)"
        out = volatile_slots.fill(asm).split("\n")
        self.assertEqual(out[2:6], ["\t.set\tnoreorder", "\tjal\tf", "\tsw\t$3,0($2)", "\t.set\treorder"])

    def test_a_store_to_a_symbol_keeps_its_lui_before_the_call(self):
        asm = "\t#.set\tvolatile\n\tsw\t$3,D_00100000\n\t#.set\tnovolatile\n\tjal\tf"
        out = volatile_slots.fill(asm).split("\n")
        self.assertEqual(out[3:6], ["\tlui\t$1,%hi(D_00100000)", "\tjal\tf", "\tsw\t$3,%lo(D_00100000)($1)"])

    def test_a_store_to_a_constant_carries_a_negative_low_half_into_the_lui(self):
        asm = "\t#.set\tvolatile\n\tsw\t$3,268480512\n\t#.set\tnovolatile\n\tjal\tf"
        out = volatile_slots.fill(asm).split("\n")
        self.assertEqual(out[3:6], ["\tlui\t$1,4097", "\tjal\tf", "\tsw\t$3,-20480($1)"])
        asm = "\t#.set\tvolatile\n\tsw\t$3,268464128\n\t#.set\tnovolatile\n\tjal\tf"
        out = volatile_slots.fill(asm).split("\n")
        self.assertEqual(out[3:6], ["\tlui\t$1,4096", "\tjal\tf", "\tsw\t$3,28672($1)"])

    def test_a_plain_store_or_a_store_before_other_code_stays(self):
        plain = "\tsw\t$3,0($2)\n\tjal\tf"
        self.assertEqual(volatile_slots.fill(plain), plain)
        apart = "\t#.set\tvolatile\n\tsw\t$3,0($2)\n\t#.set\tnovolatile\n\tmove\t$4,$0\n\tjal\tf"
        self.assertEqual(volatile_slots.fill(apart), apart)

    def test_a_volatile_load_before_a_call_moves_unless_after_a_label_or_noreorder(self):
        asm = "\tsw\t$0,0($16)\n\t#.set\tvolatile\n\tlw\t$4,0($2)\n\t#.set\tnovolatile\n\tjal\tf"
        out = volatile_slots.fill(asm).split("\n")
        self.assertEqual(out[3:7], ["\t.set\tnoreorder", "\tjal\tf", "\tlw\t$4,0($2)", "\t.set\treorder"])
        label = "\tsw\t$0,0($16)\n$L3:\n\t#.set\tvolatile\n\tlw\t$4,0($2)\n\t#.set\tnovolatile\n\tjal\tf"
        self.assertEqual(volatile_slots.fill(label), label)
        slot = ("\t.set\tnoreorder\n\tbeq\t$2,$0,$L4\n\tlui\t$2,0x28\n\t.set\treorder\n"
                "\t#.set\tvolatile\n\tlw\t$4,0($2)\n\t#.set\tnovolatile\n\tjal\tf")
        self.assertEqual(volatile_slots.fill(slot), slot)
        plain = "\tsw\t$0,0($16)\n\tlw\t$4,0($2)\n\tjal\tf"
        self.assertEqual(volatile_slots.fill(plain), plain)

    def test_a_shift_or_store_before_a_return_moves_into_its_slot(self):
        asm = "\tdsll\t$2,$2,32\n\tdsra\t$2,$2,32\n\tj\t$31"
        out = volatile_slots.fill(asm).split("\n")
        self.assertEqual(out, ["\tdsll\t$2,$2,32", "\t.set\tnoreorder", "\tj\t$31", "\tdsra\t$2,$2,32",
                               "\t.set\treorder"])
        store = "\t#.set\tvolatile\n\tsb\t$4,0($3)\n\t#.set\tnovolatile\n\tj\t$31"
        self.assertEqual(volatile_slots.fill(store).split("\n")[2:5], ["\t.set\tnoreorder", "\tj\t$31", "\tsb\t$4,0($3)"])

    def test_a_load_a_macro_or_a_label_before_a_return_stays(self):
        for asm in ("\tlw\t$2,0($4)\n\tj\t$31", "\tli\t$2,0x80000000\n\tj\t$31",
                    "\taddu\t$2,$2,$3\n$L5:\n\tj\t$31", "\tmove\t$31,$2\n\tj\t$31"):
            self.assertEqual(volatile_slots.fill(asm), asm)


class ShortLoopTest(unittest.TestCase):
    LOOP = ("\tmove\t$2,$4\n$L5:\n\tlq\t$6,0($2)\n\taddu\t$2,$2,16\n\t.set\tnoreorder\n\t.set\tnomacro\n"
            "\tbne\t$2,$5,$L5\n\tsq\t$6,0($3)\n\t.set\tmacro\n\t.set\treorder\n")

    def test_a_backward_branch_aims_at_a_forward_alias_and_takes_its_padding(self):
        out = short_loops.rewrite(self.LOOP, {0: 3}).split("\n")
        self.assertEqual(out[6:11], ["\tnop", "\tnop", "\tnop", "\tbne\t$2,$5,$LSL0", "$LSL0 = $L5"])
        self.assertEqual(short_loops.rewrite(self.LOOP).split("\n")[6:8], ["\tbne\t$2,$5,$LSL0", "$LSL0 = $L5"])

    def test_a_forward_branch_or_a_reorder_one_stays(self):
        for asm in ("\t.set\tnoreorder\n\tbeq\t$2,$0,$L7\n\tnop\n\t.set\treorder\n$L7:\n",
                    "$L7:\n\taddu\t$2,$2,1\n\tbne\t$2,$3,$L7\n"):
            self.assertEqual(short_loops.rewrite(asm), asm)

    def test_the_oracle_holds_each_loop_on_its_own_without_loops_that_jump(self):
        oracle = short_loops.oracle(self.LOOP).split("\n")
        self.assertEqual(oracle[:5], ['\t.section .text.short_loop_0,"ax",@progbits', "\t.set\treorder",
                                      "\t.set\tmacro", "\t.set\tat", "$L5_0:"])
        self.assertIn("__short_loop_0:", oracle)
        self.assertIn("\tbne\t$2,$5,$L5_0", oracle)
        call = self.LOOP.replace("\tlq\t$6,0($2)", "\tjal\tf")
        self.assertIsNone(short_loops.oracle(call))
        self.assertIn("$LSL0", short_loops.rewrite(call))

    def test_padding_counts_the_words_before_the_branch(self):
        code = struct.pack("<6I", 0x24420010, 0, 0, 0x1445FFFC, 0, 0)  # addiu, nop, nop, bne, nop
        strtab = b"\0__short_loop_0\0"
        names = b"\0.text.short_loop_0\0.symtab\0.strtab\0"
        symtab = bytes(16) + struct.pack("<IIIBBH", 1, 4, 0, 0, 0, 1)
        body = code + symtab + strtab + names
        offsets = [52, 52 + len(code), 52 + len(code) + len(symtab), 52 + len(code) + len(symtab) + len(strtab)]
        shoff = 52 + len(body)
        head = bytearray(52)
        head[:4] = b"\x7fELF"
        struct.pack_into("<I", head, 0x20, shoff)
        struct.pack_into("<HHH", head, 0x2E, 40, 5, 4)
        sections = [bytes(40),
                    struct.pack("<IIIIIIIIII", 1, 1, 6, 0, offsets[0], len(code), 0, 0, 4, 0),
                    struct.pack("<IIIIIIIIII", 21, 2, 0, 0, offsets[1], len(symtab), 3, 1, 4, 16),
                    struct.pack("<IIIIIIIIII", 29, 3, 0, 0, offsets[2], len(strtab), 0, 0, 1, 0),
                    struct.pack("<IIIIIIIIII", 0, 3, 0, 0, offsets[3], len(names), 0, 0, 1, 0)]
        self.assertEqual(short_loops.padding(bytes(head) + body + b"".join(sections)), {0: 2})


if __name__ == "__main__":
    unittest.main()
