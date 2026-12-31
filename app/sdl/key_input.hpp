#pragma once

#include <cstdint>
#include "kadoka/tetris/runtime/input_config.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

union SDL_Event;

namespace kadoka::tetris::sdl {

// {
//   "責務": ["is_initial_keydown: SDL のキー押下がリピートでないことを判定する"],
//   "引数": ["event: 判定する SDL イベント"],
//   "戻り値": ["初回のキー押下なら true"]
// }
bool is_initial_keydown(const SDL_Event& event);

// Return the normalized SDL key name used by the input configuration.
std::string key_name(std::int32_t key);

// {
//   "責務": ["accepts_game_key: P で停止状態を切り替え、ゲーム入力を受け付けるか返す"],
//   "引数": ["name: 正規化済みキー名", "paused: P の場合だけ反転する停止状態"],
//   "戻り値": ["P 以外で停止中でなければ true"],
//   "副作用": ["P の場合 paused を更新する"]
// }
bool accepts_game_key(std::string_view name, bool& paused);

// Queue a configured human action for the next versus frame.
void append_human_action(std::string_view name, const std::optional<runtime::PlayerKeyConfig>& keys,
                         std::vector<runtime::SemanticAction>& actions);

} // namespace kadoka::tetris::sdl
