#include "key_input.hpp"
#include "kadoka/tetris/runtime/input_bindings.hpp"
#include "kadoka/tetris/runtime/input_file_loader.hpp"

#include <SDL.h>
#include <cctype>

namespace kadoka::tetris::sdl {

bool is_initial_keydown(const SDL_Event& event) {
    return event.type == SDL_KEYDOWN && event.key.repeat == 0;
}

std::string key_name(std::int32_t key) {
    std::string name = SDL_GetKeyName(key);
    for (char& character : name) {
        character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    }
    return name;
}

bool accepts_game_key(std::string_view name, bool& paused) {
    if (name == "p") {
        paused = !paused;
        return false;
    }
    return !paused;
}

void append_human_action(std::string_view name, const std::optional<runtime::PlayerKeyConfig>& keys,
                         std::vector<runtime::SemanticAction>& actions) {
    const auto action = keys ? runtime::action_for_config_key(*keys, name) : runtime::action_for_key(0, name);
    if (action)
        actions.push_back(*action);
}

} // namespace kadoka::tetris::sdl
