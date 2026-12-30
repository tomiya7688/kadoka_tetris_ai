#pragma once

#include <cstdint>
#include "kadoka/tetris/runtime/input_config.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kadoka::tetris::sdl {

// Return the normalized SDL key name used by the input configuration.
std::string key_name(std::int32_t key);

// Toggle pause on P and report whether this key can be sent to the game.
bool accepts_game_key(std::string_view name, bool& paused);

// Queue a configured human action for the next versus frame.
void append_human_action(std::string_view name, const std::optional<runtime::PlayerKeyConfig>& keys,
                         std::vector<runtime::SemanticAction>& actions);

} // namespace kadoka::tetris::sdl
