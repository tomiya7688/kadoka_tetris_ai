from __future__ import annotations

from io import StringIO
from pathlib import Path
import contextlib
import csv
import datetime
import tempfile
import unittest
from unittest.mock import patch

from tools import agent_ledger


# {
#   責務: [run_quiet: 関数を実行し、標準出力を捕まえて終了コードと出力を返す]
#   処理: [標準出力を StringIO に切り替えて func を呼び、戻り値と出力文字列を組にして返す]
#   引数: [func: 実行する関数, args: 関数へ渡す引数]
#   戻り値: [(終了コード, 標準出力の文字列) の組]
# }
def run_quiet(func, *args):
    buf = StringIO()
    with contextlib.redirect_stdout(buf):
        rc = func(*args)
    return rc, buf.getvalue()


# {
#   責務: [LedgerTestBase: 各テストで台帳を一時ディレクトリに差し替える共通の準備を担う]
#   フィールド: [ledger: 一時ディレクトリ内の台帳ファイルのパス]
#   処理: [setUp で agent_ledger.LEDGER を一時パスへ差し替え、テスト後に元へ戻す]
#   副作用: [実際の .claude/cloud-rules/agent_ledger.csv は読み書きしない]
# }
class LedgerTestBase(unittest.TestCase):
    # {
    #   責務: [setUp: 一時の台帳パスを用意して LEDGER を差し替える]
    #   処理: [一時ディレクトリを作り、agent_ledger.LEDGER をその中のパスへ patch する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def setUp(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.ledger = Path(tmp.name) / "agent_ledger.csv"
        patcher = patch.object(agent_ledger, "LEDGER", self.ledger)
        patcher.start()
        self.addCleanup(patcher.stop)

    # {
    #   責務: [rows: 台帳ファイルの記録行を辞書のリストで返す]
    #   処理: [台帳が存在すれば csv.DictReader で全行を読む]
    #   引数: [self: テストインスタンス]
    #   戻り値: [行の辞書のリスト。台帳が無ければ空リスト]
    # }
    def rows(self) -> list[dict]:
        if not self.ledger.exists():
            return []
        with self.ledger.open(encoding="utf-8") as f:
            return list(csv.DictReader(f))

    # {
    #   責務: [write_rows: 検証用に台帳へ行を直接書き込む（record を経由しない）]
    #   処理: [ヘッダーの後に (モデル, 件数) の組を1行ずつ書く]
    #   引数: [self: テストインスタンス, pairs: (モデル名, 件数) の組のリスト]
    #   戻り値: [なし]
    #   副作用: [一時の台帳ファイルを上書きする]
    # }
    def write_rows(self, pairs: list[tuple[str, int]]) -> None:
        with self.ledger.open("w", encoding="utf-8", newline="") as f:
            writer = csv.writer(f)
            writer.writerow(["date", "model", "count", "label"])
            for model, count in pairs:
                writer.writerow(["2026-01-01", model, count, "テスト"])


# {
#   責務: [MinBatchTests: 並列起動の最小件数（8件未満は拒否）を検証する]
#   フィールド: [なし]
#   処理: [件数7は拒否して台帳を作らず、件数8は記録されることを確認する]
# }
class MinBatchTests(LedgerTestBase):
    # {
    #   責務: [test_rejects_batch_below_minimum: 8件未満の記録が終了コード1で拒否され台帳が作られないことを確認する]
    #   処理: [件数7で record を呼び、戻り値と台帳の有無を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_rejects_batch_below_minimum(self) -> None:
        rc, out = run_quiet(agent_ledger.record, "haiku", 7, "内容")
        self.assertEqual(rc, 1)
        self.assertIn("拒否", out)
        self.assertFalse(self.ledger.exists())

    # {
    #   責務: [test_accepts_batch_at_minimum: ちょうど8件の記録が受理されることを確認する]
    #   処理: [件数8で record を呼び、終了コード0と1行の記録を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_accepts_batch_at_minimum(self) -> None:
        rc, _ = run_quiet(agent_ledger.record, "haiku", 8, "内容")
        self.assertEqual(rc, 0)
        rows = self.rows()
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["count"], "8")


