#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "VersusResultRequest": "JSONL の対戦結果要求（action が versus_result）を解析した値。対戦1局の seed と上限ピース数を持つ" },
  "フィールド": {
    "seed": "対戦の乱数 seed（0以上の整数）",
    "max_pieces": "両プレイヤーの総ピース数の上限（1以上 INT_MAX 以下の整数）"
  },
  "補足": ["値型であり、生成は parse_versus_result_request だけが行う想定"]
}
*/
struct VersusResultRequest {
    std::uint64_t seed = 0;
    int max_pieces = 1;
};

/*
{
  "責務": { "VersusResultParse": "1行が対戦結果要求かどうかと、解析の成否・拒否理由を保持する結果型" },
  "フィールド": {
    "is_versus_result": "行の action が versus_result の時に true。false のときは通常の JSONL 要求として扱う",
    "ok": "対戦結果要求として解析に成功したら true",
    "request": "ok が true のときの解析済み要求（false のときは既定値）",
    "error": "ok が false のときの拒否理由。成功時は空"
  },
  "補足": ["JSON として読めない行と、action が versus_result 以外の行は is_versus_result を false にし、既存の解析に任せる"]
}
*/
struct VersusResultParse {
    bool is_versus_result = false;
    bool ok = false;
    VersusResultRequest request{};
    std::string error;
};

/*
{
  "責務": { "parse_versus_result_request": "1行の JSONL 要求を、対戦結果要求（action が versus_result）として解析する" },
  "処理": [
    "JSON として読めない行、またはオブジェクトでない行は is_versus_result を false にして返す",
    "action が文字列の versus_result でなければ is_versus_result を false にして返す",
    "seed と max_pieces 以外のフィールドがあれば拒否する。seed と max_pieces の欠落も拒否する",
    "seed は0以上の整数、max_pieces は1以上 INT_MAX 以下の整数だけを受け付ける"
  ],
  "引数": { "line": "改行を除いた1行の UTF-8 テキストの JSONL 要求" },
  "戻り値": { "parsed": "対戦結果要求かどうかと、解析の成否・拒否理由" },
  "エラー": { "拒否理由": "例外は外へ出さず、error に理由を書いて ok を false にする" },
  "副作用": { "なし": "引数だけから結果を求め、外部状態を変えない" }
}
*/
VersusResultParse parse_versus_result_request(std::string_view line);

/*
{
  "責務": { "run_versus_result_request": "対戦結果要求を1局の自動対戦に変換して実行し、平らな応答 JSON を返す" },
  "処理": [
    "固定の強さ（Easy、ベンチマーク既定と同じ）で run_versus_autoplay を呼ぶ",
    "勝者の有無を VersusSession::MatchResult に写す。勝者が無い時は引き分けとする",
    "versus_response_to_json で {\"ok\":true,\"winner\":N|null,\"draw\":bool} の1行にする"
  ],
  "引数": { "request": "解析済みの対戦結果要求" },
  "戻り値": { "response": "改行を含まない応答 JSON 文字列" },
  "副作用": { "なし": "ランタイムの状態を変えない。対戦は関数内部のゲーム状態だけで行う" },
  "エラー": { "std::invalid_argument": "run_versus_autoplay または versus_response_to_json が拒否した時に伝播する（解析済みなら通常は起きない）" },
  "補足": ["強さは要求に含まれないため固定する。強さを要求で選ぶ場合は仕様を先に更新する"]
}
*/
std::string run_versus_result_request(const VersusResultRequest& request);

} // namespace kadoka::tetris::runtime
