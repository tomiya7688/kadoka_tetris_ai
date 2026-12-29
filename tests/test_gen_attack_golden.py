import tempfile
import unittest
from pathlib import Path

from tools import gen_attack_golden as gen

GOLDEN_PATH = gen.REPO_ROOT / "tests_cpp" / "data" / "attack_golden.txt"


# {
#   "責務": { "GenAttackGoldenTests": "生成器が [Mini] 節を出し、本体・差分の節と現在の golden を変えないことを確かめる" },
#   "処理": ["生成結果を一時ディレクトリへ書き、現在の golden と行単位で比べる"],
#   "引数": {},
#   "戻り値": {},
#   "エラー": {},
#   "補足": ["一時ファイルは tempfile に置き、リポジトリの golden は書き換えない"]
# }
class GenAttackGoldenTests(unittest.TestCase):
    # {
    #   "責務": { "_generate_text": "全節を含む golden の本文を一時ファイルに生成して読み戻す" },
    #   "処理": ["make_rows と make_mini_rows の結果を write_golden で書き出す", "書いた本文を返す"],
    #   "引数": {},
    #   "戻り値": { "text": "生成された golden の本文" },
    #   "エラー": {},
    #   "補足": []
    # }
    def _generate_text(self) -> str:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "attack_golden.txt"
            gen.write_golden(path, gen.make_rows(), gen.make_mini_rows())
            return path.read_text(encoding="utf-8")

    # {
    #   "責務": { "test_mini_section_has_48_rows": "[Mini] 節が 2 × 2 × 6 × 2 = 48 行、5 欄で出る" },
    #   "処理": ["生成本文から [Mini] 以降の行を取り出す", "件数と欄数を確かめる"],
    #   "引数": {},
    #   "戻り値": {},
    #   "エラー": {},
    #   "補足": []
    # }
    def test_mini_section_has_48_rows(self):
        text = self._generate_text()
        self.assertIn("\n[Mini]\n", text)
        mini_lines = text.split("\n[Mini]\n", 1)[1].splitlines()
        self.assertEqual(len(mini_lines), 48)
        for line in mini_lines:
            self.assertEqual(len(line.split("\t")), 5, line)

    # {
    #   "責務": { "test_mini_values_follow_confirmed_table": "Mini の基本値（Single 0、Double 1）と倍率・PC の値が確定表どおりか確かめる" },
    #   "処理": ["combo 0 の基本値を確かめる", "PC の +10 と、コンボ 5 の倍率を確かめる"],
    #   "引数": {},
    #   "戻り値": {},
    #   "エラー": {},
    #   "補足": ["値は attack_golden.txt の [Mini] 節と同じ組を比べる"]
    # }
    def test_mini_values_follow_confirmed_table(self):
        rows = {
            (lines, b2b, combo, pc): expected
            for lines, b2b, combo, pc, expected in gen.make_mini_rows()
        }
        self.assertEqual(rows[(1, False, 0, False)], 0)
        self.assertEqual(rows[(2, False, 0, False)], 1)
        self.assertEqual(rows[(1, True, 0, False)], 1)
        self.assertEqual(rows[(2, True, 0, False)], 2)
        self.assertEqual(rows[(1, False, 0, True)], 10)
        self.assertEqual(rows[(2, True, 5, False)], 4)
        self.assertEqual(rows[(2, True, 5, True)], 14)

    # {
    #   "責務": { "test_body_and_diff_sections_unchanged": "[Mini] 節の追加で、本体と差分の節の行が現在の golden と変わらないことを確かめる" },
    #   "処理": ["生成本文と golden の [Mini] より前の部分を比べる", "本体 240 件と差分 94 件の件数を確かめる"],
    #   "引数": {},
    #   "戻り値": {},
    #   "エラー": {},
    #   "補足": ["件数は現在の golden の見出し（総数 240、差分 94）と一致する"]
    # }
    def test_body_and_diff_sections_unchanged(self):
        generated = self._generate_text().split("\n[Mini]\n", 1)[0]
        golden = GOLDEN_PATH.read_text(encoding="utf-8").split("\n[Mini]\n", 1)[0]
        self.assertEqual(generated, golden)
        self.assertEqual(len(gen.make_rows()), 240)
        self.assertEqual(len([row for row in gen.make_rows() if row[5] != row[6]]), 94)

    # {
    #   "責務": { "test_regenerated_file_matches_golden": "再生成した全文が現在の attack_golden.txt と一致することを確かめる" },
    #   "処理": ["生成本文を作る", "現在の golden と全行比べる"],
    #   "引数": {},
    #   "戻り値": {},
    #   "エラー": {},
    #   "補足": ["差分が出た場合は生成器を直し、golden は直さない"]
    # }
    def test_regenerated_file_matches_golden(self):
        self.assertEqual(self._generate_text(), GOLDEN_PATH.read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
