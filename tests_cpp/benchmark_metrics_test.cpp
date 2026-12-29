#include "kadoka/tetris/benchmark_metrics.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cassert>
#include <vector>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [place_cell: 盤面の指定座標に1セルだけ占有状態を作る]
//   処理: [1: 同じオフセットを4つ並べた擬似ミノを作る 2: Board::lock で指定座標へ固定する]
//   引数: [board: 更新する盤面 x: 列番号 y: 隠し行を含む行番号]
//   戻り値: [なし]
//   副作用: [盤面の対象セルを占有状態にする]
//   補足: [重複したオフセットは同じセルへ固定されるため、1セルの占有として扱える]
// }
void place_cell(Board& board, int x, int y) {
    Tetromino piece{PieceType::O, {Offset{0, 0}, Offset{0, 0}, Offset{0, 0}, Offset{0, 0}}};
    board.lock(piece, Position{x, y});
}

} // namespace

int main() {
    // 空盤面は全て0になる。
    {
        const Board board(3, 5, 2);
        const BoardMetrics metrics = board_metrics(board);
        assert(metrics.stack_height == 0);
        assert(metrics.holes == 0);
        assert(metrics.bumpiness == 0);
        assert((metrics == BoardMetrics{0, 0, 0}));
    }

    // 既定の盤面（隠し行2）でも空盤面は全て0になる。
    {
        const Board board;
        assert((board_metrics(board) == BoardMetrics{0, 0, 0}));
    }

    // 最小の盤面（幅1、可視高さ1、隠し行0）の空盤面も全て0になる。
    // 列数1では凹凸の走査が行われず、可視行も1行だけである。
    {
        const Board board(1, 1, 0);
        assert((board_metrics(board) == BoardMetrics{0, 0, 0}));
    }

    // tests/test_cpu_benchmark.py の盤面を同じ定義で作る。
    // 幅3、可視高さ5、locked_cells は (0,2)、(0,4)、(1,4)。
    // 期待値は stack_height 3、holes 1、bumpiness 3。
    // 旧版は可視行の上端を0とする。隠し行2を持つ盤面では、y に2を加えて同じ位置に置く。
    {
        Board board(3, 5, 2);
        place_cell(board, 0, 2 + 2);
        place_cell(board, 0, 4 + 2);
        place_cell(board, 1, 4 + 2);

        const std::vector<Position> before = board.occupied_cells();
        const BoardMetrics metrics = board_metrics(board);
        assert(metrics.stack_height == 3);
        assert(metrics.holes == 1);
        assert(metrics.bumpiness == 3);

        // 指標計算は盤面を変更しない。
        assert(board.occupied_cells() == before);
    }

    // 隠し行を0にした同じ盤面でも、同じ結果になる。
    {
        Board board(3, 5, 0);
        place_cell(board, 0, 2);
        place_cell(board, 0, 4);
        place_cell(board, 1, 4);

        assert((board_metrics(board) == BoardMetrics{3, 1, 3}));
    }

    // 穴が上の列の下にある例。
    // 幅2、可視高さ4、隠し行2。
    // 列0は可視行0（最上）と可視行3に占有があり、可視行1と2が穴になる。
    // 列1は可視行3だけが占有で列高1。隠し行の (1,0) は数えない。
    // 期待値は stack_height 4、holes 2、bumpiness 3。
    {
        Board board(2, 4, 2);
        place_cell(board, 0, 0 + 2);
        place_cell(board, 0, 3 + 2);
        place_cell(board, 1, 3 + 2);
        place_cell(board, 1, 0); // 隠し行の占有は数えない。

        assert((board_metrics(board) == BoardMetrics{4, 2, 3}));
    }

    return 0;
}
