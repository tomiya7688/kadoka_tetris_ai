#include "kadoka/tetris/runtime/versus_response.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>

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
//   責務: [test_winner_response: 勝者0と1の応答が winner 付きの1行 JSON になることを確認する]
//   処理: [勝者0と1の結果を変換し、期待する1行の JSON と比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やす]
//   エラー: [例外を送出しない]
//   補足: [改行を含まないことも確認する]
// }
void test_winner_response(int& failures) {
    const VersusSession::MatchResult win0{VersusSession::MatchStatus::winner, 0};
    const VersusSession::MatchResult win1{VersusSession::MatchStatus::winner, 1};
    const std::string json0 = versus_response_to_json(win0, 120);
    const std::string json1 = versus_response_to_json(win1, 7);
    check(json0 == "{\"ok\":true,\"versus\":{\"winner\":0,\"draw\":false,\"ticks_used\":120}}", "勝者0の応答", failures);
    check(json1 == "{\"ok\":true,\"versus\":{\"winner\":1,\"draw\":false,\"ticks_used\":7}}", "勝者1の応答", failures);
    check(json0.find('\n') == std::string::npos, "勝者0の応答は改行を含まない", failures);
    check(json1.find('\n') == std::string::npos, "勝者1の応答は改行を含まない", failures);
}

// {
//   責務: [test_draw_response: 引き分けの応答で draw が true になることを確認する]
//   処理: [DRAW の結果を変換し、期待する JSON と比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やす]
//   エラー: [例外を送出しない]
//   補足: [ticks_used の最大値も含めて確認する]
// }
void test_draw_response(int& failures) {
    const VersusSession::MatchResult draw{VersusSession::MatchStatus::draw, std::nullopt};
    check(versus_response_to_json(draw, 0) == "{\"ok\":true,\"versus\":{\"winner\":null,\"draw\":true,\"ticks_used\":0}}", "引き分けの応答", failures);
    const std::string max_json = versus_response_to_json(draw, std::numeric_limits<std::uint64_t>::max());
    check(max_json == "{\"ok\":true,\"versus\":{\"winner\":null,\"draw\":true,\"ticks_used\":18446744073709551615}}", "ticks_used 最大値の応答", failures);
}

// {
//   責務: [test_invalid_winner_response: 不正な勝者番号が応答生成でも拒否されることを確認する]
//   処理: [勝者番号が 2・-1・無しの winner を渡し、invalid_argument を期待する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やす]
//   エラー: [例外は判定に使い、外へ送出しない]
//   補足: [検証は versus_result_to_json に委ね、ここでは伝播を確認する]
// }
void test_invalid_winner_response(int& failures) {
    expect_throws_invalid([] { (void)versus_response_to_json(VersusSession::MatchResult{VersusSession::MatchStatus::winner, 2}, 1); }, "勝者番号2は拒否", failures);
    expect_throws_invalid([] { (void)versus_response_to_json(VersusSession::MatchResult{VersusSession::MatchStatus::winner, -1}, 1); }, "勝者番号-1は拒否", failures);
    expect_throws_invalid([] { (void)versus_response_to_json(VersusSession::MatchResult{VersusSession::MatchStatus::winner, std::nullopt}, 1); }, "勝者番号なしは拒否", failures);
}

} // namespace

int main() {
    int failures = 0;
    test_winner_response(failures);
    test_draw_response(failures);
    test_invalid_winner_response(failures);

    if (failures == 0) {
        std::printf("versus_response tests passed\n");
        return 0;
    }
    std::fprintf(stderr, "versus_response tests failed: %d\n", failures);
    return 1;
}
