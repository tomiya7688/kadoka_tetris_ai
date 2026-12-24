#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "JsonlAction": "JSONL API が受け付ける意味的な操作の種類を表す列挙型" },
  "処理": ["移動・回転・落下・ホールドの7種類を区別する"],
  "補足": ["文字列との対応は jsonl_action_name と parse_jsonl_action で行う"]
}
*/
enum class JsonlAction {
    MoveLeft,
    MoveRight,
    RotateCw,
    RotateCcw,
    SoftDrop,
    HardDrop,
    Hold,
};

/*
{
  "責務": { "JsonlRequest": "JSONL API の1行要求を解析した結果の値" },
  "フィールド": {
    "player": "操作対象のプレイヤー番号（0以上 INT_MAX 以下の整数）",
    "action": "要求された操作の種類"
  },
  "補足": ["値型であり、生成は parse_jsonl_request だけが行う想定"]
}
*/
struct JsonlRequest {
    int player = 0;
    JsonlAction action = JsonlAction::MoveLeft;
};

/*
{
  "責務": { "JsonlParseResult": "1行要求の解析結果（成功または拒否理由）を保持する結果型" },
  "フィールド": {
    "ok": "解析に成功したら true",
    "request": "ok が true のときの解析済み要求（false のときは既定値）",
    "error": "ok が false のときの拒否理由（旧版 Python 実装と同じ文言）。成功時は空"
  },
  "処理": ["例外を外へ出さずに成否と理由を一緒に返す"],
  "補足": ["旧版の文言は src/tetris/adapters/jsonl.py と src/tetris/application/input_action.py に由来する"]
}
*/
struct JsonlParseResult {
    bool ok = false;
    JsonlRequest request{};
    std::string error;
};

/*
{
  "責務": { "jsonl_action_name": "操作の種類を API で使う文字列に変換する" },
  "処理": ["種類ごとの固定文字列を返す"],
  "引数": { "action": "変換する操作の種類" },
  "戻り値": { "name": "move_left・move_right・rotate_cw・rotate_ccw・soft_drop・hard_drop・hold のいずれか" },
  "補足": ["戻り値は静的な文字列を指す"]
}
*/
std::string_view jsonl_action_name(JsonlAction action);

/*
{
  "責務": { "parse_jsonl_action": "API の action 文字列を操作の種類に変換する" },
  "処理": ["7種類の文字列と完全一致するかを調べる", "一致しなければ無効とする"],
  "引数": { "name": "action の文字列" },
  "戻り値": { "action": "一致した操作の種類。無効な文字列なら std::nullopt" },
  "補足": ["完全一致で比べる。大文字小文字と前後の空白は区別し、違えば拒否する"]
}
*/
std::optional<JsonlAction> parse_jsonl_action(std::string_view name);

/*
{
  "責務": { "parse_jsonl_request": "JSONL の1行を解析し、要求または拒否理由を返す" },
  "処理": [
    "空白だけの行を拒否する",
    "json_min の parse_json で JSON を解釈し、失敗は拒否理由に写す",
    "トップレベルがオブジェクトか確認する",
    "未知のフィールドと欠落したフィールドを拒否する（未知を先に判定する）",
    "player が 0 以上 INT_MAX 以下の整数か確認する",
    "action が7種類のいずれかか確認する"
  ],
  "引数": { "line": "改行を除いた1行の UTF-8 テキスト" },
  "戻り値": { "result": "ok が true なら request が有効、false なら error に拒否理由" },
  "エラー": { "拒否理由": "例外は外へ出さず、error に文言を入れて返す" },
  "副作用": { "なし": "引数以外の状態を変更しない" }
}
*/
JsonlParseResult parse_jsonl_request(std::string_view line);

/*
{
  "責務": { "jsonl_success_response": "成功時の応答 JSON 行を作る" },
  "処理": ["固定の成功応答 {\"ok\":true,\"queued\":true} を返す"],
  "引数": {},
  "戻り値": { "response": "改行を含まない応答 JSON 文字列" }
}
*/
std::string jsonl_success_response();

/*
{
  "責務": { "jsonl_error_response": "失敗時の応答 JSON 行を作る" },
  "処理": ["拒否理由を JSON 文字列として正しくエスケープする", "{\"ok\":false,\"error\":...} の形に組み立てる"],
  "引数": { "error": "拒否理由の文言（任意のUTF-8テキスト）" },
  "戻り値": { "response": "改行を含まない応答 JSON 文字列" },
  "補足": ["引用符・バックスラッシュ・制御文字は \\uXXXX 形式などでエスケープする"]
}
*/
std::string jsonl_error_response(std::string_view error);

}  // namespace kadoka::tetris::runtime
