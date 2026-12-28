from __future__ import annotations

from io import StringIO
from pathlib import Path
import contextlib
import tempfile
import unittest
from unittest.mock import patch

from tools import work_stock


# {
#   責務: [WorkStockTests: 作業在庫の件数計数と main の終了コードを検証する]
#   フィールド: [なし]
#   処理: [計数規則を表の模擬本文で確認し、main は一時の在庫表で終了コードを確認する]
# }
class WorkStockTests(unittest.TestCase):
    # {
    #   責務: [test_counts_open_and_in_progress: 未着手と進行中の行だけを数える]
    #   処理: [両状態を含む表本文の件数を比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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
    #   責務: [test_ignores_completed_items: 完了の行は未着手・進行中として数えない]
    #   処理: [完了のみの行と完了付きの状態文字列を含む表で件数0と1を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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
    #   責務: [test_ignores_rows_without_stock_id: ID が S で始まらない行を数えない]
    #   処理: [ヘッダ、区切り、ID 違いの未着手行を含む本文の件数を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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
    #   責務: [test_counts_done_items: 状態が「完了」で始まる行だけを数える]
    #   処理: [完了と完了付きの行、未着手の行を含む表本文の完了件数を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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
    #   責務: [test_main_prints_done_count: main が完了した行の件数を出力に含め、終了コードを変えない]
    #   処理: [一時の在庫表に完了 1 件と未着手 2 件を書き、標準出力と終了コードを確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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
    #   責務: [test_main_returns_2_without_stock: 在庫表が無い時に終了コード 2 を返す]
    #   処理: [存在しない一時パスを STOCK_PATH に設定して main を実行する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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
    #   責務: [test_main_returns_1_below_minimum: 件数が下限未満なら終了コード 1 を返す]
    #   処理: [一時の在庫表に未着手 2 件を書き、下限 3 で main を実行する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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
    #   責務: [test_main_returns_0_at_minimum: 件数が下限以上なら終了コード 0 を返す]
    #   処理: [一時の在庫表に未着手 2 件を書き、下限 2 で main を実行する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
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


if __name__ == "__main__":
    unittest.main()
