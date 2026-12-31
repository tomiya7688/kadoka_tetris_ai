import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.check_test_correspondence import (
    check_names,
    collect_identifiers,
    main,
    normalize_name,
    parse_correspondence_rows,
)

# {
#   "責務": {"TestCorrespondenceTests": "対応表の検証名と tests_cpp の一致・不一致を一時ディレクトリで確かめる"},
#   "処理": ["一時ディレクトリに小さな対応表と tests_cpp を作る", "一致・不一致・対象外の扱いを確かめる"]
# }
TABLE = """# 対応表

| 旧版のテスト | 件数 | 対象 | C++ の対応テスト | 状態 | 備考 |
|--------------|------|------|-----------------|------|------|
| `tests/test_a.py` | 2 | 観点A | `tests_cpp/a_test.cpp`（`main`）、`test_alpha`、`Board::cells` | 対応済み | 備考 `not_checked_name` |
| `tests/test_b.py` | 1 | 観点B | `test_beta`（`test_gamma_missing`）、`test_b_x()` | 部分 | |
| `tests/test_c.py` | 1 | 観点C | `test_skipped_missing` | 未対応 | |
| `tests/test_d.py` | 1 | 観点D | `test_excluded_missing` | 除外 | |
"""

CPP = """#include <cassert>
// 責務: テスト
void test_alpha() { assert(true); }
int main() { test_alpha(); return 0; }
struct Board { int cells; };
void test_beta() {}
void test_b_x() {}
"""


class TestCorrespondenceTests(unittest.TestCase):
    # {
    #   "責務": {"setUp": "一時ディレクトリを作る"},
    #   "処理": ["一時ディレクトリを作る", "対応表と tests_cpp のパスを決める"]
    # }
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)
        self.doc = self.root / "table.md"
        self.tests = self.root / "tests_cpp"
        self.tests.mkdir()

    # {
    #   "責務": {"tearDown": "一時ディレクトリを削除する"},
    #   "処理": ["一時ディレクトリを削除する"]
    # }
    def tearDown(self):
        self._tmp.cleanup()

    # {
    #   "責務": {"write_fixture": "対応表と tests_cpp の C++ ファイルを一時ディレクトリに書く"},
    #   "処理": ["対応表を書く", "C++ ファイルを書く"],
    #   "引数": {"table": "対応表の Markdown", "cpp": "tests_cpp に置く C++ の本文"},
    #   "副作用": {"一時ディレクトリ": "対応表と C++ ファイルを作成する"}
    # }
    def write_fixture(self, table, cpp):
        self.doc.write_text(table, encoding="utf-8")
        (self.tests / "a_test.cpp").write_text(cpp, encoding="utf-8")

    # {
    #   "責務": {"run_main": "main を標準出力を捕まえて実行する"},
    #   "処理": ["標準出力を捕まえる", "main を --doc と --tests-cpp 付きで実行する"],
    #   "引数": {"extra": "追加の引数の配列"},
    #   "戻り値": {"result": "終了コードと標準出力の組"}
    # }
    def run_main(self, extra=()):
        buffer = io.StringIO()
        argv = ["--doc", str(self.doc), "--tests-cpp", str(self.tests), *extra]
        with contextlib.redirect_stdout(buffer):
            code = main(argv)
        return code, buffer.getvalue()

    # 対応済み・部分の行だけを行として読み、C++ 列の名前を取り出す
    def test_parse_reads_only_cpp_column_names(self):
        rows = parse_correspondence_rows(TABLE)
        self.assertEqual(len(rows), 4)
        self.assertEqual(rows[0]["状態"], "対応済み")
        self.assertIn("test_alpha", rows[0]["names"])
        self.assertIn("main", rows[0]["names"])
        self.assertNotIn("not_checked_name", rows[0]["names"])

    # 末尾の () を除き、識別子でない文字列は対象外にする
    def test_normalize_name(self):
        self.assertEqual(normalize_name("test_b_x()"), "test_b_x")
        self.assertEqual(normalize_name("Board::cells"), "Board::cells")
        self.assertIsNone(normalize_name("tests_cpp/a_test.cpp"))
        self.assertIsNone(normalize_name("--strength"))
        self.assertIsNone(normalize_name("1e999"))

    # 一致する検証名は見つかり、:: の最後の要素で照合される
    def test_matching_names_are_found(self):
        self.write_fixture(TABLE, CPP)
        rows = parse_correspondence_rows(TABLE)
        tokens = collect_identifiers(self.tests)
        result = check_names(rows, tokens)
        self.assertNotIn("test_alpha", result["missing"])
        self.assertNotIn("Board::cells", result["missing"])
        self.assertNotIn("test_b_x", result["missing"])

    # 見つからない検証名は missing に入り、未対応・除外の行は検査しない
    def test_missing_names_reported_and_excluded_rows_ignored(self):
        self.write_fixture(TABLE, CPP)
        rows = parse_correspondence_rows(TABLE)
        result = check_names(rows, collect_identifiers(self.tests))
        self.assertEqual(sorted(result["missing"]), ["test_gamma_missing"])
        self.assertEqual(result["missing"]["test_gamma_missing"], ["tests/test_b.py"])
        self.assertNotIn("test_skipped_missing", result["checked"])
        self.assertNotIn("test_excluded_missing", result["checked"])

    # 全て一致すれば終了コード 0 になる
    def test_main_returns_zero_when_all_match(self):
        table = TABLE.replace("（`test_gamma_missing`）", "（`test_beta`）")
        self.write_fixture(table, CPP)
        code, out = self.run_main()
        self.assertEqual(code, 0)
        self.assertIn("見つからない検証名: 0 件", out)

    # 見つからない名前があれば終了コード 1 になり、その名前を一覧に出す
    def test_main_returns_one_and_lists_missing(self):
        self.write_fixture(TABLE, CPP)
        code, out = self.run_main()
        self.assertEqual(code, 1)
        self.assertIn("見つからない検証名: 1 件", out)
        self.assertIn("- test_gamma_missing（旧版: tests/test_b.py）", out)

    # 対応表が無ければ終了コード 2 になる
    def test_main_returns_two_when_doc_missing(self):
        self.write_fixture(TABLE, CPP)
        self.doc.unlink()
        code, _ = self.run_main()
        self.assertEqual(code, 2)


if __name__ == "__main__":
    unittest.main()
