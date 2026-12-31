import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.check_unverified_index import (
    IndexFormatError,
    check_index,
    link_target,
    main,
    parse_index,
)

HEADER = "| No. | 値の名前 | 現在の値（文書の記述） | 状態（文書の記述） | 書いてある文書 | 確認に必要な出典の種類 |\n"
SEPARATOR = "|---|---|---|---|---|---|\n"


def index_text(*rows):
    """テスト用の索引の本文を作る。"""
    body = "# 未検証の値一覧\n\n## 要約\n\n- 件数: 2\n\n## 値の索引\n\n"
    body += HEADER + SEPARATOR
    body += "".join(rows)
    body += "\n## 検索の範囲\n\n本文\n"
    return body


def row(no, name, status, doc):
    """索引の 1 行を作る。doc が None なら出典のリンクを付けない。"""
    link = "無し" if doc is None else f"[{doc}]({doc.replace(' ', '%20')})"
    return f"| {no} | {name} | 値 | {status} | {link} | 出典 |\n"


class CheckUnverifiedIndexTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.folder = self.root / "機能説明"
        self.folder.mkdir()
        self.index = self.folder / "未検証の値一覧.md"

    def tearDown(self):
        self._tmp.cleanup()

    def write(self, rel, text):
        path = self.folder / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def write_index(self, *rows):
        self.index.write_text(index_text(*rows), encoding="utf-8")

    def test_matching_document_passes(self):
        self.write("対戦攻撃ルール.md", "# 対戦\n\n攻撃表は未検証です。\n")
        self.write_index(row(1, "攻撃表", "未検証", "対戦攻撃ルール.md"))
        result = check_index(self.index)
        self.assertEqual(result.checked, 1)
        self.assertEqual(result.discrepancies, [])
        self.assertEqual(result.errors, [])

    def test_mismatch_is_reported_and_exit_code_is_one(self):
        self.write("単独レベル.md", "# 単独レベル\n\n式は確定しています。\n")
        self.write_index(row(10, "単独レベルの式", "未検証", "単独レベル.md"))
        result = check_index(self.index)
        self.assertEqual(len(result.discrepancies), 1)
        self.assertEqual(result.discrepancies[0].no, "10")
        self.assertEqual(result.discrepancies[0].doc, "単独レベル.md")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = main(["--index", str(self.index)])
        self.assertEqual(code, 1)
        self.assertIn("単独レベルの式", out.getvalue())

    def test_non_claim_status_is_not_checked_against_document(self):
        self.write("得点.md", "# 得点\n\n確定した値です。\n")
        self.write_index(row(7, "全消しの得点", "食い違い", "得点.md"))
        result = check_index(self.index)
        self.assertEqual(result.checked, 1)
        self.assertEqual(result.discrepancies, [])

    def test_missing_document_is_reported(self):
        self.write_index(row(3, "コンボ", "未確認", "無い設計書.md"))
        result = check_index(self.index)
        self.assertEqual(len(result.discrepancies), 1)
        self.assertIn("読めない", result.discrepancies[0].reason)

    def test_missing_link_is_reported(self):
        self.write_index(row(4, "リンク無し", "未検証", None))
        result = check_index(self.index)
        self.assertEqual(len(result.discrepancies), 1)
        self.assertIn("リンクが無い", result.discrepancies[0].reason)

    def test_missing_index_file_is_an_error(self):
        result = check_index(self.folder / "無い索引.md")
        self.assertEqual(len(result.errors), 1)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = main(["--index", str(self.folder / "無い索引.md")])
        self.assertEqual(code, 1)

    def test_index_without_table_is_an_error(self):
        self.index.write_text("# 未検証の値一覧\n\n本文だけ\n", encoding="utf-8")
        result = check_index(self.index)
        self.assertEqual(len(result.errors), 1)
        with self.assertRaises(IndexFormatError):
            parse_index("## 値の索引\n\n表が無い\n")

    def test_parse_reads_rows_after_header_and_separator(self):
        self.write_index(
            row(1, "A", "未検証", "a.md"),
            row(2, "B", "未確認", "b.md"),
        )
        rows = parse_index(self.index.read_text(encoding="utf-8"))
        self.assertEqual([r.name for r in rows], ["A", "B"])
        self.assertEqual([r.doc for r in rows], ["a.md", "b.md"])

    def test_link_target_decodes_spaces(self):
        self.assertEqual(
            link_target("[x](学習Dataset%20Registry.md)"), "学習Dataset Registry.md"
        )
        self.assertEqual(link_target("無し"), "")


if __name__ == "__main__":
    unittest.main()
