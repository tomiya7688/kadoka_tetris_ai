#include "kadoka/tetris/random_stream.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

using namespace kadoka::tetris;

namespace {

// 失敗件数。assertは無効化されうるため、終了コードへ直接反映する。
int g_failures = 0;

// {
//   責務: [check: 条件が偽なら失敗件数を増やし、名前を標準エラーへ出す]
//   処理: [条件がfalseなら失敗件数を1増やし、名前を表示する]
//   引数: [condition: 検証する条件 name: 失敗時に表示する検証名]
//   戻り値: [なし]
//   副作用: [g_failuresを更新し、失敗時は標準エラーへ出力する]
// }
void check(bool condition, const char* name) {
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAILED: %s\n", name);
    }
}

// {
//   責務: [fill_items: 指定した項目範囲の導出結果を、項目番号の位置へ書き込む]
//   処理: [各項目について項目seedを導出し、先頭数個の乱数と上限付き値を結果へ格納する]
//   引数: [root: root_seed purpose: 用途ID begin: 開始項目番号 end: 終了項目番号（含まない） out: 項目番号の位置へ書き込む結果]
//   戻り値: [なし]
//   副作用: [outの範囲内の要素を書き換える。他の状態は変更しない]
// }
void fill_items(std::uint64_t root, RandomPurpose purpose, std::size_t begin, std::size_t end,
                std::vector<std::uint64_t>& out) {
    constexpr std::uint64_t kDraws = 8;
    for (std::size_t item = begin; item < end; ++item) {
        const std::uint64_t item_seed = derive_item_seed(root, purpose, static_cast<std::uint64_t>(item));
        // 項目番号ごとに、棄却を含む上限付き値と生の値を混ぜて1つの指紋にする。
        std::uint64_t fingerprint = 0;
        for (std::uint64_t draw = 0; draw < kDraws; ++draw) {
            fingerprint = mix64(fingerprint ^ derive_raw_value(item_seed, draw));
            fingerprint = mix64(fingerprint ^ derive_bounded_value(item_seed, draw, 7));
        }
        out[item] = fingerprint;
    }
}

// {
//   責務: [test_same_input_same_output: 同じ入力には常に同じ導出結果が得られることを確認する]
//   処理: [同じ引数で2回導出し、seed・生の値・上限付き値が一致するか比べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [check経由で失敗件数を更新する]
// }
void test_same_input_same_output() {
    for (std::uint64_t root : {0ULL, 1ULL, 42ULL, 0xFFFFFFFFFFFFFFFFULL}) {
        const std::uint64_t seed_a = derive_purpose_seed(root, RandomPurpose::Bag);
        const std::uint64_t seed_b = derive_purpose_seed(root, RandomPurpose::Bag);
        check(seed_a == seed_b, "same root and purpose give same purpose seed");

        const std::uint64_t item_a = derive_item_seed(root, RandomPurpose::Garbage, 5);
        const std::uint64_t item_b = derive_item_seed(root, RandomPurpose::Garbage, 5);
        check(item_a == item_b, "same item gives same item seed");

        for (std::uint64_t draw = 0; draw < 64; ++draw) {
            check(derive_raw_value(item_a, draw) == derive_raw_value(item_b, draw),
                  "same item and draw give same raw value");
            check(derive_bounded_value(item_a, draw, 7) == derive_bounded_value(item_b, draw, 7),
                  "same item and draw give same bounded value");
        }
    }
}

// {
//   責務: [test_purposes_differ: 用途が違えば導出結果が違うことを確認する]
//   処理: [同じroot_seedで全用途の組を比べ、purpose_seedと先頭の乱数列が一致しないことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [check経由で失敗件数を更新する]
// }
void test_purposes_differ() {
    const RandomPurpose purposes[] = {RandomPurpose::Bag, RandomPurpose::Garbage, RandomPurpose::Planner,
                                      RandomPurpose::Dataset};
    for (std::uint64_t root : {0ULL, 1ULL, 42ULL, 0xFFFFFFFFFFFFFFFFULL}) {
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t j = i + 1; j < 4; ++j) {
                const std::uint64_t seed_i = derive_purpose_seed(root, purposes[i]);
                const std::uint64_t seed_j = derive_purpose_seed(root, purposes[j]);
                check(seed_i != seed_j, "different purposes give different purpose seeds");

                const std::uint64_t item_i = derive_item_seed(root, purposes[i], 0);
                const std::uint64_t item_j = derive_item_seed(root, purposes[j], 0);
                bool any_raw_differs = false;
                for (std::uint64_t draw = 0; draw < 8; ++draw) {
                    if (derive_raw_value(item_i, draw) != derive_raw_value(item_j, draw)) {
                        any_raw_differs = true;
                    }
                }
                check(any_raw_differs, "different purposes give different raw streams");
            }
        }
    }
}