# {
#   責務: [RatioLimitTests: 比率の上限（上限付きモデル 5%超・上限0モデル 上限0）の拒否と受理を検証する]
#   フィールド: [なし]
#   処理: [上限ちょうどは受理、上限超えは拒否、通常モデル は比率で拒否しないことを確認する]
# }
class RatioLimitTests(LedgerTestBase):
    # {
    #   責務: [test_accepts_exactly_at_limit: 比率がちょうど5%の追加が受理されることを確認する]
    #   処理: [通常モデル 152件の後に 上限付きモデル 8件を記録し、160件中8件（5%）が受理されることを確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_accepts_exactly_at_limit(self) -> None:
        self.assertEqual(run_quiet(agent_ledger.record, "haiku", 152, "基準")[0], 0)
        rc, _ = run_quiet(agent_ledger.record, "sonnet", 8, "境界")
        self.assertEqual(rc, 0)
        self.assertEqual(len(self.rows()), 2)

    # {
    #   責務: [test_rejects_above_limit: 比率が5%を超える追加が拒否され台帳が増えないことを確認する]
    #   処理: [通常モデル 152件の後に 上限付きモデル 9件を記録し（161件中9件≒5.6%）、終了コード1と行数の据え置きを確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_rejects_above_limit(self) -> None:
        self.assertEqual(run_quiet(agent_ledger.record, "haiku", 152, "基準")[0], 0)
        rc, out = run_quiet(agent_ledger.record, "sonnet", 9, "超過")
        self.assertEqual(rc, 1)
        self.assertIn("拒否", out)
        self.assertEqual(len(self.rows()), 1)

    # {
    #   責務: [test_rejects_上限付きモデル_on_empty_ledger: 空の台帳でも 上限付きモデル の比率超過が拒否されることを確認する]
    #   処理: [空の台帳へ 上限付きモデル 8件を記録し、比率100%として終了コード1を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_rejects_limited_model_on_empty_ledger(self) -> None:
        rc, _ = run_quiet(agent_ledger.record, "sonnet", 8, "初回")
        self.assertEqual(rc, 1)
        self.assertEqual(self.rows(), [])

    # {
    #   責務: [test_rejects_上限0モデル: 上限0のモデルが記録されないことを確認する]
    #   処理: [空の台帳へ 上限0モデル 8件を記録し、終了コード1を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_rejects_zero_limit_model(self) -> None:
        rc, _ = run_quiet(agent_ledger.record, "opus", 8, "指示なし")
        self.assertEqual(rc, 1)
        self.assertEqual(self.rows(), [])

    # {
    #   責務: [test_通常モデル_is_not_ratio_limited: 通常モデル は比率の上限を受けないことを確認する]
    #   処理: [空の台帳へ 通常モデル 8件を記録し、終了コード0を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_unlimited_model_is_not_ratio_limited(self) -> None:
        rc, _ = run_quiet(agent_ledger.record, "haiku", 8, "通常")
        self.assertEqual(rc, 0)


