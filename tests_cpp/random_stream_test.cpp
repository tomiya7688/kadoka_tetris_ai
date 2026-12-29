#include "kadoka/tetris/random_stream.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using namespace kadoka::tetris;

namespace {

// 失敗件数。assertは無効化されうるため、終了コードへ直接反映する。
int g_failures = 0;

// ゴールデンJSONに含まれる項目の件数。root 3種 × 用途 3種 × 項目 3種。
constexpr std::size_t kGoldenEntryCount = 27;

// ゴールデンJSONの1項目分の期待値。
struct GoldenEntry {
    std::uint64_t root_seed = 0;
    RandomPurpose purpose = RandomPurpose::Bag;
    std::uint64_t item_index = 0;
    std::uint64_t item_seed = 0;
    std::vector<std::uint64_t> draws;
};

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
            if (seeds[i] == seeds[j])
                all_unique = false;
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

// {
//   責務: [parse_purpose: JSONの用途名を用途IDへ変換する]
//   処理: [既知の用途名と完全一致する場合だけ対応する用途IDを設定する]
//   引数: [name: JSONに書かれた用途名 out: 変換結果の用途ID]
//   戻り値: [既知の用途名ならtrue、未知の名前ならfalse]
// }
bool parse_purpose(const std::string& name, RandomPurpose& out) {
    if (name == "Bag") {
        out = RandomPurpose::Bag;
    } else if (name == "Garbage") {
        out = RandomPurpose::Garbage;
    } else if (name == "Planner") {
        out = RandomPurpose::Planner;
    } else if (name == "Dataset") {
        out = RandomPurpose::Dataset;
    } else {
        return false;
    }
    return true;
}

// {
//   責務: [find_value_start: 1行の中でキーに対応する値の開始位置を探す]
//   処理: ["キー": の後ろの空白を読み飛ばした位置を返す]
//   引数: [line: JSONの1行 key: キー名]
//   戻り値: [値の開始位置。キーが無ければstd::string::npos]
// }
std::size_t find_value_start(const std::string& line, const std::string& key) {
    const std::string pattern = "\"" + key + "\":";
    const std::size_t pos = line.find(pattern);
    if (pos == std::string::npos)
        return std::string::npos;
    std::size_t start = pos + pattern.size();
    while (start < line.size() && line[start] == ' ')
        ++start;
    return start;
}

// {
//   責務: [read_uint_field: 1行の中の10進整数の値を取り出す]
//   処理: [キーの後ろの連続する数字を読み、整数へ変換する]
//   引数: [line: JSONの1行 key: キー名 out: 取り出した値]
//   戻り値: [取り出せたらtrue、無ければfalse]
// }
bool read_uint_field(const std::string& line, const std::string& key, std::uint64_t& out) {
    const std::size_t start = find_value_start(line, key);
    if (start == std::string::npos)
        return false;
    std::size_t end = start;
    while (end < line.size() && line[end] >= '0' && line[end] <= '9')
        ++end;
    if (end == start)
        return false;
    out = std::strtoull(line.substr(start, end - start).c_str(), nullptr, 10);
    return true;
}

// {
//   責務: [read_string_field: 1行の中の文字列の値を取り出す]
//   処理: [キーの後ろの二重引用符で囲まれた中身を読む]
//   引数: [line: JSONの1行 key: キー名 out: 取り出した文字列]
//   戻り値: [取り出せたらtrue、無ければfalse]
// }
bool read_string_field(const std::string& line, const std::string& key, std::string& out) {
    const std::size_t start = find_value_start(line, key);
    if (start == std::string::npos || start >= line.size() || line[start] != '"')
        return false;
    const std::size_t end = line.find('"', start + 1);
    if (end == std::string::npos)
        return false;
    out = line.substr(start + 1, end - start - 1);
    return true;
}

// {
//   責務: [parse_hex_text: 0x付きの16進文字列を64bit整数へ変換する]
//   処理: [先頭が0xで、残りがすべて16進数字の場合だけ値を設定する]
//   引数: [text: 0x付きの16進文字列 out: 変換結果]
//   戻り値: [変換できたらtrue、形式が違えばfalse]
// }
bool parse_hex_text(const std::string& text, std::uint64_t& out) {
    if (text.size() <= 2 || text.compare(0, 2, "0x") != 0)
        return false;
    for (std::size_t i = 2; i < text.size(); ++i) {
        const char c = text[i];
        const bool hex_digit = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!hex_digit)
            return false;
    }
    out = std::strtoull(text.c_str(), nullptr, 16);
    return true;
}

