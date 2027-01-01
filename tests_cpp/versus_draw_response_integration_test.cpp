#include "kadoka/tetris/runtime/versus_autoplay.hpp"
#include "kadoka/tetris/runtime/versus_response.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

using namespace kadoka::tetris;
using namespace kadoka::tetris::runtime;

namespace {

/*
{
  "責務": { "check": "条件が偽なら失敗として数え、標準エラーへ場所を出す" },
  "処理": ["条件を評価し、偽なら失敗数を1増やして表示する"],
  "引数": {
    "condition": "確認する条件",
    "label": "失敗時に表示する名前",
    "failures": "失敗数の集計先"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やし、標準エラーへ出力する" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["assert と違い NDEBUG の影響を受けない"]
}
*/
void check(bool condition, const char* label, int& failures) {
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "失敗: %s\n", label);
    }
}

/*
{
  "責務": { "to_match_result": "run_versus_autoplay の結果（勝者の有無）を、応答生成用の MatchResult に写す" },
  "処理": [
    "勝者があれば winner の状態と勝者番号を持つ MatchResult を作る",
    "勝者が無ければ draw の状態の MatchResult を作る（上限到達時の引き分け）"
  ],
  "引数": { "autoplay": "対戦1局の結果" },
  "戻り値": { "result": "versus_response_to_json に渡せる対戦結果" },
  "副作用": { "なし": "引数を変更せず、新しい値を返す" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["run_versus_autoplay は勝者が無い時を引き分けとして扱うため、その規則に合わせる"]
}
*/
VersusSession::MatchResult to_match_result(const VersusAutoplayResult& autoplay) {
    if (autoplay.winner.has_value()) {
        return VersusSession::MatchResult{VersusSession::MatchStatus::winner, autoplay.winner};
    }
    return VersusSession::MatchResult{VersusSession::MatchStatus::draw, std::nullopt};
}

/*
{
  "責務": { "test_draw_at_tick_limit": "上限 1 tick の対戦が DRAW になり、応答の versus で draw が true になることを確認する" },
  "処理": [
    "max_ticks を 1 にして run_versus_autoplay で対戦させ、勝者が無いことを確認する",
    "経過 tick が上限以下であることを確認する",
    "結果を応答 JSON に変換し、winner が null で draw が true の1行になることを確認する"
  ],
  "引数": { "failures": "失敗数の集計先" },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やす" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["seed 3・Easy・上限ピース 200 は、上限 1 tick で必ず引き分けになる組み合わせとして使う"]
}
*/
void test_draw_at_tick_limit(int& failures) {
    const VersusAutoplayResult autoplay = run_versus_autoplay(3, CpuStrength::Easy, 200, 1);
    check(!autoplay.winner.has_value(), "上限1 tick は引き分け（勝者なし）", failures);
    check(autoplay.ticks_used <= 1, "上限1 tick の経過 tick は上限以下", failures);

    const std::string json = versus_response_to_json(to_match_result(autoplay), autoplay.ticks_used);
    check(json == "{\"ok\":true,\"versus\":{\"winner\":null,\"draw\":true,\"ticks_used\":" +
                      std::to_string(autoplay.ticks_used) + "}}",
          "上限1 tick の応答は winner null と draw true", failures);
    check(json.find('\n') == std::string::npos, "上限1 tick の応答は改行を含まない", failures);
}

/*
{
  "責務": { "test_winner_without_limit": "上限無しの対戦は勝者が決まり、応答の versus で winner と draw false が入ることを確認する" },
  "処理": [
    "tick 上限を指定せず（既定の無制限）、seed 8・Easy・上限ピース 200 で対戦させる",
    "勝者が決まっていることを確認する",
    "結果を応答 JSON に変換し、勝者番号が入り draw が false の1行になることを確認する"
  ],
  "引数": { "failures": "失敗数の集計先" },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やす" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["seed 8 は上限ピース 200 以内で片方が敗北する。勝者番号は 0 か 1 のどちらか"]
}
*/
void test_winner_without_limit(int& failures) {
    const VersusAutoplayResult autoplay = run_versus_autoplay(8, CpuStrength::Easy, 200);
    check(autoplay.winner.has_value(), "上限無しは勝者が決まる", failures);
    if (!autoplay.winner.has_value()) {
        return;
    }
    check(*autoplay.winner == 0 || *autoplay.winner == 1, "勝者番号は0か1", failures);

    const std::string json = versus_response_to_json(to_match_result(autoplay), autoplay.ticks_used);
    const std::string expected = "{\"ok\":true,\"versus\":{\"winner\":" + std::to_string(*autoplay.winner) +
                                 ",\"draw\":false,\"ticks_used\":" + std::to_string(autoplay.ticks_used) + "}}";
    check(json == expected, "勝者の応答は winner 付きで draw が false", failures);
    check(json.find('\n') == std::string::npos, "勝者の応答は改行を含まない", failures);
}

} // namespace

int main() {
    int failures = 0;
    test_draw_at_tick_limit(failures);
    test_winner_without_limit(failures);

    if (failures == 0) {
        std::printf("versus_draw_response integration tests passed\n");
        return 0;
    }
    std::fprintf(stderr, "versus_draw_response integration tests failed: %d\n", failures);
    return 1;
}
