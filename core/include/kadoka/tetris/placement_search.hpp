#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris {

// {
//   責務: [PlacementCandidate: 操作中ミノを1回ハードドロップした最終位置の回転と基準座標を保持する]
//   フィールド: [rotation: 90度単位の回転数（0から3） x: 基準列 y: 盤面上の基準行（隠し行を含む上端を0とする）]
//   処理: [enumerate_hard_drop_placementsの結果として、候補の位置を呼び出し元へ渡す]
// }
struct PlacementCandidate {
    int rotation{};
    int x{};
    int y{};

    friend constexpr bool operator==(PlacementCandidate, PlacementCandidate) = default;
};

// {
//   責務: [enumerate_hard_drop_placements: 指定ミノを回転0から3・全列でハードドロップした際に到達する配置候補を列挙する純関数]
//   処理: [1: 回転ごとに、置けない列を除いた各xで置けるかを上端から調べる 2: 上端から1行ずつ落とし、置けなくなる直前の最下位yを求める 3: 同じ最終セル集合の候補を先に得た方だけ残す 4: (rotation, x)の順に整列して返す]
//   引数: [board: 配置先の盤面。変更しない kind: 操作中ミノの種類]
//   戻り値: [ハードドロップで到達する配置候補の一覧。置ける位置がなければ空のリスト]
//   副作用: [なし。boardは変更しない]
//   エラー: [kindが未知の値なら、ActivePiece::cellsからstd::invalid_argumentが伝播する]
//   補足: [横移動の途中の経路（壁や天井を通る経路）は見ない。ハードドロップで到達する位置だけを列挙する。y=0から落下を始めるため、y=0で置けない列は候補に入らない。最終セル集合が同じ候補は、回転数が小さく列が左のものだけを残す]
// }
[[nodiscard]] std::vector<PlacementCandidate> enumerate_hard_drop_placements(const Board& board, PieceType kind);

}  // namespace kadoka::tetris
