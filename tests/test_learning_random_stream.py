"""tools.learning.random_stream の導出式を検査する unittest。

値は C++ の core/src/random_stream.cpp をコンパイルして得た結果と一致させてある。
golden fixture（tests/fixtures/random_stream_golden.json）は別単位が作るため、
無い環境では、その検査だけを skip する。
"""

import json
import unittest
from pathlib import Path

from tools.learning.random_stream import (
    MASK64,
    RANDOM_STREAM_VERSION,
    RandomPurpose,
    derive_bounded_value,
    derive_item_seed,
    derive_purpose_seed,
    derive_raw_value,
    mix64,
    purpose_tag,
)

GOLDEN_PATH = Path(__file__).resolve().parent / "fixtures" / "random_stream_golden.json"


# {
#   責務: [_load_golden_entries: golden fixture の検査エントリ一覧を読み込む]
#   処理: [GOLDEN_PATH のJSONを開き、version を確認してから entries 配列を返す]
#   引数: [なし]
#   戻り値: [エントリの辞書のリスト。root_seed・purpose・item_index・item_seed・draws を持つ]
#   副作用: [ファイルを読み込む]
#   エラー: [JSONとして不正な場合は json.JSONDecodeError、版が1以外の場合は AssertionError を送出する]
#   補足: [fixture の値は 0x付き16進文字列で、読み込み時に整数へ変換する]
# }
def _load_golden_entries():
    with GOLDEN_PATH.open(encoding="utf-8") as fh:
        data = json.load(fh)
    assert data["version"] == RANDOM_STREAM_VERSION, (
        "golden fixture の版が導出規則の版と一致しない"
    )
    return data["entries"]


class RandomStreamVersionTest(unittest.TestCase):
    # {
    #   責務: [RandomStreamVersionTest: 版番号と用途IDの値を検査する]
    #   補足: [版番号と用途IDは導出結果と組で固定されるため、変わると検査が落ちる]
    # }

    def test_version_is_one(self):
        # 版番号は C++ の kRandomStreamVersion と同じ 1 であること。
        self.assertEqual(RANDOM_STREAM_VERSION, 1)

    def test_purpose_ids_match_cpp_enum(self):
        # 用途IDは C++ の enum class RandomPurpose と同じ 0〜3 であること。
        self.assertEqual(int(RandomPurpose.Bag), 0)
        self.assertEqual(int(RandomPurpose.Garbage), 1)
        self.assertEqual(int(RandomPurpose.Planner), 2)
        self.assertEqual(int(RandomPurpose.Dataset), 3)


class Mix64Test(unittest.TestCase):
    # {
    #   責務: [Mix64Test: mix64 の既知値と切り詰めを検査する]
    #   補足: [期待値は C++ の mix64 の出力から取った]
    # }

    def test_known_values(self):
        # C++ の出力と一致すること。
        self.assertEqual(mix64(0), 0)
        self.assertEqual(mix64(1), 6238072747940578789)
        self.assertEqual(mix64(12345), 17540659726606785873)
        self.assertEqual(mix64(MASK64), 13029008266876403067)

    def test_result_is_64bit(self):
        # 入力が64bit範囲を超えても、結果は下位64bitに収まること。
        self.assertEqual(mix64(MASK64 + 1), mix64(0))
        self.assertTrue(0 <= mix64(MASK64) <= MASK64)


class PurposeDerivationTest(unittest.TestCase):
    # {
    #   責務: [PurposeDerivationTest: 用途タグと用途別seedの値を検査する]
    #   補足: [期待値は C++ の出力から取った。未知の用途は0となること]
    # }

    def test_purpose_tags(self):
        # 用途ごとの固定タグが C++ の定数と一致すること。
        self.assertEqual(purpose_tag(RandomPurpose.Bag), 0x5A6B7C8D9E0F1A2B)
        self.assertEqual(purpose_tag(RandomPurpose.Garbage), 0x1B2C3D4E5F607182)
        self.assertEqual(purpose_tag(RandomPurpose.Planner), 0x93A4B5C6D7E8F901)
        self.assertEqual(purpose_tag(RandomPurpose.Dataset), 0x2C3D4E5F60718293)

    def test_unknown_purpose_tag_is_zero(self):
        # C++ の default と同じく、未知の用途IDは0を返すこと。
        self.assertEqual(purpose_tag(99), 0)

    def test_purpose_seed_known_values(self):
        # root_seed=42 の用途別seedが C++ の出力と一致すること。
        self.assertEqual(
            derive_purpose_seed(42, RandomPurpose.Bag), 9330845402276983828
        )
        self.assertEqual(
            derive_purpose_seed(42, RandomPurpose.Garbage), 7149607129239105532
        )

    def test_purposes_differ(self):
        # 同じ root_seed でも用途ごとに purpose_seed が異なること。
        seeds = {derive_purpose_seed(42, p) for p in RandomPurpose}
        self.assertEqual(len(seeds), len(RandomPurpose))


