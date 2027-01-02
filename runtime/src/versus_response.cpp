#include "kadoka/tetris/runtime/versus_response.hpp"

#include <stdexcept>
#include <string>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "versus_response_to_json": "対戦1局の結果を、JSONL API の応答用の1行の平らな JSON（ok・winner・draw）に組み立てる純関数" },
  "処理": [
    "status が winner なら勝者番号を検証する。0 か 1 以外、または無い時は std::invalid_argument を送出する",
    "勝者が有効なら winner に番号を入れ、draw を false にする",
    "status が draw なら winner を null、draw を true にする",
    "status が undecided なら winner を null、draw を false にする",
    "ok・winner・draw の順に1行の JSON オブジェクトを組み立てる"
  ],
  "引数": {
    "result": "core の対戦結果"
  },
  "戻り値": { "json": "{\"ok\":true,\"winner\":0,\"draw\":false} 形式の1行の文字列（改行を含まない）" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "std::invalid_argument": "versus_result_to_json と同じ条件（status が winner で、勝者番号が無い、または 0 か 1 以外の時）" }
}
*/
std::string versus_response_to_json(const VersusSession::MatchResult& result) {
    std::string winner_text = "null";
    bool draw = false;

    switch (result.status) {
    case VersusSession::MatchStatus::winner:
        // 勝者番号は 0 か 1 に限る。versus_result_to_json と同じ規則で拒否する
        if (!result.winner.has_value() || (*result.winner != 0 && *result.winner != 1)) {
            throw std::invalid_argument("勝者番号は 0 か 1 のみ有効です");
        }
        winner_text = std::to_string(*result.winner);
        break;
    case VersusSession::MatchStatus::draw:
        draw = true;
        break;
    case VersusSession::MatchStatus::undecided:
        break;
    }

    // 応答は平らな形にし、ticks_used は含めない（ベンチマーク JSON にだけ残す）
    return "{\"ok\":true,\"winner\":" + winner_text
        + ",\"draw\":" + (draw ? "true" : "false") + "}";
}

} // namespace kadoka::tetris::runtime
