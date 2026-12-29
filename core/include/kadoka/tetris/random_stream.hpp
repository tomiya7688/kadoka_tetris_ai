#pragma once

#include <cstdint>

namespace kadoka::tetris {

// {
//   責務: [RandomPurpose: 乱数streamの用途IDを表す。用途ごとに独立した乱数列を導出する]
//   値: [Bag: ツモ列 Garbage: おじゃまの穴列 Planner: 探索側のロールアウト Dataset: 学習データの抽出]
//   補足: [用途IDの値は版番号と組で固定する。値を変えると既存の導出結果も変わる]
// }
enum class RandomPurpose : std::uint8_t {
    Bag = 0,
    Garbage = 1,
    Planner = 2,
    Dataset = 3,
};

// {
//   責務: [kRandomStreamVersion: 導出規則の版番号を表す]
//   値: [1]
//   補足: [導出規則を変えたら版を上げる。版が変わると、同じroot_seedでも結果が変わる]
// }
inline constexpr std::uint32_t kRandomStreamVersion = 1;

// {
//   責務: [mix64: 64bit値をSplitMix64系の式で混合する。状態を持たない純関数]
//   処理: [1: 右シフトと排他的論理和で上位ビットを下位へ混ぜる 2: 定数乗算を2回挟んで混合し、最後にもう一度混ぜる]
//   引数: [value: 混合する64bit値]
//   戻り値: [混合後の64bit値。同じ入力には常に同じ値を返す]
//   補足: [SevenBagのnext_randomと同じ混合式。状態を進めない点だけが異なる]
// }
[[nodiscard]] std::uint64_t mix64(std::uint64_t value) noexcept;

// {
//   責務: [purpose_tag: 用途IDから固定の整数タグを返す]
//   処理: [用途IDを対応する固定定数へ変換する。未知の値は0を返す]
//   引数: [purpose: 用途ID]
//   戻り値: [用途ごとに異なる固定の64bit整数タグ]
//   補足: [タグが用途ごとに異なるため、同じroot_seedでも用途ごとに別のpurpose_seedになる]
// }
[[nodiscard]] std::uint64_t purpose_tag(RandomPurpose purpose) noexcept;

// {
//   責務: [derive_purpose_seed: root_seedと用途から用途別のseedを導出する]
//   処理: [purpose_seed = mix64(root_seed XOR mix64(purpose_tag))]
//   引数: [root_seed: 利用者が指定するseed purpose: 用途ID]
//   戻り値: [用途別の64bit seed]
//   補足: [状態を持たず、同じ引数には常に同じ値を返す。他の用途の消費回数には依存しない]
// }
[[nodiscard]] std::uint64_t derive_purpose_seed(std::uint64_t root_seed, RandomPurpose purpose) noexcept;

// {
//   責務: [derive_item_seed: 用途別seedと項目番号から、項目ごとのseedを導出する]
//   処理: [item_seed = mix64(purpose_seed + item_index × GOLDEN)]
//   引数: [root_seed: 利用者が指定するseed purpose: 用途ID item_index: ゲーム番号などの項目番号]
//   戻り値: [項目別の64bit seed]
//   補足: [並列ワーカー数や完了順に依存しない。GOLDENは既存のSplitMix64系の加算定数]
// }
[[nodiscard]] std::uint64_t derive_item_seed(std::uint64_t root_seed, RandomPurpose purpose,
                                             std::uint64_t item_index) noexcept;

// {
//   責務: [derive_raw_value: 項目seedのdraw_index番目の64bit乱数値を導出する]
//   処理: [mix64(item_seed + draw_index × GOLDEN) を返す]
//   引数: [item_seed: derive_item_seedの戻り値 draw_index: 項目内で消費する位置]
//   戻り値: [64bitの乱数値]
//   補足: [項目内の位置だけで決まる。他の項目の消費回数には影響されない]
// }
[[nodiscard]] std::uint64_t derive_raw_value(std::uint64_t item_seed, std::uint64_t draw_index) noexcept;

// {
//   責務: [derive_bounded_value: 項目seedのdraw_index番目から、剰余の偏りを避けた上限未満の値を導出する]
//   処理: [1: boundが0または1なら0を返す 2: derive_raw_valueの値が端数の閾値未満なら、mix64で連鎖させて再試行する 3: 採用した値をboundで割った余りを返す]
//   引数: [item_seed: derive_item_seedの戻り値 draw_index: 項目内で消費する位置 bound: 生成範囲の上限（この値自体は含めない）]
//   戻り値: [boundが2以上なら0以上bound未満の値。boundが0または1なら0]
//   補足: [再試行は決定的な連鎖で行うため、同じ入力には常に同じ値を返す]
// }
[[nodiscard]] std::uint64_t derive_bounded_value(std::uint64_t item_seed, std::uint64_t draw_index,
                                                 std::uint64_t bound) noexcept;

} // namespace kadoka::tetris
