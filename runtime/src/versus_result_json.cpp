#include "kadoka/tetris/runtime/versus_result_json.hpp"

#include <cstdio>
#include <stdexcept>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "json_escape_string": "JSON の文字列リテラルに入れられるよう、引用符・バックスラッシュ・制御文字だけをエスケープする" },
  "処理": [
    "1文字ずつ見て、引用符とバックスラッシュは前に \\ を付ける",
    "改行・復帰・タブは対応する短い表記にする",
    "その他の 0x20 未満の文字は \\u00XX の形にする",
    "それ以外はそのまま追加する"
  ],
  "引数": { "text": "エスケープする元の文字列" },
  "戻り値": { "escaped": "エスケープ後の文字列" },
  "副作用": { "なし": "引数を変更しない" },
  "エラー": { "なし": "例外を送出しない" }
}
*/
std::string json_escape_string(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char ch : text) {
        switch (ch) {
        case '"':
            escaped += "\\\"";
            break;
        case '\\':
            escaped += "\\\\";
            break;
        case '\n':
            escaped += "\\n";
            break;
        case '\r':
            escaped += "\\r";
            break;
        case '\t':
            escaped += "\\t";
            break;
        default:
            if (static_cast<unsigned char>(ch) < 0x20) {
                // 制御文字は \u00XX の4桁16進で表す
                char buffer[7];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x", static_cast<unsigned int>(static_cast<unsigned char>(ch)));
                escaped += buffer;
            } else {
                escaped += ch;
            }
            break;
        }
    }
    return escaped;
}

/*
{
  "責務": { "versus_result_to_json": "対戦1局の結果（勝者または引き分け）と経過 tick 数を、TCP 応答用の1行 JSON に変換する純関数" },
  "処理": [
    "status が winner なら勝者番号を検証して winner に入れ、draw は false にする",
    "status が draw なら winner を null、draw を true にする",
    "status が undecided なら winner を null、draw を false にする",
    "winner・draw・ticks_used の順に1行の JSON オブジェクトを組み立てる"
  ],
  "引数": {
    "result": "core の対戦結果",
    "ticks_used": "実際に進んだ経過 tick 数"
  },
  "戻り値": { "json": "1行の JSON 文字列" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "std::invalid_argument": "status が winner で、勝者番号が 0 か 1 以外の時" }
}
*/
std::string versus_result_to_json(const VersusSession::MatchResult& result, std::uint64_t ticks_used) {
    std::string winner_text = "null";
    bool draw = false;

    switch (result.status) {
    case VersusSession::MatchStatus::winner:
        // 勝者番号は 0 か 1 に限る。それ以外は不正な結果として拒否する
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

    return "{\"winner\":" + winner_text
        + ",\"draw\":" + (draw ? "true" : "false")
        + ",\"ticks_used\":" + std::to_string(ticks_used) + "}";
}

} // namespace kadoka::tetris::runtime
