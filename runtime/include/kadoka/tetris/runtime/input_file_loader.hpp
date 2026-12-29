#pragma once

#include "kadoka/tetris/runtime/input_bindings.hpp"
#include "kadoka/tetris/runtime/input_config.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "InputFileStatus": "input.json の読込結果の種類（割当・ファイル無し・失敗）を区別する" },
  "値": {
    "kLoaded": "input.json を読めて検証に通った",
    "kMissing": "input.json が存在しない（既定の割当を使う）",
    "kFailed": "input.json があるが読めない、または検証に失敗した（理由を reason に持つ）"
  },
  "補足": ["SDL などの表示側は、kFailed の時だけ reason を標準エラーへ出す"]
}
*/
enum class InputFileStatus { kLoaded, kMissing, kFailed };

/*
{
  "責務": { "InputFileLoadResult": "input.json の読込結果を、状態・割当・理由の組として保持する" },
  "フィールド": {
    "status": "読込結果の種類",
    "keys": "kLoaded の時だけ入る player 0 のキー割当。それ以外は空",
    "reason": "kFailed の時の理由の1行文字列（パスや例外の内容を含む）。それ以外は空"
  },
  "補足": ["標準エラーへの出力は行わない（呼び出し側が出す）"]
}
*/
struct InputFileLoadResult {
    InputFileStatus status{InputFileStatus::kMissing};
    std::optional<PlayerKeyConfig> keys;
    std::string reason;
};

/*
{
  "責務": { "load_player0_key_config": "設定ディレクトリの input.json を読んで検証し、player 0 のキー割当を返す" },
  "処理": [
    "config_dir が空なら kFailed を返す",
    "'<config_dir>/input.json' のパスを組み立てる",
    "存在を確認し、無ければ kMissing を返す（存在の確認に失敗した場合も kFailed）",
    "通常ファイルでなければ（ディレクトリを含む）kFailed を返す",
    "ファイルの全体を読み、parse_input_config で検証する",
    "検証に通ったら player 0 の割当を keys に入れて kLoaded を返す",
    "検証や読込で例外が出たら、その内容を reason に入れて kFailed を返す"
  ],
  "引数": {
    "config_dir": "設定ディレクトリのパス（resolve_data_root と config_dir で求めたもの）"
  },
  "戻り値": { "result": "読込結果。kLoaded・kMissing・kFailed のいずれか" },
  "副作用": { "ファイル": "読むだけで、作成も書換えもしない" },
  "補足": [
    "SDL に依存しない。標準エラーへの出力は呼び出し側が行う",
    "input.json が無い場合は従来どおり既定の割当で動く"
  ]
}
*/
InputFileLoadResult load_player0_key_config(std::string_view config_dir);

/*
{
  "責務": { "action_for_config_key": "読み込んだ player 0 のキー割当から、キー名に対応する意味操作を引く" },
  "処理": [
    "キー名と割当のキー名を前後の空白除去と小文字化で正規化し、キー名が空なら空を返す",
    "添字0から6の操作を順に、割当のキー名と正規化後の値が一致するか調べる",
    "一致した最初の操作を返す"
  ],
  "引数": {
    "keys": "player 0 の7操作のキー割当",
    "key_name": "SDL から得たキー名（大文字小文字と前後の空白は無視する）"
  },
  "戻り値": { "action": "割り当てられた意味操作。割り当てが無ければ空" },
  "補足": ["割当のキー名は parse_input_config が空でないことを確認済みである"]
}
*/
std::optional<SemanticAction> action_for_config_key(const PlayerKeyConfig& keys, std::string_view key_name);

} // namespace kadoka::tetris::runtime
