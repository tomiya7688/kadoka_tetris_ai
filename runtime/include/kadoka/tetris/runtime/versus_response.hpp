#pragma once

#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <string>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "versus_response_to_json": "対戦1局の結果を、JSONL API の応答用の1行の平らな JSON（ok・winner・draw）に組み立てる純関数" },
  "処理": [
    "勝者が 0 か 1 なら、その番号を winner に入れ、draw を false にする",
    "引き分けなら winner を null、draw を true にする",
    "未決定なら winner を null、draw を false にする",
    "ok を true とし、ok・winner・draw の順に1行のオブジェクトを組み立てる",
    "末尾に改行は付けない"
  ],
  "引数": {
    "result": "core の対戦結果。勝者番号が 0 か 1 以外の時は例外にする"
  },
  "戻り値": { "json": "{\"ok\":true,\"winner\":0,\"draw\":false} 形式の1行の文字列（改行を含まない）。引き分けは winner が null、draw が true" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "std::invalid_argument": "status が winner で、勝者番号が無い、または 0 か 1 以外の時（versus_result_to_json と同じ条件）" },
  "補足": [
    "ticks_used は応答に含めない。ticks_used はベンチマークの JSON（app/benchmark/main_benchmark.cpp）にだけ残す",
    "JSONL API 仕様の「対戦結果」節の形と一致させる"
  ]
}
*/
[[nodiscard]] std::string versus_response_to_json(const VersusSession::MatchResult& result);

} // namespace kadoka::tetris::runtime