// {
//   責務: [test_items_differ: 同じ用途でも項目番号が違えば別の乱数列になることを確認する]
//   処理: [項目0から数項目分のseedを導出し、互いに一致しないことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [check経由で失敗件数を更新する]
// }
void test_items_differ() {
    std::vector<std::uint64_t> seeds;
    for (std::uint64_t item = 0; item < 256; ++item) {
        seeds.push_back(derive_item_seed(7, RandomPurpose::Bag, item));
    }
    bool all_unique = true;
    for (std::size_t i = 0; i < seeds.size(); ++i) {
        for (std::size_t j = i + 1; j < seeds.size(); ++j) {
            if (seeds[i] == seeds[j]) all_unique = false;
        }
    }
    check(all_unique, "different item indices give different item seeds");
}

// {
//   責務: [test_order_independent: 項目の生成順序や並列分割によらず結果が一致することを確認する]
//   処理: [昇順・降順で導出し、さらに2種類のワーカー数で並列に導出して、項目番号ごとの結果を比べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [std::threadを起動して終了を待つ。check経由で失敗件数を更新する]
// }
void test_order_independent() {
    constexpr std::size_t kItems = 256;
    const std::uint64_t root = 20261224;
    const RandomPurpose purpose = RandomPurpose::Garbage;

    std::vector<std::uint64_t> forward(kItems);
    fill_items(root, purpose, 0, kItems, forward);

    // 降順に1項目ずつ導出する。
    std::vector<std::uint64_t> reverse(kItems);
    for (std::size_t item = kItems; item-- > 0;) {
        fill_items(root, purpose, item, item + 1, reverse);
    }
    check(forward == reverse, "reverse order gives the same per-item results");

    // 項目を交互に割り当てる並列分割を、ワーカー数を変えて2回試す。
    for (std::size_t workers : {3U, 8U}) {
        std::vector<std::uint64_t> parallel(kItems, 0);
        std::vector<std::thread> threads;
        for (std::size_t worker = 0; worker < workers; ++worker) {
            threads.emplace_back([&, worker]() {
                for (std::size_t item = worker; item < kItems; item += workers) {
                    fill_items(root, purpose, item, item + 1, parallel);
                }
            });
        }
        for (std::thread& thread : threads) {
            thread.join();
        }
        check(forward == parallel, "parallel generation gives the same per-item results");
    }
}

// {
//   責務: [test_bounded_range: 上限付き値が常に上限未満になり、境界値を正しく扱うことを確認する]
//   処理: [bound=0,1は0を返すことを確かめ、bound=7などで多数の値が範囲内に収まるか調べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [check経由で失敗件数を更新する]
// }
void test_bounded_range() {
    const std::uint64_t item_seed = derive_item_seed(3, RandomPurpose::Dataset, 9);
    for (std::uint64_t draw = 0; draw < 100; ++draw) {
        check(derive_bounded_value(item_seed, draw, 0) == 0, "bound 0 gives 0");
        check(derive_bounded_value(item_seed, draw, 1) == 0, "bound 1 gives 0");
        check(derive_bounded_value(item_seed, draw, 7) < 7, "bounded value is below bound");
    }
}

// {
//   責務: [test_planner_does_not_affect_bag: 探索側の消費が増えてもツモ用の導出結果が変わらないことを確認する]
//   処理: [ツモ用の値を先に取り、探索用の値を大量に導出してから再度ツモ用の値を取って比べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [check経由で失敗件数を更新する]
// }
void test_planner_does_not_affect_bag() {
    const std::uint64_t root = 99;
    const std::uint64_t bag_before = derive_item_seed(root, RandomPurpose::Bag, 0);
    // 探索側の導出を大量に行い、その集計値を2回で比べる。
    std::uint64_t planner_sum_first = 0;
    std::uint64_t planner_sum_second = 0;
    for (std::uint64_t rollout = 0; rollout < 10000; ++rollout) {
        const std::uint64_t planner_seed = derive_item_seed(root, RandomPurpose::Planner, rollout);
        planner_sum_first ^= derive_raw_value(planner_seed, rollout);
    }
    for (std::uint64_t rollout = 0; rollout < 10000; ++rollout) {
        const std::uint64_t planner_seed = derive_item_seed(root, RandomPurpose::Planner, rollout);
        planner_sum_second ^= derive_raw_value(planner_seed, rollout);
    }
    check(planner_sum_first == planner_sum_second, "planner derivation is deterministic");
    const std::uint64_t bag_after = derive_item_seed(root, RandomPurpose::Bag, 0);
    check(bag_before == bag_after, "planner consumption does not change bag seed");
}

}  // namespace

// {
//   責務: [main: 乱数streamの導出規則が設計どおりであることを確認する]
//   処理: [各検証関数を実行し、失敗件数を終了コードへ反映する]
//   引数: [なし]
//   戻り値: [全検証が通れば0、1件以上失敗すれば1]
// }
int main() {
    test_same_input_same_output();
    test_purposes_differ();
    test_items_differ();
    test_order_independent();
    test_bounded_range();
    test_planner_does_not_affect_bag();
    return g_failures == 0 ? 0 : 1;
}