class ItemAndRawValueTest(unittest.TestCase):
    # {
    #   責務: [ItemAndRawValueTest: 項目seedと生の乱数値を検査する]
    #   補足: [期待値は C++ の出力から取った。項目番号の範囲外は下位64bitへ切り詰めること]
    # }

    def test_item_seed_known_value(self):
        # root_seed=42、Bag、項目5 の項目seedが C++ の出力と一致すること。
        self.assertEqual(
            derive_item_seed(42, RandomPurpose.Bag, 5), 8835591595284405480
        )

    def test_raw_value_known_value(self):
        # 項目seedの draw 0 番目の生の値が C++ の出力と一致すること。
        item_seed = derive_item_seed(42, RandomPurpose.Bag, 5)
        self.assertEqual(derive_raw_value(item_seed, 0), 11590960109688468194)

    def test_same_input_same_output(self):
        # 同じ入力には常に同じ値を返すこと。
        a = derive_item_seed(7, RandomPurpose.Garbage, 3)
        b = derive_item_seed(7, RandomPurpose.Garbage, 3)
        self.assertEqual(a, b)
        self.assertEqual(derive_raw_value(a, 9), derive_raw_value(b, 9))

    def test_negative_input_is_truncated_to_64bit(self):
        # 負の入力は64bitの2の補数として扱われ、C++ の unsigned 変換と一致すること。
        self.assertEqual(derive_raw_value(-1, 0), derive_raw_value(MASK64, 0))


class BoundedValueTest(unittest.TestCase):
    # {
    #   責務: [BoundedValueTest: 上限付きの値（棄却サンプリング）を検査する]
    #   補足: [期待値は C++ の出力から取った。bound が0または1なら0となること]
    # }

    def test_bound_zero_and_one_return_zero(self):
        # bound が0または1のとき、常に0を返すこと。
        item_seed = derive_item_seed(42, RandomPurpose.Bag, 5)
        self.assertEqual(derive_bounded_value(item_seed, 0, 0), 0)
        self.assertEqual(derive_bounded_value(item_seed, 0, 1), 0)

    def test_known_values(self):
        # C++ の出力と一致すること。
        item_seed = derive_item_seed(42, RandomPurpose.Bag, 5)
        self.assertEqual(derive_bounded_value(item_seed, 0, 10), 4)
        self.assertEqual(derive_bounded_value(item_seed, 1, 1000), 765)

    def test_result_is_in_range(self):
        # 結果は 0 以上 bound 未満であること。
        item_seed = derive_item_seed(20261224, RandomPurpose.Planner, 0)
        for bound in (2, 3, 7, 1000, (1 << 63) + 5, MASK64):
            for draw in range(16):
                value = derive_bounded_value(item_seed, draw, bound)
                self.assertTrue(0 <= value < bound, (draw, bound, value))


class GoldenFixtureTest(unittest.TestCase):
    # {
    #   責務: [GoldenFixtureTest: golden fixture の全エントリが Python 側で一致することを検査する]
    #   処理: [各エントリの用途名から項目seedを導出して item_seed と比べ、続けて draws の各位置を生の乱数値と比べる]
    #   補足: [fixture が無い環境では skip する。用途は名前（Bag など）で指定される]
    # }

    @unittest.skipUnless(GOLDEN_PATH.exists(), "golden fixture が無いため skip する")
    def test_all_golden_values_match(self):
        entries = _load_golden_entries()
        self.assertTrue(entries, "golden fixture に検査エントリが無い")
        for index, entry in enumerate(entries):
            purpose = RandomPurpose[entry["purpose"]]
            root_seed = entry["root_seed"]
            item_index = entry["item_index"]
            with self.subTest(
                index=index, purpose=entry["purpose"], item_index=item_index
            ):
                item_seed = derive_item_seed(root_seed, purpose, item_index)
                self.assertEqual(item_seed, int(entry["item_seed"], 16))
                for draw_index, draw_hex in enumerate(entry["draws"]):
                    self.assertEqual(
                        derive_raw_value(item_seed, draw_index),
                        int(draw_hex, 16),
                        f"draw_index={draw_index}",
                    )


if __name__ == "__main__":
    unittest.main()
