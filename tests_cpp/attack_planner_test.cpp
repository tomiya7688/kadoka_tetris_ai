#include "kadoka/tetris/attack_planner.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/attack_rules.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cstdlib>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [main: attack_placements の消去行数・攻撃量・盤面不変性を検証する]
//   処理: [1: 空盤面で全候補の消去行数と攻撃量が0であることを確認する 2: 呼び出し後に盤面が変わらないことを確認する 3: 穴1列の2行に縦Iを置く候補の消去行数が2で、攻撃量が attack_for_clear(2, 0, false, false, false) と一致することを確認する 4: 穴1列の2行の盤面で攻撃量が0の候補が存在することを確認する]
//   引数: [なし]
//   戻り値: [全検証が成立すれば0。失敗時は非0]
// }
int main() {
    // 空盤面: 候補は存在し、どの候補も消去行数と攻撃量は0。
    {
        const Board empty;
        const std::vector<AttackedPlacement> placements = attack_placements(empty, PieceType::T);
        if (placements.empty()) {
            return EXIT_FAILURE;
        }
        for (const AttackedPlacement& entry : placements) {
            if (entry.lines_cleared != 0 || entry.attack != 0) {
                return EXIT_FAILURE;
            }
        }
    }

    // 盤面が変わらないこと。garbage を含む盤面で呼び出し前後の占有セルを比べる。
    {
        Board board;
        (void)board.add_garbage({0, 0});
        const std::vector<Position> before = board.occupied_cells();
        const std::vector<AttackedPlacement> placements = attack_placements(board, PieceType::I);
        if (placements.empty()) {
            return EXIT_FAILURE;
        }
        if (board.occupied_cells() != before) {
            return EXIT_FAILURE;
        }
    }

    // 穴1つの行が2行あり、同じ列(0)に穴を空けた状態。縦のIミノを列0へ置くと2行消える。
    {
        Board board;
        (void)board.add_garbage({0, 0});

        const std::vector<AttackedPlacement> placements = attack_placements(board, PieceType::I);
        bool found_vertical_in_hole_column = false;
        for (const AttackedPlacement& entry : placements) {
            // 候補の4セルを盤面座標へ変換し、すべて列0にあるものを縦Iとみなす。
            const ActivePiece piece{PieceType::I, entry.placement.x, entry.placement.y, entry.placement.rotation};
            bool all_in_column_zero = true;
            for (const Offset& cell : piece.cells()) {
                if (entry.placement.x + cell.x != 0) {
                    all_in_column_zero = false;
                    break;
                }
            }
            if (!all_in_column_zero) {
                continue;
            }
            found_vertical_in_hole_column = true;
            if (entry.lines_cleared != 2) {
                return EXIT_FAILURE;
            }
            // 消去行数2の候補の攻撃量は、attack_for_clear(2, 0, false, false, false) と一致すること。
            if (entry.attack != attack_for_clear(2, 0, false, false, false)) {
                return EXIT_FAILURE;
            }
        }
        if (!found_vertical_in_hole_column) {
            return EXIT_FAILURE;
        }

        // 消去なしの候補（攻撃量0）が少なくとも1件存在すること。
        bool found_zero_attack = false;
        for (const AttackedPlacement& entry : placements) {
            if (entry.attack == 0) {
                found_zero_attack = true;
                break;
            }
        }
        if (!found_zero_attack) {
            return EXIT_FAILURE;
        }
    }

    return EXIT_SUCCESS;
}