// {
//   責務: [read_hex_string_field: 1行の中の16進文字列の配列を取り出す]
//   処理: [キーの後ろの角括弧内を読み、各要素を16進として変換する]
//   引数: [line: JSONの1行 key: キー名 out: 取り出した値の列]
//   戻り値: [取り出せたらtrue、形式が違えばfalse]
// }
bool read_hex_string_field(const std::string& line, const std::string& key, std::vector<std::uint64_t>& out) {
    const std::size_t start = find_value_start(line, key);
    if (start == std::string::npos || start >= line.size() || line[start] != '[')
        return false;
    const std::size_t close = line.find(']', start);
    if (close == std::string::npos)
        return false;
    std::size_t pos = start + 1;
    while (true) {
        const std::size_t open_quote = line.find('"', pos);
        if (open_quote == std::string::npos || open_quote >= close)
            break;
        const std::size_t close_quote = line.find('"', open_quote + 1);
        if (close_quote == std::string::npos || close_quote > close)
            return false;
        std::uint64_t value = 0;
        if (!parse_hex_text(line.substr(open_quote + 1, close_quote - open_quote - 1), value))
            return false;
        out.push_back(value);
        pos = close_quote + 1;
    }
    return true;
}

// {
//   責務: [golden_fixture_candidates: ゴールデンJSONを探す候補パスを並べる]
//   処理: [テストソースの位置から見た tests/fixtures を先頭にし、作業ディレクトリ基準の候補を続ける]
//   引数: [なし]
//   戻り値: [探す順に並んだパスの一覧]
// }
std::vector<std::filesystem::path> golden_fixture_candidates() {
    const std::filesystem::path relative = std::filesystem::path("tests") / "fixtures" / "random_stream_golden.json";
    std::vector<std::filesystem::path> candidates;
    candidates.push_back(std::filesystem::path(__FILE__).parent_path() / ".." / relative);
    candidates.push_back(relative);
    candidates.push_back(std::filesystem::path("..") / relative);
    return candidates;
}

// {
//   責務: [parse_golden_line: ゴールデンJSONの1項目の行を期待値へ変換する]
//   処理: [root_seed・purpose・item_index・item_seed・drawsを順に読み、すべて揃えば結果を設定する]
//   引数: [line: 項目を1行で書いた文字列 entry: 変換結果の期待値]
//   戻り値: [全項目を読めたらtrue、欠けや形式違いがあればfalse]
// }
bool parse_golden_line(const std::string& line, GoldenEntry& entry) {
    std::string purpose_name;
    std::string item_seed_text;
    if (!read_uint_field(line, "root_seed", entry.root_seed))
        return false;
    if (!read_string_field(line, "purpose", purpose_name))
        return false;
    if (!parse_purpose(purpose_name, entry.purpose))
        return false;
    if (!read_uint_field(line, "item_index", entry.item_index))
        return false;
    if (!read_string_field(line, "item_seed", item_seed_text))
        return false;
    if (!parse_hex_text(item_seed_text, entry.item_seed))
        return false;
    return read_hex_string_field(line, "draws", entry.draws);
}

// {
//   責務: [test_golden_fixture: 導出結果がゴールデンJSONの値と全て一致することを確認する]
//   処理: [JSONを1行ずつ読み、版番号・件数・項目seed・draw値を現在の導出結果と比べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [JSONを読み込み、check経由で失敗件数を更新する]
// }
void test_golden_fixture() {
    std::ifstream input;
    for (const std::filesystem::path& candidate : golden_fixture_candidates()) {
        input.open(candidate);
        if (input)
            break;
        input.clear();
    }
    check(static_cast<bool>(input), "golden fixture can be opened");
    if (!input)
        return;

    bool version_seen = false;
    std::size_t entry_count = 0;
    std::string line;
    while (std::getline(input, line)) {
        std::uint64_t version = 0;
        if (read_uint_field(line, "version", version)) {
            version_seen = true;
            check(version == kRandomStreamVersion, "golden version matches kRandomStreamVersion");
            continue;
        }
        if (line.find("\"root_seed\"") == std::string::npos)
            continue;

        ++entry_count;
        GoldenEntry entry;
        if (!parse_golden_line(line, entry)) {
            check(false, "golden entry parses");
            continue;
        }
        const std::uint64_t item_seed = derive_item_seed(entry.root_seed, entry.purpose, entry.item_index);
        check(item_seed == entry.item_seed, "golden item seed matches");
        check(entry.draws.size() == 4, "golden entry has 4 draws");
        for (std::size_t draw = 0; draw < entry.draws.size(); ++draw) {
            check(derive_raw_value(item_seed, static_cast<std::uint64_t>(draw)) == entry.draws[draw],
                  "golden draw value matches");
        }
    }
    check(version_seen, "golden fixture has version");
    check(entry_count == kGoldenEntryCount, "golden fixture has all entries");
}

} // namespace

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
    test_golden_fixture();
    return g_failures == 0 ? 0 : 1;
}
