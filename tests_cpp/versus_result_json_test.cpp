#include "kadoka/tetris/runtime/versus_result_json.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace kadoka::tetris;
using namespace kadoka::tetris::runtime;

namespace {

// {
//   責務: [check: 条件が偽なら失敗として数え、標準エラーへ場所を出す]
//   処理: [条件を評価し、偽なら失敗数を1増やして表示する]
//   引数: [condition: 確認する条件, label: 失敗時に表示する名前, failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やし、失敗時に標準エラーへ出力する]
//   エラー: [例外を送出しない]
//   補足: [assert と違い NDEBUG の影響を受けない]
// }
void check(bool condition, const char* label, int& failures) {
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "失敗: %s\n", label);
    }
}

// {
//   責務: [expect_throws_invalid: 処理が invalid_argument を送出することを確認する]
//   処理: [引数の関数を実行し、invalid_argument なら成功として扱う]
//   引数: [action: 実行する処理, label: 失敗時に表示する名前, failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やし、失敗時に標準エラーへ出力する]
//   エラー: [例外は捕まえて判定に使い、外へ送出しない]
//   補足: [送出されない、または別の例外の時は失敗にする]
// }
template <typename Action>
void expect_throws_invalid(Action action, const char* label, int& failures) {
    try {
        action();
        check(false, label, failures);
    } catch (const std::invalid_argument&) {
        check(true, label, failures);
    } catch (...) {
        check(false, label, failures);
    }
}

// {
//   責務: [test_winner_json: 勝者0と1がそれぞれ winner として出力されることを確認する]
//   処理: [勝者0と1の結果を変換し、期待する1行の JSON と比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やす]
//   エラー: [例外を送出しない]
//   補足: [キーの並びは winner・draw・ticks_used の順]
// }
void test_winner_json(int& failures) {
    const VersusSession::MatchResult win0{VersusSession::MatchStatus::winner, 0};
    const VersusSession::MatchResult win1{VersusSession::MatchStatus::winner, 1};
    check(versus_result_to_json(win0, 120) == "{\"winner\":0,\"draw\":false,\"ticks_used\":120}", "勝者0の JSON", failures);
    check(versus_result_to_json(win1, 7) == "{\"winner\":1,\"draw\":false,\"ticks_used\":7}", "勝者1の JSON", failures);
}

// {
//   責務: [test_draw_json: 引き分けで winner が null と draw true になることを確認する]
//   処理: [DRAW の結果を変換し、期待する JSON と比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やす]
//   エラー: [例外を送出しない]
//   補足: [ticks_used の最大値も含めて確認する]
// }
void test_draw_json(int& failures) {
    const VersusSession::MatchResult draw{VersusSession::MatchStatus::draw, std::nullopt};
    check(versus_result_to_json(draw, 0) == "{\"winner\":null,\"draw\":true,\"ticks_used\":0}", "引き分けの JSON", failures);
    const std::string max_json = versus_result_to_json(draw, std::numeric_limits<std::uint64_t>::max());
    check(max_json == "{\"winner\":null,\"draw\":true,\"ticks_used\":18446744073709551615}", "ticks_used 最大値の JSON", failures);
}

// {
//   責務: [test_undecided_and_invalid: 未決定の扱いと不正な勝者番号の拒否を確認する]
//   処理: [undecided は winner null・draw false とし、勝者番号が 0 か 1 以外なら例外を期待する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やす]
//   エラー: [不正な勝者番号の例外は判定に使い、外へ送出しない]
//   補足: [勝者番号が無い winner 状態も不正として扱う]
// }
void test_undecided_and_invalid(int& failures) {
    const VersusSession::MatchResult undecided{VersusSession::MatchStatus::undecided, std::nullopt};
    check(versus_result_to_json(undecided, 5) == "{\"winner\":null,\"draw\":false,\"ticks_used\":5}", "未決定の JSON", failures);
    expect_throws_invalid([] { (void)versus_result_to_json(VersusSession::MatchResult{VersusSession::MatchStatus::winner, 2}, 1); }, "勝者番号2は拒否", failures);
    expect_throws_invalid([] { (void)versus_result_to_json(VersusSession::MatchResult{VersusSession::MatchStatus::winner, -1}, 1); }, "勝者番号-1は拒否", failures);
    expect_throws_invalid([] { (void)versus_result_to_json(VersusSession::MatchResult{VersusSession::MatchStatus::winner, std::nullopt}, 1); }, "勝者番号なしは拒否", failures);
}

// {
//   責務: [test_escape: 文字列エスケープが最小限の規則どおりに動くことを確認する]
//   処理: [引用符・バックスラッシュ・制御文字・通常文字・UTF-8 を変換して期待値と比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やす]
//   エラー: [例外を送出しない]
//   補足: [UTF-8 のマルチバイトはそのまま残る]
// }
void test_escape(int& failures) {
    check(json_escape_string("abc") == "abc", "通常文字はそのまま", failures);
    check(json_escape_string("a\"b") == "a\\\"b", "引用符のエスケープ", failures);
    check(json_escape_string("a\\b") == "a\\\\b", "バックスラッシュのエスケープ", failures);
    check(json_escape_string("a\nb\rc\td") == "a\\nb\\rc\\td", "改行・復帰・タブのエスケープ", failures);
    check(json_escape_string(std::string_view("\x01", 1)) == "\\u0001", "制御文字の \\u 表記", failures);
    check(json_escape_string("対戦") == "対戦", "UTF-8 はそのまま", failures);
    check(json_escape_string("") == "", "空文字列", failures);
}

} // namespace

int main() {
    int failures = 0;
    test_winner_json(failures);
    test_draw_json(failures);
    test_undecided_and_invalid(failures);
    test_escape(failures);

    if (failures == 0) {
        std::printf("versus_result_json tests passed\n");
        return 0;
    }
    std::fprintf(stderr, "versus_result_json tests failed: %d\n", failures);
    return 1;
}
