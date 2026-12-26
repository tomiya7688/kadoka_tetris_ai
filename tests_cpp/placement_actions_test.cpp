#include "kadoka/tetris/placement_actions.hpp"

#include <cassert>
#include <cstddef>
#include <vector>

using namespace kadoka::tetris;
using runtime::SemanticAction;

namespace {

// {
//   責務: [count_actions: 意味操作の列の中から、指定した操作の個数を数える]
//   引数: [actions: 調べる操作列 action: 数える操作]
//   戻り値: [一致した操作の個数]
// }
std::size_t count_actions(const std::vector<SemanticAction>& actions, SemanticAction action) {
    std::size_t count = 0;
    for (const SemanticAction current : actions) {
        if (current == action) {
            ++count;
        }
    }
    return count;
}

}  // namespace

int main() {
    // 回転の差: 出発回転0から目標回転0/1/2/3へ、時計回りの回数が同じ値になる
    for (int target_rotation = 0; target_rotation < 4; ++target_rotation) {
        const ActivePiece from{PieceType::T, 3, 0, 0};
        const std::vector<SemanticAction> actions =
            placement_to_actions(from, PlacementCandidate{target_rotation, 3, 0});
        assert(count_actions(actions, SemanticAction::RotateClockwise) == static_cast<std::size_t>(target_rotation));
        assert(count_actions(actions, SemanticAction::RotateCounterClockwise) == 0);
        assert(count_actions(actions, SemanticAction::MoveLeft) == 0);
        assert(count_actions(actions, SemanticAction::MoveRight) == 0);
        assert(!actions.empty() && actions.back() == SemanticAction::HardDrop);
    }

    // 回転の差: 出発回転3から目標回転0は、4を法として時計回り1回になる
    {
        const ActivePiece from{PieceType::S, 4, 0, 3};
        const std::vector<SemanticAction> actions =
            placement_to_actions(from, PlacementCandidate{0, 4, 0});
        assert(count_actions(actions, SemanticAction::RotateClockwise) == 1);
        assert(actions.size() == 2);
        assert(actions[0] == SemanticAction::RotateClockwise);
        assert(actions[1] == SemanticAction::HardDrop);
    }

    // 回転の差: 出発回転1から目標回転0は、時計回り3回になる（反時計回り1回は使わない）
    {
        const ActivePiece from{PieceType::L, 4, 0, 1};
        const std::vector<SemanticAction> actions =
            placement_to_actions(from, PlacementCandidate{0, 4, 0});
        assert(count_actions(actions, SemanticAction::RotateClockwise) == 3);
        assert(count_actions(actions, SemanticAction::RotateCounterClockwise) == 0);
    }

    // 右移動: 目標のxが出発より大きいと、右移動だけを差の回数並べる
    {
        const ActivePiece from{PieceType::O, 3, 0, 0};
        const std::vector<SemanticAction> actions =
            placement_to_actions(from, PlacementCandidate{0, 6, 0});
        assert(count_actions(actions, SemanticAction::MoveRight) == 3);
        assert(count_actions(actions, SemanticAction::MoveLeft) == 0);
        assert(actions.size() == 4);
        assert(actions.back() == SemanticAction::HardDrop);
    }

    // 左移動: 目標のxが出発より小さいと、左移動だけを差の回数並べる
    {
        const ActivePiece from{PieceType::J, 5, 0, 0};
        const std::vector<SemanticAction> actions =
            placement_to_actions(from, PlacementCandidate{0, 2, 0});
        assert(count_actions(actions, SemanticAction::MoveLeft) == 3);
        assert(count_actions(actions, SemanticAction::MoveRight) == 0);
        assert(actions.size() == 4);
        assert(actions.back() == SemanticAction::HardDrop);
    }

    // 回転・左右移動・ハードドロップの順になる
    {
        const ActivePiece from{PieceType::I, 3, 0, 0};
        const std::vector<SemanticAction> actions =
            placement_to_actions(from, PlacementCandidate{1, 1, 0});
        const std::vector<SemanticAction> expected{
            SemanticAction::RotateClockwise,
            SemanticAction::MoveLeft,
            SemanticAction::MoveLeft,
            SemanticAction::HardDrop,
        };
        assert(actions == expected);
    }

    // 同一の出発点: 回転も移動もなく、ハードドロップだけを返す
    {
        const ActivePiece from{PieceType::Z, 4, 0, 2};
        const std::vector<SemanticAction> actions =
            placement_to_actions(from, PlacementCandidate{2, 4, 0});
        assert(actions.size() == 1);
        assert(actions[0] == SemanticAction::HardDrop);
    }

    // 決定性: 同じ入力を2回与えると、同じ操作列になる
    {
        const ActivePiece from{PieceType::T, 2, 0, 1};
        const PlacementCandidate target{3, 7, 5};
        const std::vector<SemanticAction> first = placement_to_actions(from, target);
        const std::vector<SemanticAction> second = placement_to_actions(from, target);
        assert(first == second);
    }

    // 目標のy: 操作列はyに依存せず、同じ回転と列なら高さが違っても同じ列になる（ヘッダの「yは使わない」）
    {
        const ActivePiece from{PieceType::T, 3, 0, 0};
        const std::vector<SemanticAction> low_target =
            placement_to_actions(from, PlacementCandidate{0, 3, 0});
        const std::vector<SemanticAction> high_target =
            placement_to_actions(from, PlacementCandidate{0, 3, 15});
        assert(high_target == low_target);
        assert(high_target.size() == 1);
        assert(high_target[0] == SemanticAction::HardDrop);
    }

    return 0;
}
