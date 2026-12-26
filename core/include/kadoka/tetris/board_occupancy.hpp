#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris {

// {
//   責務: [BoardEvaluatorInput: BoardEvaluator::score へ渡す占有セルの入力形式を保持する]
//   フィールド: [width: 盤面の列数 height: 評価対象の可視行数 occupied: 可視行の原点を上端0とする占有セルの座標一覧]
//   処理: [評価器の引数 width・height・occupied にそのまま対応する値を保持する]
//   補足: [隠し行を含まない。occupiedのy座標は0以上height未満で、x座標は0以上width未満になる]
// }
struct BoardEvaluatorInput {
    int width{};
    int height{};
    std::vector<Position> occupied;
};

// {
//   責務: [occupied_cells_for_evaluator: Board の占有セルを BoardEvaluator の入力形式へ変換する純関数]
//   処理: [1: 盤面の列数と可視行数を取り出す 2: 隠し行に属する占有セルを除外する 3: 残りのセルのy座標から隠し行数を引いて可視行の上端を0にそろえる]
//   引数: [board: 変換元の盤面。盤面は変更しない]
//   戻り値: [列数・可視行数・可視行基準の占有セル一覧を持つBoardEvaluatorInput]
//   副作用: [なし。引数の盤面と外部状態を変更しない]
//   エラー: [なし]
//   補足: [y座標の基準は board_evaluator.hpp の入力仕様（y=0が上端、yは0以上height未満）に合わせる。隠し行は評価対象外とし、可視行だけを対象にする。隠し行のセルは占有していても結果に含めない]
// }
[[nodiscard]] BoardEvaluatorInput occupied_cells_for_evaluator(const Board& board);

}  // namespace kadoka::tetris
