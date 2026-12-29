import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from tools.check_json_comments import (
    ScanResult,
    check_block,
    comment_key,
    extract_cpp_blocks,
    extract_python_blocks,
    format_report,
    main,
    new_violations,
    read_baseline,
    scan_repo,
    write_baseline,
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
        cpp = 'int x;\n/* {"a": 1} */\n'
        cpp_blocks = extract_cpp_blocks(cpp)
        self.assertEqual([line for line, _ in cpp_blocks], [2])
        self.assertEqual(json.loads(cpp_blocks[0][1]), {"a": 1})
        py = 'x = 1\n# {\n#   "a": 1\n# }\n'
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

    def _baseline_check(self, baseline_rel="baseline.txt"):
        """基準を作り、現在の差分（新規の違反）を返すヘルパー。"""
        baseline_path = self.root / baseline_rel
        write_baseline(scan_repo(self.root), baseline_path)
        allowed = read_baseline(baseline_path)
        return new_violations(scan_repo(self.root), allowed)

    def test_new_violation_is_reported_against_baseline(self):
        self.write("core/old.cpp", "/* { a: 1 } */\n")
        baseline_path = self.root / "baseline.txt"
        write_baseline(scan_repo(self.root), baseline_path)
        self.write("core/new.cpp", "/* { b: 2 } */\n")
        new, resolved = new_violations(
            scan_repo(self.root), read_baseline(baseline_path)
        )
        self.assertEqual([v.path for v in new], ["core/new.cpp"])
        self.assertEqual(resolved, 0)

    def test_existing_violation_passes_against_baseline(self):
        self.write("app/old.cpp", "/* { a: 1 } */\n")
        new, resolved = self._baseline_check()
        self.assertEqual(new, [])
        self.assertEqual(resolved, 0)

    def test_line_shift_does_not_cause_false_positive(self):
        self.write("core/shift.cpp", "/* { a: 1 } */\nint f();\n")
        baseline_path = self.root / "baseline.txt"
        write_baseline(scan_repo(self.root), baseline_path)
        self.write("core/shift.cpp", "int x;\nint y;\n\n/* { a: 1 } */\nint f();\n")
        new, resolved = new_violations(
            scan_repo(self.root), read_baseline(baseline_path)
        )
        self.assertEqual(new, [])
        self.assertEqual(resolved, 0)

    def test_additional_copy_of_same_violation_is_new(self):
        self.write("tools/dup.py", "# {bad: 1}\n")
        baseline_path = self.root / "baseline.txt"
        write_baseline(scan_repo(self.root), baseline_path)
        self.write("tools/dup.py", "# {bad: 1}\n\n# {bad: 1}\n")
        new, _ = new_violations(scan_repo(self.root), read_baseline(baseline_path))
        self.assertEqual(len(new), 1)
        self.assertEqual(new[0].line, 3)

    def test_removed_violation_is_counted_as_resolved(self):
        self.write("core/gone.cpp", "/* { a: 1 } */\n")
        baseline_path = self.root / "baseline.txt"
        write_baseline(scan_repo(self.root), baseline_path)
        self.write("core/gone.cpp", "/* 正常 */\n")
        new, resolved = new_violations(
            scan_repo(self.root), read_baseline(baseline_path)
        )
        self.assertEqual(new, [])
        self.assertEqual(resolved, 1)

    def test_comment_key_skips_brace_only_line(self):
        self.assertEqual(comment_key('{\n  "責務": "テスト"\n}'), '"責務": "テスト"')
        self.assertEqual(comment_key("{ a: 1 }"), "{ a: 1 }")

    def test_main_baseline_exit_codes(self):
        self.write("core/m.cpp", "/* { a: 1 } */\n")
        baseline_path = self.root / "baseline.txt"
        self.assertEqual(
            main(["--write-baseline", str(baseline_path)], root=self.root), 0
        )
        self.assertEqual(main(["--baseline", str(baseline_path)], root=self.root), 0)
        self.write("core/m2.cpp", "/* { c: 3 } */\n")
        self.assertEqual(main(["--baseline", str(baseline_path)], root=self.root), 1)
        self.assertEqual(
            main(["--baseline", str(self.root / "missing.txt")], root=self.root), 2
        )

    def test_read_baseline_rejects_malformed_line(self):
        baseline_path = self.root / "bad.txt"
        baseline_path.write_text("no-separator-here\n", encoding="utf-8")
        with self.assertRaises(ValueError):
            read_baseline(baseline_path)

    def test_read_baseline_reads_hand_written_entries(self):
        # 基準の書式（パス・タブ・内容行）を直接書いたファイルを読めること。空行は無視される。
        baseline_path = self.root / "hand.txt"
        baseline_path.write_text(
            "core/a.cpp\t{ a: 1 }\n\ncore/a.cpp\t{ a: 1 }\ntools/b.py\t{bad: 1}\n",
            encoding="utf-8",
        )
        allowed = read_baseline(baseline_path)
        self.assertEqual(allowed[("core/a.cpp", "{ a: 1 }")], 2)
        self.assertEqual(allowed[("tools/b.py", "{bad: 1}")], 1)
        self.assertEqual(sum(allowed.values()), 3)

    def test_baseline_file_entry_is_path_tab_key(self):
        # 基準ファイルの1行は「パス・タブ・内容行」で、内容行にタブは含まれない。
        self.write("core/t.cpp", "/* { a:\t1 } */\n")
        baseline_path = self.root / "tab.txt"
        write_baseline(scan_repo(self.root), baseline_path)
        lines = baseline_path.read_text(encoding="utf-8").splitlines()
        self.assertEqual(len(lines), 1)
        rel, separator, key = lines[0].partition("\t")
        self.assertEqual(separator, "\t")
        self.assertEqual(rel, "core/t.cpp")
        self.assertNotIn("\t", key)

    def test_main_baseline_passes_existing_and_fails_only_on_new(self):
        # 基準の違反は 0、基準に無い新規の違反を足すと 1 になり、新規の行だけが表示されること。
        self.write("core/old.cpp", "/* { a: 1 } */\n")
        baseline_path = self.root / "baseline.txt"
        self.assertEqual(
            main(["--write-baseline", str(baseline_path)], root=self.root), 0
        )
        self.write("core/fresh.cpp", "/* { z: 9 } */\n")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = main(["--baseline", str(baseline_path)], root=self.root)
        self.assertEqual(code, 1)
        printed = out.getvalue()
        self.assertIn("core/fresh.cpp:1: ", printed)
        self.assertNotIn("core/old.cpp:1: ", printed)
        self.assertIn("新規の違反 1 件 / 現在の違反 2 件", printed)

    def test_main_without_baseline_fails_on_any_violation(self):
        # 引数なしでは基準を見ず、違反が1件でもあれば 1 を返すこと。
        self.write("core/any.cpp", "/* { a: 1 } */\n")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(main([], root=self.root), 1)
        self.assertEqual(
            out.getvalue().splitlines()[-1], "違反 1 件 / 対象ブロック 1 件"
        )


if __name__ == "__main__":
    unittest.main()
