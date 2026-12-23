#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris {

// {
//   責務: [enumerate_reachable_placements: 出発点から横移動・回転（キック含む）・下移動で到達できる配置を列挙する純関数]
//   処理: [1: 出発点が置けなければ空を返す 2: (x, y, 回転)の状態をBFSで探索し、各状態から真下へ落とした最終位置を求める 3: 最終セル集合ごとに代表候補を1つ残す 4: (x, y, rotation)の昇順に整列して返す]
//   引数: [board: 配置先の盤面。変更しない kind: 操作中ミノの種類 spawn_x: 出発点の基準列 spawn_y: 出発点の基準行（隠し行を含む上端を0とする）]
//   戻り値: [到達できる配置候補の一覧。rotationは0から3、xとyは盤面上の基準座標。出発点が置けなければ空のリスト]
//   副作用: [なし。boardは変更しない]
//   エラー: [kindが未知の値なら、make_rotated_piecesから std::invalid_argument が伝播する]
//   補足: [移動の規則は旧Pythonの_reachable_placementsに合わせる。左右移動は同じ回転・同じ行で1列ずつ動く。回転はキックのx方向のずれ0, -1, +1, -2, +2の順に最初に置けたものを採用する。下移動は1行ずつ行う。状態の重複排除は(x, y, 回転)で行う（旧Pythonの最後の回転フラグは含めない）。同じ最終セル集合の候補は、(x, y, rotation)の順で最も小さいものを残す。ハードドロップ到達の配置（enumerate_hard_drop_placements）の最終セル集合は、出発点の行から各列の天井まで横移動できる盤面（空盤面など）では、この結果の最終セル集合に含まれる。出発点の行で横移動が塞がれる盤面では、天井へ直接移動できない列は含まれないため、この包含は成り立たない]
// }
[[nodiscard]] std::vector<PlacementCandidate> enumerate_reachable_placements(const Board& board, PieceType kind,
                                                                             int spawn_x, int spawn_y);

} // namespace kadoka::tetris
