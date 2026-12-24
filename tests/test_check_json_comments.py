import json
import tempfile
import unittest
from pathlib import Path

from tools.check_json_comments import (
    ScanResult,
    check_block,
    extract_cpp_blocks,
    extract_python_blocks,
    format_report,
    scan_repo,
)


class JsonCommentCheckTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def write(self, rel, text):
        path = self.root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def test_valid_cpp_block_passes(self):
        self.write("core/src/a.cpp", '/*\n{\n  "責務": "テスト"\n}\n*/\nint f();\n')
        result = scan_repo(self.root)
        self.assertEqual(result.block_count, 1)
        self.assertEqual(result.violations, [])

    def test_cpp_unquoted_key_is_violation(self):
        self.write("runtime/include/b.hpp", '/* { 責務: "テスト" } */\nint g();\n')
        result = scan_repo(self.root)
        self.assertEqual(result.block_count, 1)
        self.assertEqual(len(result.violations), 1)
        violation = result.violations[0]
        self.assertEqual(violation.path, "runtime/include/b.hpp")
        self.assertEqual(violation.line, 1)
        self.assertIn("JSONとして不正", violation.reason)

    def test_valid_python_block_passes(self):
        self.write("tools/c.py", '# {\n#   "責務": "テスト"\n# }\ndef f():\n    pass\n')
        result = scan_repo(self.root)
        self.assertEqual(result.block_count, 1)
        self.assertEqual(result.violations, [])

    def test_python_unquoted_key_is_violation(self):
        self.write("tools/d.py", '# {\n#   key: "テスト"\n# }\ndef f():\n    pass\n')
        result = scan_repo(self.root)
        self.assertEqual(result.block_count, 1)
        self.assertEqual(len(result.violations), 1)
        self.assertEqual(result.violations[0].path, "tools/d.py")
        self.assertEqual(result.violations[0].line, 1)

    def test_cpp_and_python_both_checked_in_one_run(self):
        self.write("app/e.cpp", "/* { a: 1 } */\n")
        self.write("core/f.py", '# {"a": 1}\n')
        result = scan_repo(self.root)
        self.assertEqual(result.block_count, 2)
        self.assertEqual([v.path for v in result.violations], ["app/e.cpp"])

    def test_non_json_comments_are_not_blocks(self):
        self.write("core/g.cpp", "/* 説明だけ */\n")
        self.write("tools/h.py", "# 説明だけ\n# 続きも普通の文\n")
        result = scan_repo(self.root)
        self.assertEqual(result.block_count, 0)
        self.assertEqual(result.violations, [])

    def test_non_target_files_are_ignored(self):
        self.write("docs/i.md", "/* { bad: 1 } */\n# {bad: 1}\n")
        self.write("core/j.txt", "/* { bad: 1 } */\n")
        self.write("tests/k.py", "# {bad: 1}\n")
        result = scan_repo(self.root)
        self.assertEqual(result, ScanResult(0, []))

    def test_extract_helpers_return_start_line(self):
        cpp = "int x;\n/* {\"a\": 1} */\n"
        cpp_blocks = extract_cpp_blocks(cpp)
        self.assertEqual([line for line, _ in cpp_blocks], [2])
        self.assertEqual(json.loads(cpp_blocks[0][1]), {"a": 1})
        py = "x = 1\n# {\n#   \"a\": 1\n# }\n"
        py_blocks = extract_python_blocks(py)
        self.assertEqual([line for line, _ in py_blocks], [2])
        self.assertEqual(json.loads(py_blocks[0][1]), {"a": 1})

    def test_check_block_accepts_and_rejects(self):
        self.assertIsNone(check_block('{"a": "b"}'))
        self.assertIsNotNone(check_block("{a: 1}"))

    def test_format_report_lists_violations_and_summary(self):
        self.write("core/l.cpp", "/* { a: 1 } */\n/* { b: 2 } */\n")
        result = scan_repo(self.root)
        lines = format_report(result)
        self.assertTrue(lines[0].startswith("core/l.cpp:1: "))
        self.assertTrue(lines[1].startswith("core/l.cpp:2: "))
        self.assertIn("ファイル別内訳（違反 1 ファイル", lines[2])
        self.assertEqual(lines[-1], "違反 2 件 / 対象ブロック 2 件")


if __name__ == "__main__":
    unittest.main()
