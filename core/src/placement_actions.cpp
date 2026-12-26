#include "kadoka/tetris/placement_actions.hpp"

#include <cstddef>

namespace kadoka::tetris {

std::vector<runtime::SemanticAction> placement_to_actions(
    const ActivePiece& from,
    const PlacementCandidate& target) {
    using runtime::SemanticAction;

    // 時計回りの回数は、目標回転から現在回転を引いて4を法とした値（0から3）
    // 現在回転が負の値でも正の値へ正規化してから差を取る
    constexpr int kRotationCount = 4;
    const int current_rotation = ((from.rotation % kRotationCount) + kRotationCount) % kRotationCount;
    const int target_rotation = ((target.rotation % kRotationCount) + kRotationCount) % kRotationCount;
    const int clockwise_count = ((target_rotation - current_rotation) % kRotationCount + kRotationCount) % kRotationCount;

    std::vector<SemanticAction> actions;

    // 1: 回転。反時計回りは使わず、時計回りを必要な回数だけ並べる
    for (int i = 0; i < clockwise_count; ++i) {
        actions.push_back(SemanticAction::RotateClockwise);
    }

    // 2: 左右移動。x差が正なら右、負なら左を、差の絶対値の回数だけ並べる
    const int dx = target.x - from.x;
    const SemanticAction horizontal = dx >= 0 ? SemanticAction::MoveRight : SemanticAction::MoveLeft;
    const std::size_t horizontal_count = static_cast<std::size_t>(dx >= 0 ? dx : -dx);
    for (std::size_t i = 0; i < horizontal_count; ++i) {
        actions.push_back(horizontal);
    }

    // 3: 最後に、ハードドロップで確定させる
    actions.push_back(SemanticAction::HardDrop);
    return actions;
}

}  // namespace kadoka::tetris
