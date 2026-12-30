#include "versus_frame.hpp"
#include "../view/cpu_autoplay.hpp"

namespace kadoka::tetris::sdl {

void advance_human_frame(bool paused, VersusSession& session, std::vector<runtime::SemanticAction>& actions,
                         std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                         std::array<std::optional<std::uint64_t>, 2>& plan, CpuStrength strength) {
    if (!paused) {
        view::advance_human_versus_frame(session, actions, queue, plan, strength);
    }
    actions.clear();
}

} // namespace kadoka::tetris::sdl
