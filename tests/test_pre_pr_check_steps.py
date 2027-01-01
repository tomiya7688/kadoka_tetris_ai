"""tools/pre_pr_check.sh に検査スクリプトとそのテストの工程があることを確かめるテスト。"""

from __future__ import annotations

from pathlib import Path
import unittest

# {
#   "責務": "pre_pr_check.sh の本文を読み、新しい工程の名前が含まれることを確かめる",
#   "補足": ["読み取りだけを行い、スクリプトを実行しない"]
# }
SCRIPT = Path(__file__).resolve().parent.parent / "tools" / "pre_pr_check.sh"

# 本文に含まれているべき工程の名前（検査スクリプトとそのテストの実行）
REQUIRED_STEP_NAMES = (
    "tools/check_unverified_index.py",
    "tools/check_test_correspondence.py",
    "tests.test_check_unverified_index",
    "tests.test_check_test_correspondence",
)


class PrePrCheckStepsTest(unittest.TestCase):
    """pre_pr_check.sh に新しい工程の名前が含まれることを確かめるテスト。"""

    # 責務: スクリプトの本文を文字列として読み込む。
    # 処理: tools/pre_pr_check.sh を UTF-8 で読み、全文を返す。
    # 引数: なし
    # 戻り値: スクリプト本文の文字列
    def _script_text(self) -> str:
        return SCRIPT.read_text(encoding="utf-8")

    # 責務: 新しい工程の名前がすべて pre_pr_check.sh の本文にあることを確かめる。
    # 処理: REQUIRED_STEP_NAMES の各名前について、本文に含まれるかを確認する。
    # 引数: なし
    # 戻り値: なし（含まれない名前があればテストが失敗する）
    def test_index_checks_and_tests_are_in_script(self) -> None:
        text = self._script_text()
        for name in REQUIRED_STEP_NAMES:
            with self.subTest(step=name):
                self.assertIn(name, text)


if __name__ == "__main__":
    unittest.main()
