#pragma once

#include "kadoka/tetris/runtime/headless_runtime.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kadoka::tetris::runtime {

// 入力を受け付けるプレイヤー番号の上限（0 と 1 のみ許可する）。
inline constexpr std::size_t kInputPlayerCount = 2;

/*
{
  "責務": { "ActionKeyBinding": "1プレイヤーの1つの意味操作に割り当てられたキー名を保持する" },
  "フィールド": {
    "player": "操作するプレイヤー番号（0 または 1）",
    "action": "割り当てる意味操作",
    "key_name": "物理キーの名前。検査せず、旧 Python と同じく文字列のまま保持する"
  },
  "補足": [
    "旧 Python の KeyboardBindings の既定表と同じ構造で、件数は既定表で14件（2プレイヤー×7操作）"
  ]
}
*/
struct ActionKeyBinding {
    std::size_t player{};
    SemanticAction action{};
    std::string key_name;
};

// SemanticActionから操作名への変換は headless_runtime.hpp の semantic_action_name を使う（同じ7種の名前）。

/*
{
  "責務": { "semantic_action_from_name": "旧 Python の操作名（snake_case）をSemanticActionに変換する" },
  "処理": [
    "7種の意味操作を順に走査する",
    "semantic_action_nameの結果がnameと一致する意味操作を返す"
  ],
  "引数": { "name": "変換する操作名。大文字小文字は区別する" },
  "戻り値": { "action": "対応する意味操作" },
  "エラー": { "std::invalid_argument": "7種のいずれにも一致しない名前が渡された" },
  "補足": [
    "旧 Python の SEMANTIC_ACTIONS と同じ判定で、前後の空白は許可しない"
  ]
}
*/
SemanticAction semantic_action_from_name(std::string_view name);

/*
{
  "責務": { "validate_player": "プレイヤー番号が入力を受け付ける範囲（0 と 1）にあるかを検査する" },
  "処理": [
    "playerがkInputPlayerCount未満かを確認する",
    "範囲外なら例外を投げる"
  ],
  "引数": { "player": "検査するプレイヤー番号" },
  "戻り値": [],
  "エラー": { "std::invalid_argument": "playerが0・1のいずれでもない" },
  "補足": [
    "旧 Python の KeyboardBindings が持つ既定の2プレイヤーに合わせた上限である"
  ]
}
*/
void validate_player(std::size_t player);

/*
{
  "責務": { "default_key_bindings": "既定のキー割当（player 0 と 1、各7操作）の表を返す" },
  "処理": [
    "内部の既定表を順に走査する",
    "各要素をActionKeyBindingに詰めて返す"
  ],
  "戻り値": { "bindings": "既定表の14件。並びはplayer順、同じplayer内は旧 Python の操作順" },
  "補足": [
    "キー名は旧 Python の DEFAULT_ACTION_KEYS と同じ値で、正当性は検査しない",
    "呼び出しごとに新しいvectorを作るため、呼び出し側で自由に変更できる"
  ]
}
*/
std::vector<ActionKeyBinding> default_key_bindings();

/*
{
  "責務": { "action_for_key": "既定のキー割当から、プレイヤーのキー名に対応する意味操作を引く" },
  "処理": [
    "playerをvalidate_playerで検査する",
    "key_nameの前後の空白を除き、小文字に変換する",
    "既定表からplayerとキー名が一致する要素を探す",
    "見つかればその操作を、見つからなければ空を返す"
  ],
  "引数": {
    "player": "キーを押したプレイヤー番号（0 または 1）",
    "key_name": "物理キーの名前（大文字小文字と前後の空白は無視する）"
  },
  "戻り値": { "action": "割り当てられた意味操作。割り当てが無い時は空" },
  "エラー": { "std::invalid_argument": "playerが0・1のいずれでもない" },
  "補足": [
    "空のキー名は割り当てが無いものとして空を返す（旧 Python は例外だが、本関数はキー名の検査をしない方針）",
    "前後の空白の除去は ASCII の空白文字のみを対象とする（旧 Python の strip と完全には一致しない）"
  ]
}
*/
std::optional<SemanticAction> action_for_key(std::size_t player, std::string_view key_name);

} // namespace kadoka::tetris::runtime
