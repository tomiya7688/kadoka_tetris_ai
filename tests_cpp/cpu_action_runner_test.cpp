#include "kadoka/tetris/runtime/cpu_action_runner.hpp"

#include "kadoka/tetris/cpu_search.hpp"
#include "kadoka/tetris/placement_actions.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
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

    // Hold を選んだ時は、先頭が Hold で、続く配置の操作列は Hold 後のミノ（保持していた種別）の出現位置から組まれる
    // 現在のミノ（from）は回転と位置を変えておき、from から組んだ列と食い違うことを確かめる
    {
        const ActivePiece current{PieceType::O, 6, 0, 2};
        const PlacementCandidate hold_target{1, 5, 0};
        // Hold 後に出現するミノは、GameState::spawn と同じ列（盤面幅10なら3）・行0・回転0
        const int spawn_x = 3;
        const std::vector<SemanticAction> from_based = placement_to_actions(current, hold_target);
        for (const PieceType kind : {PieceType::T, PieceType::I, PieceType::S}) {
            const ActivePiece after_hold{kind, spawn_x, 0, 0};
            const std::vector<SemanticAction> expected_placement = placement_to_actions(after_hold, hold_target);
            assert(expected_placement != from_based);
            for (const int interval : {1, 6}) {
                const std::uint64_t start_tick = 50;
                const std::uint64_t first_sequence = 9;
                std::uint64_t next_sequence = 0;
                CpuDecision decision = make_decision(hold_target, interval);
                decision.hold = true;
                const std::vector<SemanticCommand> commands = runtime::cpu_decision_to_commands(
                    decision, current, after_hold, 1, start_tick, first_sequence, next_sequence);

                // 先頭は Hold、続きは保持していた種別の配置操作列
                assert(commands.size() == expected_placement.size() + 1);
                assert(commands[0].action == SemanticAction::Hold);
                for (std::size_t i = 0; i < expected_placement.size(); ++i) {
                    assert(commands[i + 1].action == expected_placement[i]);
                }
                // Hold も行動間隔の対象で、tick と sequence は先頭から連番・等間隔
                for (std::size_t i = 0; i < commands.size(); ++i) {
                    const auto step = static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(interval);
                    assert(commands[i].tick == start_tick + step);
                    assert(commands[i].sequence == first_sequence + i);
                    assert(commands[i].player == 1);
                }
                assert(commands.back().action == SemanticAction::HardDrop);
                assert(next_sequence == first_sequence + commands.size());
            }
        }
    }

    // hold が偽なら、after_hold を渡しても従来どおり現在のミノ（from）から組み、Hold は入らない
    {
        const ActivePiece current{PieceType::T, 3, 0, 0};
        const ActivePiece after_hold{PieceType::I, 3, 0, 0};
        const PlacementCandidate target{1, 5, 0};
        const std::vector<SemanticAction> expected = placement_to_actions(current, target);
        std::uint64_t next_sequence = 0;
        const std::vector<SemanticCommand> commands = runtime::cpu_decision_to_commands(
            make_decision(target, 3), current, after_hold, 0, 100, 4, next_sequence);
        assert(commands.size() == expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i) {
            assert(commands[i].action == expected[i]);
            assert(commands[i].action != SemanticAction::Hold);
        }
        assert(next_sequence == 4 + expected.size());
    }

    // Hold を選んでいても、置ける候補が無ければ空の列を返し、next_sequence は変えない
    {
        CpuDecision empty{};
        empty.hold = true;
        empty.action_interval_ticks = 6;
        const ActivePiece after_hold{PieceType::T, 3, 0, 0};
        std::uint64_t next_sequence = 42;
        const std::vector<SemanticCommand> commands =
            runtime::cpu_decision_to_commands(empty, from, after_hold, 0, 0, 5, next_sequence);
        assert(commands.empty());
        assert(next_sequence == 42);
    }

    // 6引数版は Hold を選んだ決定を組めないので、std::invalid_argument を送出する
    {
        CpuDecision decision = make_decision(PlacementCandidate{1, 5, 0}, 1);
        decision.hold = true;
        std::uint64_t next_sequence = 7;
        bool thrown = false;
        try {
            (void)runtime::cpu_decision_to_commands(decision, from, 0, 0, 0, next_sequence);
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        assert(thrown);
        assert(next_sequence == 7);
    }

    return 0;
}
