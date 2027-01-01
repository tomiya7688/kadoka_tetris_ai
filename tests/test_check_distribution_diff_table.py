import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.check_distribution_diff_table import (
    ROOT,
    PLAN_DOC,
    TABLE_DOC,
    check_row,
    evaluate,
    find_stage_table,
    main,
    plan_stages,
    stage_refs,
)

PLAN_TEXT = """\
# 計画

### 段階 0: 切替前の決定（文書のみ）

### 段階 1: 並行の入口

### 段階 2: JSONL

### 段階 3: 配布の入口の切替

### 段階 4: 旧版の削除
"""

TABLE_HEADER = "| 項目 | 旧版 | C++ 版（予定） | 差分と対応する段階 |\n|---|---|---|---|\n"


def make_table_doc(rows):
    return "# 差分\n\n" + TABLE_HEADER + "".join(rows)


def make_repo(table_text, plan_text=PLAN_TEXT):
    directory = tempfile.TemporaryDirectory()
    root = Path(directory.name)
    (root / TABLE_DOC).parent.mkdir(parents=True, exist_ok=True)
    (root / TABLE_DOC).write_text(table_text, encoding="utf-8")
    (root / PLAN_DOC).write_text(plan_text, encoding="utf-8")
    return directory, root


class StageRefTest(unittest.TestCase):
    def test_stage_numbers_are_collected(self):
        self.assertEqual(stage_refs("段階 3。既定の切替"), {3})
        self.assertEqual(stage_refs("切替前 2 番、段階 1 で確認し、段階 3 で"), {0, 1, 3})

    def test_before_switch_counts_as_stage_zero(self):
        self.assertEqual(stage_refs("切替前 1 番（決定済み）。"), {0})

    def test_cell_without_reference_is_empty(self):
        self.assertEqual(stage_refs("未確認"), set())

    def test_plan_stages_reads_headings(self):
        self.assertEqual(plan_stages(PLAN_TEXT), {0, 1, 2, 3, 4})


class CheckRowTest(unittest.TestCase):
    def test_valid_stage_is_met(self):
        ok, _ = check_row("段階 3。既定の切替", {0, 1, 2, 3, 4})
        self.assertTrue(ok)

    def test_unknown_stage_is_unmet(self):
        ok, detail = check_row("段階 7 で切替", {0, 1, 2, 3, 4})
        self.assertFalse(ok)
        self.assertIn("7", detail)

    def test_empty_reference_is_unmet(self):
        ok, _ = check_row("未確認", {0, 1, 2, 3, 4})
        self.assertFalse(ok)


class FindStageTableTest(unittest.TestCase):
    def test_table_with_stage_column_is_found(self):
        header, rows = find_stage_table(make_table_doc(["| a | b | c | 段階 1 |\n"]))
        self.assertIn("差分と対応する段階", header)
        self.assertEqual(rows, [["a", "b", "c", "段階 1"]])

    def test_table_without_stage_column_is_not_found(self):
        self.assertIsNone(find_stage_table("| a | b |\n|---|---|\n| x | y |\n"))


class EvaluateTest(unittest.TestCase):
    def test_all_rows_valid_passes(self):
        directory, root = make_repo(make_table_doc([
            "| 入口 | 旧 | 新 | 段階 3。切替 |\n",
            "| 設定 | 旧 | 新 | 切替前 1 番、段階 1 |\n",
        ]))
        with directory:
            results, problems = evaluate(root)
        self.assertEqual(problems, [])
        self.assertEqual(len(results), 2)

    def test_invalid_stage_row_is_reported(self):
        directory, root = make_repo(make_table_doc([
            "| 入口 | 旧 | 新 | 段階 9 |\n",
        ]))
        with directory:
            _, problems = evaluate(root)
        self.assertEqual(len(problems), 1)
        self.assertIn("行 1", problems[0])

    def test_table_without_rows_is_reported(self):
        directory, root = make_repo(make_table_doc([]))
        with directory:
            _, problems = evaluate(root)
        self.assertTrue(any("1 行も無い" in p for p in problems))

    def test_main_returns_one_on_mismatch(self):
        directory, root = make_repo(make_table_doc(["| 入口 | 旧 | 新 | 未確認 |\n"]))
        with directory, contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(main(["--root", str(root)]), 1)

    def test_main_returns_zero_on_match(self):
        directory, root = make_repo(make_table_doc(["| 入口 | 旧 | 新 | 段階 2 |\n"]))
        with directory, contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(main(["--root", str(root)]), 0)


class RealDocumentTest(unittest.TestCase):
    def test_actual_distribution_diff_table_passes(self):
        results, problems = evaluate(ROOT)
        self.assertEqual(problems, [])
        self.assertGreaterEqual(len(results), 1)

    def test_main_returns_zero_for_actual_document(self):
        with contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(main([]), 0)


if __name__ == "__main__":
    unittest.main()
