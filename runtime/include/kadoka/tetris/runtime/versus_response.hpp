#pragma once

#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <string>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "versus_response_to_json": "対戦1局の結果を、TCP 応答用の1行 JSON（ok・versus を持つ）に組み立てる純関数" },
  "処理": [
    "versus_result_to_json で対戦結果の JSON（winner・draw・ticks_used）を作る",
    "ok を true、versus に対戦結果の JSON をそのまま入れた1行のオブジェクトを組み立てる",
    "末尾に改行は付けない"
  ],
  "引数": {
    "result": "core の対戦結果。勝者番号の検証は versus_result_to_json に任せる",
    "ticks_used": "実際に進んだ経過 tick 数"
  },
  "戻り値": { "json": "{\"ok\":true,\"versus\":{\"winner\":0,\"draw\":false,\"ticks_used\":N}} 形式の1行の文字列（改行を含まない）" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "std::invalid_argument": "versus_result_to_json と同じ条件（status が winner で勝者番号が 0 か 1 以外の時）" },
  "補足": [
    "引き分けは versus 内の draw が true になる。勝者が 0 か 1 の時は winner に番号が入る",
    "内側の JSON の形式は versus_result_json.hpp の規則に従う"
  ]
}
*/
[[nodiscard]] std::string versus_response_to_json(const VersusSession::MatchResult& result, std::uint64_t ticks_used);

} // namespace kadoka::tetris::runtime
