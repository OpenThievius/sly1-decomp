# SPDX-License-Identifier: CC0-1.0
"""The build of the game reads nothing of the matching build (matching/README.md).

`make` runs tools/build.py. Every module it imports, directly or through another, must be one of
tools/, and none may name a path under matching/ (its tools, tables, discs or output) or put its
tools on the import path. The matching build builds on these modules, never the other way round.
`make VERSION=eu` builds the same way: every file it compiles, its own definitions among them, is
in src/, and its layout in layout/eu/.
"""
import ast
import os
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / "tools"


def stdlib_modules():
    """The standard library's top-level module names: sys.stdlib_module_names from Python 3.10 on;
    before it, the interpreter's built-in modules and what its library folder (where os is) holds,
    site-packages, a third party's, aside."""
    if hasattr(sys, "stdlib_module_names"):
        return set(sys.stdlib_module_names)
    names = set(sys.builtin_module_names)
    lib = Path(os.__file__).parent
    for p in [*lib.iterdir(), *(lib / "lib-dynload").glob("*")]:
        if p.name != "site-packages" and (p.suffix in (".py", ".so", ".pyd") or (p / "__init__.py").exists()):
            names.add(p.name.split(".")[0])
    return names


STDLIB = stdlib_modules()


def imports(path):
    """The top-level module names a file imports, wherever in it the import statement is."""
    out = set()
    for node in ast.walk(ast.parse(path.read_text(), str(path))):
        if isinstance(node, ast.Import):
            out |= {a.name.split(".")[0] for a in node.names}
        elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
            out.add(node.module.split(".")[0])
    return out


def closure(start):
    """{module: its file} of every module `start` imports that is not the standard library's, and
    of start itself."""
    found, todo = {}, [start]
    while todo:
        name = todo.pop()
        if name in found or name in STDLIB:
            continue
        found[name] = TOOLS / ("%s.py" % name)
        if found[name].exists():
            todo += sorted(imports(found[name]))
    return found


class SeparationTest(unittest.TestCase):
    def test_the_build_imports_only_the_shared_tools(self):
        missing = sorted(name for name, path in closure("build").items() if not path.exists())
        self.assertEqual(missing, [], "tools/build.py imports modules that are not in tools/")

    def test_the_build_never_names_the_matching_flow(self):
        for name, path in sorted(closure("build").items()):
            text = path.read_text()
            self.assertIsNone(re.search(r"matching/|[\"']matching[\"']", text),
                              "tools/%s.py names a path of the matching build" % name)


    def test_another_version_builds_from_src_and_its_layout(self):
        sys.path.insert(0, str(TOOLS))
        import c_layout
        import layout_tables
        import versions
        keys = [k for k in versions.versions() if k != versions.primary() and (ROOT / "layout" / k / "script.ld").exists()]
        self.assertIn("eu", keys)
        try:
            for key in keys:
                layout_tables.select(key)
                flow = c_layout.VersionFlow(key)
                files = list(flow.sources()) + [f for row in flow.hand_written() for f in row]
                files += [p for own in flow.own.values() for p in own.values()]
                files += [layout_tables.LAYOUT / name for name in ("script.ld", "files.tsv", "names.tsv", "map.tsv")]
                outside = sorted(str(f) for f in files if ROOT / "matching" in Path(f).resolve().parents)
                self.assertEqual(outside, [], "the %s build reads files of matching/" % key)
                self.assertTrue(all(f.exists() for f in files))
        finally:
            layout_tables.select(versions.primary())


if __name__ == "__main__":
    unittest.main()
