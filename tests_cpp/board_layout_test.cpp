#include "board_layout.hpp"

#include <cstdlib>
#include <cstdio>
#include <stdexcept>

using kadoka::tetris::Board;
using kadoka::tetris::Position;
using kadoka::tetris::view::board_cell_rects;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

}  // namespace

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

    std::printf("board_layout tests passed\n");
    return 0;
}
