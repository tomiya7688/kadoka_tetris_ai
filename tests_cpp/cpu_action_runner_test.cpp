#include "kadoka/tetris/runtime/cpu_action_runner.hpp"

#include "kadoka/tetris/cpu_search.hpp"
#include "kadoka/tetris/placement_actions.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

using namespace kadoka::tetris;
using runtime::SemanticAction;
using runtime::SemanticCommand;

namespace {

// {
//   責務: [make_decision: 指定の配置を持つCPU決定を作る]
//   引数: [placement: 置く配置候補 interval: 行動間隔のtick数]
//   戻り値: [配置を持つ決定]
// }
CpuDecision make_decision(PlacementCandidate placement, int interval) {
    CpuDecision decision{};
    decision.placement = ScoredPlacement{placement, 0.0};
    decision.action_interval_ticks = interval;
    return decision;
}

} // namespace

int main() {
    const ActivePiece from{PieceType::T, 3, 0, 0};
    const PlacementCandidate target{1, 5, 0};
    const std::vector<SemanticAction> expected_actions = placement_to_actions(from, target);
    const std::size_t count = expected_actions.size();
    assert(count >= 1);
    assert(expected_actions.back() == SemanticAction::HardDrop);

    // 間隔1と6（easy相当）で、先頭は start_tick、以降は間隔ずつ割り当てる
    for (const int interval : {1, 6}) {
        const std::uint64_t start_tick = 100;
        const std::uint64_t first_sequence = 7;
        std::uint64_t next_sequence = 0;
        const std::vector<SemanticCommand> commands = runtime::cpu_decision_to_commands(
            make_decision(target, interval), from, 2, start_tick, first_sequence, next_sequence);

        assert(commands.size() == count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto step = static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(interval);
            assert(commands[i].tick == start_tick + step);
            // sequence は first_sequence から1ずつ増える連番
            assert(commands[i].sequence == first_sequence + i);
            assert(commands[i].player == 2);
            assert(commands[i].action == expected_actions[i]);
        }
        // next_sequence は使い終わった次の値
        assert(next_sequence == first_sequence + count);
        // 先頭の操作がハードドロップで終わる（最後の要素）
        assert(commands.back().action == SemanticAction::HardDrop);
    }

    // 配置が無い（置けない）なら空の列を返し、next_sequence は変えない
    {
        CpuDecision empty{};
        empty.action_interval_ticks = 6;
        std::uint64_t next_sequence = 42;
        const std::vector<SemanticCommand> commands =
            runtime::cpu_decision_to_commands(empty, from, 0, 0, 5, next_sequence);
        assert(commands.empty());
        assert(next_sequence == 42);
    }

    // 出発点と目標が同じなら HardDrop だけの列になり、sequence は1つ進む
    {
        std::uint64_t next_sequence = 0;
        const std::vector<SemanticCommand> commands = runtime::cpu_decision_to_commands(
            make_decision(PlacementCandidate{0, 3, 0}, 1), from, 0, 10, 3, next_sequence);
        assert(commands.size() == 1);
        assert(commands[0].action == SemanticAction::HardDrop);
        assert(commands[0].tick == 10);
        assert(commands[0].sequence == 3);
        assert(next_sequence == 4);
    }

    return 0;
}
