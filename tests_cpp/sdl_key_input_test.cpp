#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "key_input.hpp"
#include "versus_frame.hpp"
#include "cpu_autoplay.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/input_bindings.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <array>
#include <cassert>
#include <deque>
#include <optional>

namespace rt = kadoka::tetris::runtime;
namespace view = kadoka::tetris::view;

int main() {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
        return 1;
    SDL_Window* window = SDL_CreateWindow("input test", 0, 0, 640, 480, SDL_WINDOW_HIDDEN);
    if (!window) {
        SDL_Quit();
        return 1;
    }
    kadoka::tetris::VersusSession session(kadoka::tetris::GameState(7), kadoka::tetris::GameState(7), 7);
    std::array<std::deque<rt::SemanticAction>, 2> queue{};
    std::array<std::optional<std::uint64_t>, 2> plan{};
    const int x_before = session.game(0).active().x;
    SDL_Event injected{};
    injected.type = SDL_KEYDOWN;
    injected.key.state = SDL_PRESSED;
    constexpr Uint32 test_window_id = 0xffffffffu;
    injected.key.windowID = test_window_id;
    injected.key.keysym.sym = SDLK_LEFT;
    const int pushed = SDL_PushEvent(&injected);
    assert(pushed == 1);
    std::vector<rt::SemanticAction> actions;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (!kadoka::tetris::sdl::is_initial_keydown(event) || event.key.windowID != test_window_id)
            continue;
        kadoka::tetris::sdl::append_human_action(kadoka::tetris::sdl::key_name(event.key.keysym.sym), std::nullopt,
                                                 actions);
    }
    assert(actions.size() == 1 && actions[0] == rt::SemanticAction::MoveLeft);
    injected.key.repeat = 1;
    const int repeated_push = SDL_PushEvent(&injected);
    assert(repeated_push == 1);
    std::vector<rt::SemanticAction> repeated_actions;
    while (SDL_PollEvent(&event)) {
        if (!kadoka::tetris::sdl::is_initial_keydown(event) || event.key.windowID != test_window_id)
            continue;
        kadoka::tetris::sdl::append_human_action(kadoka::tetris::sdl::key_name(event.key.keysym.sym), std::nullopt,
                                                 repeated_actions);
    }
    assert(repeated_actions.empty());
    injected.key.repeat = 0;
    view::advance_human_versus_frame(session, actions, queue, plan);
    assert(session.game(0).active().x == x_before - 1);
    assert(session.game(1).pieces_locked() == 0);

    auto keys = rt::default_input_config().players[0];
    keys.key_names[static_cast<std::size_t>(rt::SemanticAction::MoveLeft)] = "a";
    actions.clear();
    injected.key.keysym.sym = SDLK_a;
    const int configured_push = SDL_PushEvent(&injected);
    assert(configured_push == 1);
    while (SDL_PollEvent(&event)) {
        if (!kadoka::tetris::sdl::is_initial_keydown(event) || event.key.windowID != test_window_id)
            continue;
        kadoka::tetris::sdl::append_human_action(kadoka::tetris::sdl::key_name(event.key.keysym.sym), keys, actions);
    }
    assert(actions.size() == 1 && actions[0] == rt::SemanticAction::MoveLeft);
    const int configured_x = session.game(0).active().x;
    view::advance_human_versus_frame(session, actions, queue, plan);
    assert(session.game(0).active().x == configured_x - 1);
    actions.clear();
    kadoka::tetris::sdl::append_human_action("left", keys, actions);
    assert(actions.empty());

    bool paused = false;
    auto inject_key = [&](SDL_Keycode key) {
        injected.key.keysym.sym = key;
        const int result = SDL_PushEvent(&injected);
        assert(result == 1);
        while (SDL_PollEvent(&event)) {
            if (!kadoka::tetris::sdl::is_initial_keydown(event) || event.key.windowID != test_window_id)
                continue;
            const auto name = kadoka::tetris::sdl::key_name(event.key.keysym.sym);
            if (kadoka::tetris::sdl::accepts_game_key(name, paused))
                kadoka::tetris::sdl::append_human_action(name, std::nullopt, actions);
        }
    };
    inject_key(SDLK_p);
    assert(paused);
    const auto frozen = session.game(0).active();
    const auto opponent_frozen = session.game(1).active();
    const auto cells_frozen = session.game(0).board().occupied_cells();
    const auto opponent_cells_frozen = session.game(1).board().occupied_cells();
    const auto queue_frozen = queue;
    const auto plan_frozen = plan;
    inject_key(SDLK_LEFT);
    assert(actions.empty());
    kadoka::tetris::sdl::advance_human_frame(paused, session, actions, queue, plan, kadoka::tetris::CpuStrength::Easy);
    assert(session.game(0).active().x == frozen.x && session.game(0).active().y == frozen.y);
    assert(session.game(0).active().kind == frozen.kind && session.game(0).active().rotation == frozen.rotation);
    assert(session.game(1).active().x == opponent_frozen.x && session.game(1).active().y == opponent_frozen.y);
    assert(session.game(1).active().kind == opponent_frozen.kind &&
           session.game(1).active().rotation == opponent_frozen.rotation);
    assert(session.game(0).board().occupied_cells() == cells_frozen);
    assert(session.game(1).board().occupied_cells() == opponent_cells_frozen);
    assert(queue == queue_frozen && plan == plan_frozen);
    inject_key(SDLK_p);
    assert(!paused);
    inject_key(SDLK_LEFT);
    kadoka::tetris::sdl::advance_human_frame(paused, session, actions, queue, plan, kadoka::tetris::CpuStrength::Easy);
    assert(session.game(0).active().x == frozen.x - 1);
    assert(actions.empty());
    SDL_DestroyWindow(window);
    SDL_Quit();
}