# {
#   責務: [RecordAndStatusTests: 記録の追記内容と状態表示（件数と比率）を検証する]
#   フィールド: [なし]
#   処理: [追記行の形式、記録時の表示、status の表示と終了コードを確認する]
# }
class RecordAndStatusTests(LedgerTestBase):
    # {
    #   責務: [test_record_appends_rows_with_header: 記録がヘッダー付きで追記されることを確認する]
    #   処理: [2回記録し、ヘッダーの列、件数、内容、日付の形式を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_record_appends_rows_with_header(self) -> None:
        run_quiet(agent_ledger.record, "haiku", 10, "項目A")
        run_quiet(agent_ledger.record, "haiku", 8, "項目B")
        with self.ledger.open(encoding="utf-8") as f:
            self.assertEqual(f.readline().strip(), "date,model,count,label")
        rows = self.rows()
        self.assertEqual([r["count"] for r in rows], ["10", "8"])
        self.assertEqual([r["label"] for r in rows], ["項目A", "項目B"])
        for r in rows:
            datetime.date.fromisoformat(r["date"])

    # {
    #   責務: [test_record_reports_counts_and_ratio: 記録時の表示に累計と比率が含まれることを確認する]
    #   処理: [通常モデル 152件と 上限付きモデル 8件を記録し、表示の累計160件と比率5.0%を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_record_reports_counts_and_ratio(self) -> None:
        run_quiet(agent_ledger.record, "haiku", 152, "基準")
        rc, out = run_quiet(agent_ledger.record, "sonnet", 8, "境界")
        self.assertEqual(rc, 0)
        self.assertIn("累計 160件", out)
        self.assertIn("比率 5.0%", out)

    # {
    #   責務: [test_status_empty: 記録が無いときの status が終了コード0であることを確認する]
    #   処理: [台帳が無い状態で status を呼び、終了コード0と案内文を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_status_empty(self) -> None:
        rc, out = run_quiet(agent_ledger.status)
        self.assertEqual(rc, 0)
        self.assertIn("記録はまだありません", out)

    # {
    #   責務: [test_status_shows_counts_and_ratio: status が件数と比率を表示し、上限内なら0を返すことを確認する]
    #   処理: [通常モデル 160件と 上限付きモデル 8件の台帳を書き、累計168件と 上限付きモデル の比率4.8%の表示と終了コード0を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_status_shows_counts_and_ratio(self) -> None:
        self.write_rows([("haiku", 160), ("sonnet", 8)])
        rc, out = run_quiet(agent_ledger.status)
        self.assertEqual(rc, 0)
        self.assertIn("累計 168件", out)
        self.assertIn("sonnet 8件 (4.8%)", out)

    # {
    #   責務: [test_status_reports_violation: 上限付きモデル の比率超過を status が終了コード1で報告することを確認する]
    #   処理: [通常モデル 90件と 上限付きモデル 10件の台帳を書き、違反の表示と終了コード1を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_status_reports_violation(self) -> None:
        self.write_rows([("haiku", 90), ("sonnet", 10)])
        rc, out = run_quiet(agent_ledger.status)
        self.assertEqual(rc, 1)
        self.assertIn("違反", out)

    # {
    #   責務: [test_status_reports_上限0モデル_violation: 上限0モデル が1件でもあれば status が終了コード1になることを確認する]
    #   処理: [通常モデル 100件と 上限0モデル 8件の台帳を書き、終了コード1を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_status_reports_zero_limit_violation(self) -> None:
        self.write_rows([("haiku", 100), ("opus", 8)])
        rc, _ = run_quiet(agent_ledger.status)
        self.assertEqual(rc, 1)


# {
#   責務: [MainTests: コマンドの振り分けと引数不正時の終了コードを検証する]
#   フィールド: [なし]
#   処理: [main の各分岐の戻り値を確認する]
# }
class MainTests(LedgerTestBase):
    # {
    #   責務: [test_main_without_args_returns_2: 引数が無いときに使い方を出して終了コード2を返すことを確認する]
    #   処理: [main(["prog"]) の戻り値と使い方の表示を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_main_without_args_returns_2(self) -> None:
        rc, out = run_quiet(agent_ledger.main, ["prog"])
        self.assertEqual(rc, 2)
        self.assertIn("使い方", out)

    # {
    #   責務: [test_main_rejects_non_numeric_count: 件数が数字でない record を終了コード2で弾くことを確認する]
    #   処理: [件数に文字列を入れて main を呼び、終了コード2と台帳の無作成を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_main_rejects_non_numeric_count(self) -> None:
        rc, _ = run_quiet(
            agent_ledger.main, ["prog", "record", "haiku", "many", "内容"]
        )
        self.assertEqual(rc, 2)
        self.assertFalse(self.ledger.exists())

    # {
    #   責務: [test_main_dispatches_record_and_status: record と status の振り分けを確認する]
    #   処理: [main で record 8件を記録して 0 を得て、続けて status が 0 を返すことを確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_main_dispatches_record_and_status(self) -> None:
        rc, _ = run_quiet(agent_ledger.main, ["prog", "record", "haiku", "8", "内容"])
        self.assertEqual(rc, 0)
        rc, _ = run_quiet(agent_ledger.main, ["prog", "status"])
        self.assertEqual(rc, 0)


if __name__ == "__main__":
    unittest.main()
