"""C++ の core/src/random_stream.cpp の乱数導出を Python へ移した実装。

用途ごとの seed、項目ごとの seed、乱数値、上限付き値を、C++ と同じ式で導出する。
64bit の演算はすべて 0xFFFFFFFFFFFFFFFF で切り詰める。状態は持たない。
"""

from enum import IntEnum

# 64bit 整数への切り詰めに使うマスク。
MASK64 = 0xFFFFFFFFFFFFFFFF

# 既存の SplitMix64 系の加算定数。項目番号と消費位置へ掛けて、近い入力を離す。
GOLDEN = 0x9E3779B97F4A7C15

# 導出規則の版番号。導出規則を変えたら上げる。
RANDOM_STREAM_VERSION = 1


# {
#   責務: [RandomPurpose: 乱数streamの用途IDを表す。用途ごとに独立した乱数列を導出する]
#   値: [Bag: ツモ列 Garbage: おじゃまの穴列 Planner: 探索側のロールアウト Dataset: 学習データの抽出]
#   補足: [用途IDの値は版番号と組で固定する。C++ の enum class RandomPurpose と同じ値]
# }
class RandomPurpose(IntEnum):
    Bag = 0
    Garbage = 1
    Planner = 2
    Dataset = 3


# 用途IDごとの固定タグ。値を変えると既存の導出結果も変わる。
_PURPOSE_TAGS = {
    RandomPurpose.Bag: 0x5A6B7C8D9E0F1A2B,
    RandomPurpose.Garbage: 0x1B2C3D4E5F607182,
    RandomPurpose.Planner: 0x93A4B5C6D7E8F901,
    RandomPurpose.Dataset: 0x2C3D4E5F60718293,
}


# {
#   責務: [mix64: 64bit値をSplitMix64系の式で混合する。状態を持たない純関数]
#   処理: [右シフトと排他的論理和で上位を下位へ混ぜ、定数乗算を2回挟んで最後にもう一度混ぜる]
#   引数: [value: 混合する64bit値（範囲外の整数は下位64bitへ切り詰める）]
#   戻り値: [混合後の64bit値。同じ入力には常に同じ値を返す]
#   補足: [C++ の mix64 と同じ式。SevenBag の next_random と同じ混合式]
# }
def mix64(value):
    z = value & MASK64
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
    return z ^ (z >> 31)


# {
#   責務: [purpose_tag: 用途IDから固定の整数タグを返す]
#   処理: [用途IDを対応する固定定数へ変換する。未知の値は0を返す]
#   引数: [purpose: RandomPurpose の値、または同じ整数値]
#   戻り値: [用途ごとに異なる固定の64bit整数タグ。未知の用途は0]
#   補足: [C++ の switch の default と同じく、未知の用途は0として扱う]
# }
def purpose_tag(purpose):
    try:
        key = RandomPurpose(purpose)
    except ValueError:
        return 0
    return _PURPOSE_TAGS[key]


# {
#   責務: [derive_purpose_seed: root_seedと用途から用途別のseedを導出する]
#   処理: [purpose_seed = mix64(root_seed XOR mix64(purpose_tag))]
#   引数: [root_seed: 利用者が指定するseed purpose: 用途ID]
#   戻り値: [用途別の64bit seed]
#   補足: [状態を持たない。他の用途の消費回数には依存しない]
# }
def derive_purpose_seed(root_seed, purpose):
    return mix64((root_seed & MASK64) ^ mix64(purpose_tag(purpose)))


# {
#   責務: [derive_item_seed: 用途別seedと項目番号から、項目ごとのseedを導出する]
#   処理: [purpose_seed を求め、item_seed = mix64(purpose_seed + item_index × GOLDEN) を返す]
#   引数: [root_seed: 利用者が指定するseed purpose: 用途ID item_index: ゲーム番号などの項目番号]
#   戻り値: [項目別の64bit seed]
#   補足: [並列ワーカー数や完了順に依存しない]
# }
def derive_item_seed(root_seed, purpose, item_index):
    purpose_seed = derive_purpose_seed(root_seed, purpose)
    return mix64((purpose_seed + (item_index & MASK64) * GOLDEN) & MASK64)


# {
#   責務: [derive_raw_value: 項目seedのdraw_index番目の64bit乱数値を導出する]
#   処理: [mix64(item_seed + draw_index × GOLDEN) を返す]
#   引数: [item_seed: derive_item_seed の戻り値 draw_index: 項目内で消費する位置]
#   戻り値: [64bitの乱数値]
#   補足: [項目内の位置だけで決まる。状態は更新しない]
# }
def derive_raw_value(item_seed, draw_index):
    return mix64((item_seed + (draw_index & MASK64) * GOLDEN) & MASK64)


# {
#   責務: [derive_bounded_value: 項目seedのdraw_index番目から、剰余の偏りを避けた上限未満の値を導出する]
#   処理: [1: boundが0または1なら0を返す 2: 端数の閾値 (2^64 - bound) mod bound 未満の値は、mix64 で連鎖させて棄却する 3: 採用した値を bound で割った余りを返す]
#   引数: [item_seed: derive_item_seed の戻り値 draw_index: 項目内で消費する位置 bound: 生成範囲の上限（この値自体は含めない）]
#   戻り値: [boundが2以上なら0以上bound未満の値。boundが0または1なら0]
#   補足: [再試行は決定的な連鎖で行うため、同じ入力には常に同じ値を返す。C++ の棄却式と同じ]
# }
def derive_bounded_value(item_seed, draw_index, bound):
    bound &= MASK64
    if bound <= 1:
        return 0
    # 2^64 個の値を bound で等分できない端数を、下端側から棄却する。
    threshold = (MASK64 - bound + 1) % bound
    value = derive_raw_value(item_seed, draw_index)
    # 棄却時は決定的な連鎖で次の値を作る。
    while value < threshold:
        value = mix64(value)
    return value % bound
