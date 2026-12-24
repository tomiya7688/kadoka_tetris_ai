#include "kadoka/tetris/random_stream.hpp"

#include <limits>

namespace kadoka::tetris {

namespace {

// 既存のSplitMix64系の加算定数。項目番号と位置へ掛けて、近い入力を離す。
constexpr std::uint64_t kGolden = 0x9E3779B97F4A7C15ULL;

}  // namespace

std::uint64_t mix64(std::uint64_t value) noexcept {
    // SevenBagのnext_randomと同じ混合式を、状態を持たない形で使う。
    std::uint64_t z = value;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31U);
}

std::uint64_t purpose_tag(RandomPurpose purpose) noexcept {
    // 用途IDごとに固定の定数を返す。値を変えると既存の導出結果も変わる。
    switch (purpose) {
        case RandomPurpose::Bag:
            return 0x5A6B7C8D9E0F1A2BULL;
        case RandomPurpose::Garbage:
            return 0x1B2C3D4E5F607182ULL;
        case RandomPurpose::Planner:
            return 0x93A4B5C6D7E8F901ULL;
        case RandomPurpose::Dataset:
            return 0x2C3D4E5F60718293ULL;
    }
    // 未知の用途IDは、既知の用途と衝突しない固定値として扱わず、0を返す。
    return 0;
}

std::uint64_t derive_purpose_seed(std::uint64_t root_seed, RandomPurpose purpose) noexcept {
    // 用途タグを混合してからroot_seedと混ぜ、用途ごとに別の基点を作る。
    return mix64(root_seed ^ mix64(purpose_tag(purpose)));
}

std::uint64_t derive_item_seed(std::uint64_t root_seed, RandomPurpose purpose, std::uint64_t item_index) noexcept {
    // 項目番号を黄金比の加算定数で離してから混合する。順序や完了時刻は使わない。
    const std::uint64_t purpose_seed = derive_purpose_seed(root_seed, purpose);
    return mix64(purpose_seed + item_index * kGolden);
}

std::uint64_t derive_raw_value(std::uint64_t item_seed, std::uint64_t draw_index) noexcept {
    // 項目seedと消費位置だけから値を決める。状態は更新しない。
    return mix64(item_seed + draw_index * kGolden);
}

std::uint64_t derive_bounded_value(std::uint64_t item_seed, std::uint64_t draw_index, std::uint64_t bound) noexcept {
    if (bound <= 1) return 0;
    // 2^64個の値をboundで等分できない端数を、下端側から棄却する。
    const std::uint64_t threshold = (std::numeric_limits<std::uint64_t>::max() - bound + 1) % bound;
    std::uint64_t value = derive_raw_value(item_seed, draw_index);
    // 棄却時は決定的な連鎖で次の値を作る。同じ入力なら同じ再試行列になる。
    while (value < threshold) {
        value = mix64(value);
    }
    return value % bound;
}

}  // namespace kadoka::tetris
