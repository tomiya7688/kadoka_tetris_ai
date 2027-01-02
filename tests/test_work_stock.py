from __future__ import annotations

from io import StringIO
from pathlib import Path
import contextlib
import tempfile
import unittest
from unittest.mock import patch

from tools import work_stock

# 在庫表の模擬本文の共通ヘッダ
_HEADER = (
    "| ID | 種別 | 状態 | 内容 | 依存 |\n"
    "| --- | --- | --- | --- | --- |\n"
)


# {
#   "責務": ["WorkStockTests: 作業在庫の状態語彙と件数の数え方、main の終了コードを検証する"],
#   "フィールド": ["なし"],
#   "処理": ["計数規則を表の模擬本文で確認し、main は一時の在庫表で終了コードと出力を確認する"]
# }
class WorkStockTests(unittest.TestCase):
    # {
    #   "責務": ["test_counts_open_and_in_progress: 未着手と進行中の行だけを数える"],
    #   "処理": ["両状態を含む表本文の件数を比較する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_counts_open_and_in_progress(self) -> None:
        text = (
            "| ID | 種別 | 状態 | 内容 | 依存 |\n"
            "| --- | --- | --- | --- | --- |\n"
            "| S01 | 実装 | 未着手 | 項目A | なし |\n"
            "| S02 | 実装 | 進行中 | 項目B | なし |\n"
            "| S03 | 設計 | 未着手 | 項目C | S01 |\n"
        )
        self.assertEqual(work_stock.count_open_items(text), 3)

    # {
    #   "責務": ["test_ignores_completed_items: 完了の行は未着手・進行中として数えない"],
    #   "処理": ["完了のみの行と完了付きの状態文字列を含む表で件数0と1を確認する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_ignores_completed_items(self) -> None:
        only_done = (
            "| S01 | 実装 | 完了 | 項目A | なし |\n"
            "| S02 | 実装 | 完了（tick 上限を追加） | 項目B | なし |\n"
        )
        self.assertEqual(work_stock.count_open_items(only_done), 0)
        mixed = only_done + "| S03 | 実装 | 未着手 | 項目C | なし |\n"
        self.assertEqual(work_stock.count_open_items(mixed), 1)

    # {
    #   "責務": ["test_ignores_rows_without_stock_id: ID が S で始まらない行を数えない"],
    #   "処理": ["ヘッダ、区切り、ID 違いの未着手行を含む本文の件数を確認する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_ignores_rows_without_stock_id(self) -> None:
        text = (
            "| ID | 種別 | 状態 | 内容 | 依存 |\n"
            "| --- | --- | --- | --- | --- |\n"
            "| T01 | 実装 | 未着手 | 別表の行 | なし |\n"
            "| 01 | 実装 | 未着手 | 番号だけの行 | なし |\n"
            "| S | 実装 | 未着手 | 数字の無い行 | なし |\n"
            "| S04 | 実装 | 未着手 | 対象の行 | なし |\n"
        )
        self.assertEqual(work_stock.count_open_items(text), 1)

    # {
    #   "責務": ["test_counts_done_items: 状態が完了の行だけを数える"],
    #   "処理": ["完了と完了付きの行、未着手の行を含む表本文の完了件数を確認する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_counts_done_items(self) -> None:
        text = (
            "| ID | 種別 | 状態 | 内容 | 依存 |\n"
            "| --- | --- | --- | --- | --- |\n"
            "| S01 | 実装 | 完了 | 項目A | なし |\n"
            "| S02 | 実装 | 完了（tick 上限を追加） | 項目B | なし |\n"
            "| S03 | 実装 | 未着手 | 項目C | なし |\n"
            "| T04 | 実装 | 完了 | 別表の行 | なし |\n"
        )
        self.assertEqual(work_stock.count_done_items(text), 2)

    # {
    #   "責務": ["test_vocabulary_is_three_words: 状態語彙が未着手・完了・取消の 3 語であることを固定する"],
    #   "処理": ["STATE_VOCABULARY の中身を比較する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_vocabulary_is_three_words(self) -> None:
        self.assertEqual(work_stock.STATE_VOCABULARY, ("未着手", "完了", "取消"))

    # {
    #   "責務": ["test_counts_three_vocabulary_words: 未着手・完了・取消の 3 語をそれぞれ数え、語彙外は無いと確認する"],
    #   "処理": ["3 語の行を含む表で、未着手・完了・取消の件数と語彙外の一覧を比較する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_counts_three_vocabulary_words(self) -> None:
        text = _HEADER + (
            "| S01 | 実装 | 未着手 | 項目A | なし |\n"
            "| S02 | 実装 | 未着手 | 項目B | なし |\n"
            "| S03 | 実装 | 完了 | 項目C | なし |\n"
            "| S04 | 実装 | 取消 | 項目D | なし |\n"
        )
        self.assertEqual(work_stock.count_open_items(text), 2)
        self.assertEqual(work_stock.count_done_items(text), 1)
        self.assertEqual(work_stock.count_cancelled_items(text), 1)
        self.assertEqual(work_stock.find_unknown_states(text), [])

    # {
    #   "責務": ["test_bracketed_states_counted_by_word: 括弧付きの状態を、括弧の前の語で数える"],
    #   "処理": ["未着手（...）を未着手、完了（...）を完了、取消（...）を取消として、半角括弧も含めて数える"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_bracketed_states_counted_by_word(self) -> None:
        text = _HEADER + (
            "| S01 | 実装 | 未着手（組立は完了、応答経路への接続が残る） | 項目A | なし |\n"
            "| S02 | 実装 | 未着手(半角括弧) | 項目B | なし |\n"
            "| S03 | 実装 | 完了（tick 上限を追加） | 項目C | なし |\n"
            "| S04 | 実装 | 取消（S87 と重複） | 項目D | なし |\n"
        )
        self.assertEqual(work_stock.count_open_items(text), 2)
        self.assertEqual(work_stock.count_done_items(text), 1)
        self.assertEqual(work_stock.count_cancelled_items(text), 1)
        self.assertEqual(work_stock.find_unknown_states(text), [])

    # {
    #   "責務": ["test_unknown_states_reported_not_counted: 語彙外の語は件数に入れず、検出対象として報告する"],
    #   "処理": ["未着手済・保留・見送り・完了済み・取消済を含む表で、件数と語彙外の一覧を比較する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_unknown_states_reported_not_counted(self) -> None:
        text = _HEADER + (
            "| S01 | 実装 | 未着手 | 項目A | なし |\n"
            "| S02 | 実装 | 未着手済 | 項目B | なし |\n"
            "| S03 | 実装 | 保留 | 項目C | なし |\n"
            "| S04 | 実装 | 見送り | 項目D | なし |\n"
            "| S05 | 実装 | 完了済み | 項目E | なし |\n"
            "| S06 | 実装 | 取消済 | 項目F | なし |\n"
        )
        self.assertEqual(work_stock.count_open_items(text), 1)
        self.assertEqual(work_stock.count_done_items(text), 0)
        self.assertEqual(work_stock.count_cancelled_items(text), 0)
        self.assertEqual(
            work_stock.find_unknown_states(text),
            [
                ("S02", "未着手済"),
                ("S03", "保留"),
                ("S04", "見送り"),
                ("S05", "完了済み"),
                ("S06", "取消済"),
            ],
        )

    # {
    #   "責務": ["test_in_progress_is_open_not_unknown: 既存の表の進行中は在庫に数え、語彙外として報告しない"],
    #   "処理": ["進行中の行で件数と語彙外の一覧を比較する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_in_progress_is_open_not_unknown(self) -> None:
        text = _HEADER + "| S01 | 実装 | 進行中 | 項目A | なし |\n"
        self.assertEqual(work_stock.count_open_items(text), 1)
        self.assertEqual(work_stock.find_unknown_states(text), [])

    # {
    #   "責務": ["test_state_word_strips_note: 状態列から括弧の補足を除いた語を取り出す"],
    #   "処理": ["補足付きと補足なしの状態列、語彙外の状態列で state_word の戻り値を比較する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_state_word_strips_note(self) -> None:
        self.assertEqual(work_stock.state_word("未着手（補足）"), "未着手")
        self.assertEqual(work_stock.state_word("完了(補足)"), "完了")
        self.assertEqual(work_stock.state_word("取消"), "取消")
        self.assertIsNone(work_stock.state_word("未着手済"))

    # {
    #   "責務": ["test_main_prints_done_count: main が完了した行の件数を出力に含め、終了コードを変えない"],
    #   "処理": ["一時の在庫表に完了 1 件と未着手 2 件を書き、標準出力と終了コードを確認する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_main_prints_done_count(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            stock = Path(directory) / "WORK_STOCK.md"
            stock.write_text(
                "| S01 | 実装 | 完了 | 項目A | なし |\n"
                "| S02 | 実装 | 未着手 | 項目B | なし |\n"
                "| S03 | 実装 | 進行中 | 項目C | なし |\n",
                encoding="utf-8",
            )
            out = StringIO()
            with (
                patch.object(work_stock, "STOCK_PATH", stock),
                patch("sys.argv", ["work_stock.py", "--minimum", "2"]),
                contextlib.redirect_stdout(out),
                contextlib.redirect_stderr(StringIO()),
            ):
                self.assertEqual(work_stock.main(), 0)
            self.assertIn("完了した行: 1 件", out.getvalue())

    # {
    #   "責務": ["test_main_prints_cancelled_count: main が取消の行の件数を出力に含め、終了コードを変えない"],
    #   "処理": ["一時の在庫表に取消 1 件、未着手（補足付き）1 件を書き、標準出力と終了コードを確認する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_main_prints_cancelled_count(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            stock = Path(directory) / "WORK_STOCK.md"
            stock.write_text(
                "| S01 | 実装 | 取消（S87 と重複） | 項目A | なし |\n"
                "| S02 | 実装 | 未着手（補足あり） | 項目B | なし |\n",
                encoding="utf-8",
            )
            out = StringIO()
            with (
                patch.object(work_stock, "STOCK_PATH", stock),
                patch("sys.argv", ["work_stock.py", "--minimum", "1"]),
                contextlib.redirect_stdout(out),
                contextlib.redirect_stderr(StringIO()),
            ):
                self.assertEqual(work_stock.main(), 0)
            self.assertIn("取消した行: 1 件", out.getvalue())
            self.assertIn("未着手・進行中の在庫: 1 件", out.getvalue())

    # {
    #   "責務": ["test_main_returns_2_without_stock: 在庫表が無い時に終了コード 2 を返す"],
    #   "処理": ["存在しない一時パスを STOCK_PATH に設定して main を実行する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_main_returns_2_without_stock(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            missing = Path(directory) / "WORK_STOCK.md"
            with (
                patch.object(work_stock, "STOCK_PATH", missing),
                patch("sys.argv", ["work_stock.py"]),
                contextlib.redirect_stdout(StringIO()),
                contextlib.redirect_stderr(StringIO()),
            ):
                self.assertEqual(work_stock.main(), 2)

    # {
    #   "責務": ["test_main_returns_1_below_minimum: 件数が下限未満なら終了コード 1 を返す"],
    #   "処理": ["一時の在庫表に未着手 2 件を書き、下限 3 で main を実行する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_main_returns_1_below_minimum(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            stock = Path(directory) / "WORK_STOCK.md"
            stock.write_text(
                "| S01 | 実装 | 未着手 | 項目A | なし |\n"
                "| S02 | 実装 | 進行中 | 項目B | なし |\n",
                encoding="utf-8",
            )
            with (
                patch.object(work_stock, "STOCK_PATH", stock),
                patch("sys.argv", ["work_stock.py", "--minimum", "3"]),
                contextlib.redirect_stdout(StringIO()),
                contextlib.redirect_stderr(StringIO()),
            ):
                self.assertEqual(work_stock.main(), 1)

    # {
    #   "責務": ["test_main_returns_0_at_minimum: 件数が下限以上なら終了コード 0 を返す"],
    #   "処理": ["一時の在庫表に未着手 2 件を書き、下限 2 で main を実行する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_main_returns_0_at_minimum(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            stock = Path(directory) / "WORK_STOCK.md"
            stock.write_text(
                "| S01 | 実装 | 未着手 | 項目A | なし |\n"
                "| S02 | 実装 | 進行中 | 項目B | なし |\n",
                encoding="utf-8",
            )
            with (
                patch.object(work_stock, "STOCK_PATH", stock),
                patch("sys.argv", ["work_stock.py", "--minimum", "2"]),
                contextlib.redirect_stdout(StringIO()),
                contextlib.redirect_stderr(StringIO()),
            ):
                self.assertEqual(work_stock.main(), 0)

    # {
    #   "責務": ["test_unknown_state_warning_text: 語彙外の行ごとに、ID・状態列・語彙を含む警告の文言を固定する"],
    #   "処理": ["語彙外の 2 行と既知の 1 行を含む表で、警告の一覧を完全一致で比較する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_unknown_state_warning_text(self) -> None:
        text = _HEADER + (
            "| S01 | 実装 | 未着手 | 項目A | なし |\n"
            "| S02 | 実装 | 保留 | 項目B | なし |\n"
            "| S03 | 実装 | 完了済み | 項目C | なし |\n"
        )
        self.assertEqual(
            work_stock.unknown_state_warnings(text),
            [
                "警告: 語彙外の状態 S02「保留」（件数に含めていません。語彙: 未着手・完了・取消）",
                "警告: 語彙外の状態 S03「完了済み」（件数に含めていません。語彙: 未着手・完了・取消）",
            ],
        )

    # {
    #   "責務": ["test_no_warning_without_unknown_states: 語彙外が無ければ警告を出さない"],
    #   "処理": ["語彙内の状態だけの表で警告の一覧が空であることを確認する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_no_warning_without_unknown_states(self) -> None:
        text = _HEADER + (
            "| S01 | 実装 | 未着手 | 項目A | なし |\n"
            "| S02 | 実装 | 完了（補足） | 項目B | なし |\n"
            "| S03 | 実装 | 取消 | 項目C | なし |\n"
        )
        self.assertEqual(work_stock.unknown_state_warnings(text), [])

    # {
    #   "責務": ["test_main_warns_unknown_states_without_changing_exit: main が語彙外を標準エラーに警告し、件数と終了コードを変えない"],
    #   "処理": ["語彙外 1 件と未着手 2 件の一時表で、警告の標準エラー、件数の標準出力、終了コード 0 を確認する"],
    #   "引数": ["self: テストインスタンス"],
    #   "戻り値": ["なし"]
    # }
    def test_main_warns_unknown_states_without_changing_exit(self) -> None:
        with tempfile.TemporaryDirectory() as directory:
            stock = Path(directory) / "WORK_STOCK.md"
            stock.write_text(
                "| S01 | 実装 | 未着手 | 項目A | なし |\n"
                "| S02 | 実装 | 未着手 | 項目B | なし |\n"
                "| S03 | 実装 | 未着手済 | 項目C | なし |\n",
                encoding="utf-8",
            )
            out = StringIO()
            err = StringIO()
            with (
                patch.object(work_stock, "STOCK_PATH", stock),
                patch("sys.argv", ["work_stock.py", "--minimum", "2"]),
                contextlib.redirect_stdout(out),
                contextlib.redirect_stderr(err),
            ):
                self.assertEqual(work_stock.main(), 0)
            self.assertIn("未着手・進行中の在庫: 2 件", out.getvalue())
            self.assertNotIn("警告", out.getvalue())
            self.assertIn("警告: 語彙外の状態 S03「未着手済」", err.getvalue())
            self.assertEqual(err.getvalue().count("警告"), 1)


if __name__ == "__main__":
    unittest.main()
