#pragma once

#include "kadoka/tetris/runtime/input_bindings.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

// 入力設定の schema version。旧 Python の INPUT_CONFIG_VERSION と同じ値（1のみ受け付ける）。
inline constexpr int kInputConfigVersion = 1;

// 1プレイヤーが持つ意味操作の数（旧 Python の SEMANTIC_ACTIONS と同じ7種）。
inline constexpr std::size_t kSemanticActionCount = 7;

/*
{
  "責務": { "PlayerKeyConfig": "1プレイヤー分の7操作のキー名を保持する" },
  "フィールド": {
    "key_names": "SemanticActionの値を添字とするキー名（7件）。並びは semantic_action_name の操作順と同じ"
  },
  "補足": ["キー名は検査せず文字列のまま保持する。空の値は parse_input_config が拒否する"]
}
*/
struct PlayerKeyConfig {
    std::array<std::string, kSemanticActionCount> key_names{};

    bool operator==(const PlayerKeyConfig& other) const = default;
};

/*
{
  "責務": { "InputConfig": "入力設定ファイル（input.json）の内容を、検証済みの値として保持する" },
  "フィールド": {
    "version": "設定の schema version（既定は kInputConfigVersion）",
    "players": "player 0 と 1 のキー割当。添字がプレイヤー番号に対応する"
  },
  "補足": ["既定値は default_input_config() で得る"]
}
*/
struct InputConfig {
    int version{kInputConfigVersion};
    std::array<PlayerKeyConfig, kInputPlayerCount> players{};

    bool operator==(const InputConfig& other) const = default;
};

/*
{
  "責務": { "default_input_config": "既定のキー割当を持つ InputConfig を返す" },
  "処理": [
    "versionを kInputConfigVersion にする",
    "default_key_bindings() の各割当を、対応するプレイヤーと操作の位置へ写す"
  ],
  "引数": {},
  "戻り値": { "config": "version 1 と既定の14件のキー割当を持つ設定" },
  "補足": ["既定表は default_key_bindings() と一致し、ここで別の表を持たない"]
}
*/
InputConfig default_input_config();

/*
{
  "責務": { "parse_input_config": "input.json の JSON 文字列を検証し、InputConfig に変換する" },
  "処理": [
    "parse_json で JSON として読む",
    "ルートがオブジェクトで、未知のキーが無いことを確認する",
    "version が整数で1であることを確認する",
    "players が player 0 と 1 だけを持つオブジェクトであることを確認する",
    "各 player が7操作ちょうどのキー名（空でない文字列）を持つことを確認する"
  ],
  "引数": { "json_text": "UTF-8 の input.json の内容" },
  "戻り値": { "config": "検証済みの設定" },
  "エラー": {
    "std::invalid_argument": "JSONが不正、未知・欠落のキー、versionが1以外、players や操作名の過不足、キー名が空または文字列でない"
  },
  "補足": ["重複キーは parse_json が拒否する"]
}
*/
InputConfig parse_input_config(std::string_view json_text);

/*
{
  "責務": { "serialize_input_config": "InputConfig を既定と同じ並び順・インデント2のJSON文字列に変換する" },
  "処理": [
    "versionとキー名が parse_input_config の検証を満たすことを確認する",
    "ルート、version、players、player 0・1 の順に書く",
    "操作は SemanticAction の順（move_left から hold まで）に書く",
    "キー名は JSON の文字列として必要な文字をエスケープする"
  ],
  "引数": { "config": "書き出す設定" },
  "戻り値": { "text": "末尾改行付きの input.json の内容" },
  "エラー": { "std::invalid_argument": "versionが1でない、またはキー名が空" },
  "補足": ["出力は parse_input_config で同じ設定に戻せる"]
}
*/
std::string serialize_input_config(const InputConfig& config);

} // namespace kadoka::tetris::runtime
