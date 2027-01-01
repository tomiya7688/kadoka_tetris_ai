#pragma once

#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "json_escape_string": "JSON の文字列リテラルに入れられるよう、引用符・バックスラッシュ・制御文字だけをエスケープする" },
  "処理": [
    "引用符とバックスラッシュを、前に \\ を付けて表す",
    "改行・復帰・タブは \\n・\\r・\\t で表し、その他の 0x20 未満の制御文字は \\u00XX で表す",
    "それ以外の文字（UTF-8 のマルチバイトを含む）はそのまま残す",
    "前後の引用符は付けない"
  ],
  "引数": { "text": "エスケープする元の文字列（UTF-8 を想定する）" },
  "戻り値": { "escaped": "エスケープ後の文字列。引用符は含まない" },
  "副作用": { "なし": "引数を変更せず、新しい文字列を返す" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["JSON の文字列規則に必要な最小限だけを扱う。UTF-8 の妥当性検査は行わない"]
}
*/
[[nodiscard]] std::string json_escape_string(std::string_view text);

/*
{
  "責務": { "versus_result_to_json": "対戦1局の結果（勝者または引き分け）と経過 tick 数を、TCP 応答用の1行 JSON に変換する純関数" },
  "処理": [
    "status が winner なら、winner に勝者番号（0 または 1）を入れ、draw を false にする",
    "status が draw なら、winner を null にし、draw を true にする",
    "status が undecided なら、winner を null にし、draw を false にする",
    "ticks_used を整数として加え、改行を含まない1行の JSON オブジェクトを組み立てる"
  ],
  "引数": {
    "result": "core の対戦結果。勝者番号は status が winner の時だけ参照する",
    "ticks_used": "実際に進んだ経過 tick 数"
  },
  "戻り値": { "json": "{\"winner\":0,\"draw\":false,\"ticks_used\":N} 形式の1行の文字列（改行を含まない）" },
  "副作用": { "なし": "引数を変更せず、新しい文字列を返す" },
  "エラー": { "std::invalid_argument": "status が winner で、勝者番号が 0 か 1 以外の時" },
  "補足": [
    "キーの並びは winner・draw・ticks_used の順に固定する",
    "undecided は決着していない状態のため、draw を true にせず winner も null とする"
  ]
}
*/
[[nodiscard]] std::string versus_result_to_json(const VersusSession::MatchResult& result, std::uint64_t ticks_used);

} // namespace kadoka::tetris::runtime
