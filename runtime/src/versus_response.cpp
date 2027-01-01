#include "kadoka/tetris/runtime/versus_response.hpp"

#include "kadoka/tetris/runtime/versus_result_json.hpp"

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "versus_response_to_json": "対戦1局の結果を、TCP 応答用の1行 JSON（ok・versus を持つ）に組み立てる純関数" },
  "処理": [
    "versus_result_to_json で対戦結果の JSON を作り、不正な勝者番号はそのまま例外として送出する",
    "ok を true とし、versus に対戦結果の JSON を入れて1行のオブジェクトにする"
  ],
  "引数": {
    "result": "core の対戦結果",
    "ticks_used": "実際に進んだ経過 tick 数"
  },
  "戻り値": { "json": "1行の JSON 文字列（改行を含まない）" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "std::invalid_argument": "versus_result_to_json と同じ条件の時" }
}
*/
std::string versus_response_to_json(const VersusSession::MatchResult& result, std::uint64_t ticks_used) {
    // 対戦結果の中身は既存の変換に任せ、応答では ok と versus で包む
    const std::string versus_json = versus_result_to_json(result, ticks_used);
    return "{\"ok\":true,\"versus\":" + versus_json + "}";
}

} // namespace kadoka::tetris::runtime
