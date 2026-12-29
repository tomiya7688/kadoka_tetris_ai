#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"

#include <vector>

namespace kadoka::tetris {

// {
//   責務: [placement_to_actions: 操作中ミノの現在位置から目標配置へ移すための意味操作の列を、決定的に作る純関数]
//   処理: [1: 時計回りの回転数を、目標回転から現在回転を引いて4を法とした値（0から3）として求める 2: その回数だけRotateClockwiseを並べる 3: x差の絶対値の回数だけ、正なら右移動・負なら左移動を並べる 4: 最後にHardDropを付けて返す]
//   引数: [from: 出発点の操作中ミノ（種類・x・回転を使う） target: 目標配置の回転と基準列（yは使わない）]
//   戻り値: [意味操作の列。回転、左右移動、HardDropの順。出発点と目標が同じなら、HardDropだけの列]
//   副作用: [なし]
//   エラー: [なし]
//   補足: [反時計回りは使わない（回転は必ず時計回り0から3回）。キックを使う回転の途中経路は扱わない。回転後の壁や既存セルとの衝突は確認しない。出力は入力だけで決まる]
// }
[[nodiscard]] std::vector<runtime::SemanticAction> placement_to_actions(const ActivePiece& from,
                                                                        const PlacementCandidate& target);

} // namespace kadoka::tetris
