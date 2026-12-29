#include "board_layout.hpp"

#include "kadoka/tetris/active_piece.hpp"

#include <cstdlib>
#include <cstdio>
#include <stdexcept>

using kadoka::tetris::ActivePiece;
using kadoka::tetris::Board;
using kadoka::tetris::PieceType;
using kadoka::tetris::Position;
using kadoka::tetris::view::board_cell_rects;
using kadoka::tetris::view::piece_cell_rects;
using kadoka::tetris::view::preview_cell_rects;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

} // namespace

int main() {
    // 空盤面は矩形を作らない
    {
        Board board(10, 20, 2);
        check(board_cell_rects(board, 20, 0, 0).empty(), "空盤面は矩形が空であること");
    }

    // 穴が1つの行を底に追加すると、可視最下行に9セルだけ描かれる（穴の列は描かない）
    {
        Board board(10, 20, 2);
        check(!board.add_garbage({5}), "ガベージ行を追加してもあふれないこと（戻り値は overflow）");
        const auto rects = board_cell_rects(board, 20, 100, 50);
        check(rects.size() == 9, "穴1つの行は9セル描かれること");
        const int bottom_y = 50 + 19 * 20;
        bool all_bottom = true;
        bool hole_drawn = false;
        for (const auto& r : rects) {
            if (r.y != bottom_y || r.size != 20) {
                all_bottom = false;
            }
            if (r.x == 100 + 5 * 20) {
                hole_drawn = true;
            }
        }
        check(all_bottom, "セルは可視最下行の座標へ写ること");
        check(!hole_drawn, "穴の列は描かれないこと");
    }

    // cell_size が1未満は拒否する
    {
        Board board(10, 20, 2);
        bool thrown = false;
        try {
            (void)board_cell_rects(board, 0, 0, 0);
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        check(thrown, "cell_size が0のとき std::invalid_argument を投げること");
    }

    // 操作中ピースは可視行の中で4セルとして描かれる（同じ行に揃う I ミノで確かめる）
    {
        ActivePiece piece{PieceType::I, 3, 2, 0}; // 盤面座標 y=2 は隠し行2の直下（可視0）
        const auto rects = piece_cell_rects(piece, 2, 20, 20, 0, 0);
        check(rects.size() == 4, "ピースの4セルが描かれること");
        const int row_y = rects[0].y;
        bool same_row = true;
        for (const auto& r : rects) {
            if (r.y != row_y) {
                same_row = false;
            }
        }
        check(same_row, "I ミノの基本形は同じ可視行に並ぶこと");
        // 期待値は cells() の最小 y から求める（隠し行の分 2 を引いた可視行の位置）
        int min_offset_y = piece.cells()[0].y;
        for (const auto& o : piece.cells()) {
            if (o.y < min_offset_y)
                min_offset_y = o.y;
        }
        check(row_y == (piece.y + min_offset_y - 2) * 20, "盤面座標を可視行の座標へ直して描くこと");
    }

    // 全セルが隠し行にあるピースは描かない
    {
        ActivePiece piece{PieceType::I, 3, 0, 0}; // 盤面 y=0 は隠し行の中
        check(piece_cell_rects(piece, 2, 20, 20, 0, 0).empty(), "隠し行だけのピースは描かないこと");
    }

    // 次のピースのプレビューは欄の左上を原点とし、4セルを描く
    {
        const auto rects = preview_cell_rects(PieceType::T, 10, 50, 60);
        check(rects.size() == 4, "プレビューは4セルを描くこと");
        int min_x = rects[0].x;
        int min_y = rects[0].y;
        for (const auto& r : rects) {
            if (r.x < min_x)
                min_x = r.x;
            if (r.y < min_y)
                min_y = r.y;
        }
        check(min_x == 50 && min_y == 60, "プレビューは欄の左上に収まること");
    }

    std::printf("board_layout tests passed\n");
    return 0;
}
