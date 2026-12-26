#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"

namespace kadoka::tetris {

// {
//   責務: [lines_cleared_if_placed: ミノを置いたと仮定したときに消える行数を求める純関数]
//   処理: [1: 盤面をコピーする 2: コピーに piece の4セルを固定する 3: コピーに対して行消去を実行し、消去行数を返す]
//   引数: [board: 現在の盤面（変更しない） piece: 判定対象の操作中ミノ（種類・基準位置・回転数）]
//   戻り値: [piece を置いた場合に消える行数。消える行がなければ0]
//   副作用: [なし。元のboardは変更しない]
//   エラー: [pieceがboardに置けない（can_placeがfalse）場合はstd::invalid_argumentを送出する]
//   補足: [盤面のコピーで判定するため、元の盤面の状態は変わらない。消去の結果（盤面の変化）は返さない。隠し行は消去対象にしない（Board::clear_full_rows の規則に従う）]
// }
[[nodiscard]] int lines_cleared_if_placed(const Board& board, const ActivePiece& piece);

}  // namespace kadoka::tetris
