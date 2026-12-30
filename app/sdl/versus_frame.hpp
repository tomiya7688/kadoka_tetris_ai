#pragma once

#include "cpu_autoplay.hpp"

namespace kadoka::tetris::sdl {

// Advance a human-versus-CPU frame only when running; consume this frame's actions.
void advance_human_frame(bool paused, VersusSession& session, std::vector<runtime::SemanticAction>& actions,
                         std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                         std::array<std::optional<std::uint64_t>, 2>& plan, CpuStrength strength);

} // namespace kadoka::tetris::sdl
