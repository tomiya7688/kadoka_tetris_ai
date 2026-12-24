import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.check_distribution_stage0 import (
    DEFAULT_DOC,
    evaluate,
    main,
)


# {"責務":{"make_doc":"段階 0 の節と切替前の決定の節を持つ最小の設計書の本文を作る"},
#  "処理":["段階 0 の節を作る（完了条件の行は任意）","切替前に決める項目を番号付きで並べる","後続の段階の節を置く"],
#  "引数":{"items":"項目の本文の配列（先頭から番号を振る）","with_done":"完了条件の行を含めるか"},
#  "戻り値":{"text":"設計書の本文"}}
def make_doc(items, with_done=True):
    done = "- 完了条件: 10 件のすべてが決定済みであること。\n" if with_done else ""
    lines = [
        "# 配布入口の切替計画",
        "",
        "### 段階 0: 切替前の決定（文書のみ）",
        "",
        "- 入口: なし。",
        done.rstrip("\n"),
        "- 戻し方: 本書の変更を revert します。",
        "",
        "### 段階 1: 並行の入口",
        "",
        "- 入口: なし。",
        "",
        "## 切替前に決めるべき事項",
        "",
    ]
    lines += [f"{i}. {text}" for i, text in enumerate(items, 1)]
    lines += ["", "## 変更履歴", "", "- 2026-12-24: 初版。", ""]
    return "\n".join(lines)


DECIDED_ITEM = "配布物の形式。決定済み: 単一 exe。"
ACCEPTED_ITEM = "SDL2 の同梱方法。未確認のまま切替する（利用者の承認待ち）。"
OPEN_ITEM = "旧版の期間。未確認です。"


class DistributionStage0Tests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def write_doc(self, text):
        path = self.root / "doc.md"
        path.write_text(text, encoding="utf-8")
        return path

    def run_main(self, path):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = main([str(path)])
        return code, buf.getvalue()

    def test_all_decided_meets_every_machine_condition(self):
        results, statuses = evaluate(make_doc([DECIDED_ITEM] * 10))
        self.assertTrue(all(r[2] for r in results), results)
        self.assertEqual(set(statuses.values()), {"decided"})
        code, out = self.run_main(self.write_doc(make_doc([DECIDED_ITEM] * 10)))
        self.assertEqual(code, 0)
        self.assertIn("OK  C3", out)
        self.assertIn("H2", out)  # 人手の項目は常に表示する

    def test_accepted_unconfirmed_marker_counts_as_met(self):
        items = [DECIDED_ITEM] * 9 + [ACCEPTED_ITEM]
        results, statuses = evaluate(make_doc(items))
        self.assertTrue(all(r[2] for r in results), results)
        self.assertEqual(statuses[10], "accepted")
        code, _ = self.run_main(self.write_doc(make_doc(items)))
        self.assertEqual(code, 0)

    def test_one_open_item_fails_c3_and_exits_1(self):
        items = [DECIDED_ITEM] * 9 + [OPEN_ITEM]
        results, statuses = evaluate(make_doc(items))
        by_id = {r[0]: r for r in results}
        self.assertTrue(by_id["C1"][2])
        self.assertTrue(by_id["C2"][2])
        self.assertFalse(by_id["C3"][2])
        self.assertIn("番号 [10]", by_id["C3"][3])
        self.assertEqual(statuses[10], "unconfirmed")
        code, out = self.run_main(self.write_doc(make_doc(items)))
        self.assertEqual(code, 1)
        self.assertIn("NG  C3", out)

    def test_nine_items_fails_c2(self):
        results, _ = evaluate(make_doc([DECIDED_ITEM] * 9))
        by_id = {r[0]: r for r in results}
        self.assertFalse(by_id["C2"][2])
        self.assertFalse(by_id["C3"][2])
        code, _ = self.run_main(self.write_doc(make_doc([DECIDED_ITEM] * 9)))
        self.assertEqual(code, 1)

    def test_missing_done_line_fails_c1(self):
        results, _ = evaluate(make_doc([DECIDED_ITEM] * 10, with_done=False))
        by_id = {r[0]: r for r in results}
        self.assertFalse(by_id["C1"][2])
        self.assertTrue(by_id["C2"][2])

    def test_missing_file_exits_1(self):
        code, _ = self.run_main(self.root / "no_such_doc.md")
        self.assertEqual(code, 1)

    def test_real_design_doc_has_ten_items_in_order(self):
        # 実際の設計書の項目数と番号の並びだけを確かめる（決定内容の変化には依存しない）
        text = DEFAULT_DOC.read_text(encoding="utf-8")
        results, statuses = evaluate(text)
        by_id = {r[0]: r for r in results}
        self.assertTrue(by_id["C1"][2], by_id["C1"])
        self.assertTrue(by_id["C2"][2], by_id["C2"])
        self.assertEqual(sorted(statuses), list(range(1, 11)))


if __name__ == "__main__":
    unittest.main()
