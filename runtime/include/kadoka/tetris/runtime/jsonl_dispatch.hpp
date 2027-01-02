#pragma once

#include "kadoka/tetris/runtime/headless_runtime.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "handle_jsonl_line": "JSONL の1行要求を解析し、成功時は HeadlessRuntime へ操作を投入して応答文字列を返す" },
  "処理": [
    "parse_jsonl_request で1行を解析する",
    "先に parse_versus_result_request で対戦結果要求かを調べ、action が versus_result なら対戦1局を実行して平らな応答を返す（runtime と next_sequence を変えない）",
    "解析に失敗したら jsonl_error_response を返し、runtime と next_sequence を変えない",
    "player が runtime.player_count() 以上ならエラー応答を返し、submit を呼ばない",
    "成功なら SemanticCommand{ player, runtime.current_tick(), next_sequence, action } を submit する",
    "next_sequence を1進め、jsonl_success_response を返す"
  ],
  "引数": {
    "runtime": "操作を投入する対象の HeadlessRuntime（書き換えられる）",
    "next_sequence": "次に割り当てる sequence 番号（成功時だけ1進む）",
    "line": "改行を除いた1行の UTF-8 テキストの JSONL 要求"
  },
  "戻り値": { "response": "改行を含まない応答 JSON 文字列（成功またはエラー）" },
  "エラー": { "拒否理由": "解析失敗と範囲外の player は例外を出さず、エラー応答として返す" },
  "副作用": {
    "runtime": "成功時のみ、現在 tick の入力として1件の SemanticCommand が投入される",
    "next_sequence": "成功時のみ1進む"
  },
  "補足": ["決定性を保つため、sequence は呼び出し側が所有する next_sequence から割り当てる"]
}
*/
std::string handle_jsonl_line(HeadlessRuntime& runtime, std::uint64_t& next_sequence, std::string_view line);

} // namespace kadoka::tetris::runtime
