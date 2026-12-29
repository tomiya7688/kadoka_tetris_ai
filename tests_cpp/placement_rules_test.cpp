#include "kadoka/tetris/placement_rules.hpp"

#include <cassert>
#include <stdexcept>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [main: 配置判定と行消去の純関数を衝突・消去・入力拒否の観点で検証する]
//   処理: [1: 壁・床・既存セルの衝突を確認する 2: 1行・2行・無消去の消去結果を確認する 3: 不正入力の拒否を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 2x2 の O ミノ。セル定義は基準位置からの相対座標。
    const Tetromino o_piece{PieceType::O, {Offset{0, 0}, Offset{1, 0}, Offset{0, 1}, Offset{1, 1}}};
    const std::vector<Position> empty;

    // 衝突: 壁の外・床の外には置けず、範囲内なら置ける。
    assert(can_place_piece(o_piece, Position{0, 0}, empty, 4, 4));
    assert(!can_place_piece(o_piece, Position{-1, 0}, empty, 4, 4));
    assert(!can_place_piece(o_piece, Position{3, 0}, empty, 4, 4));
    assert(!can_place_piece(o_piece, Position{0, 3}, empty, 4, 4));
    // 天井より上に出るセルも盤面外として扱う。
    assert(!can_place_piece(o_piece, Position{0, -1}, empty, 4, 4));

    // 衝突: 既存の占有セルと重なる位置には置けず、隣接するだけなら置ける。
    const std::vector<Position> blocked{Position{1, 1}};
    assert(!can_place_piece(o_piece, Position{0, 0}, blocked, 4, 4));
    assert(can_place_piece(o_piece, Position{2, 0}, blocked, 4, 4));

    // 消去: 1行だけ埋まった行を消し、その上のセルを1行下へ詰める。
    // 幅3・高さ3・隠し行0。最下段が埋まり、中段に1セルある。
    const std::vector<Position> one_line{Position{0, 2}, Position{1, 2}, Position{2, 2}, Position{1, 1}};
    const ClearResult cleared_one = clear_filled_visible_rows(one_line, 3, 3, 0);
    assert(cleared_one.cleared_lines == 1);
    assert(cleared_one.cells.size() == 1);
    assert(cleared_one.cells[0] == (Position{1, 2}));

    // 消去: 2行が埋まっている場合は2行とも消し、残りを下へ詰める。
    // 幅2・高さ4・隠し行0。上端に1セルあり、下2行が埋まっている。
    const std::vector<Position> two_lines{Position{0, 0}, Position{0, 2}, Position{1, 2}, Position{0, 3},
                                          Position{1, 3}};
    const ClearResult cleared_two = clear_filled_visible_rows(two_lines, 2, 4, 0);
    assert(cleared_two.cleared_lines == 2);
    assert(cleared_two.cells.size() == 1);
    assert(cleared_two.cells[0] == (Position{0, 2}));

    // 消去: 埋まった行がなければ消去行数は0で、セル集合は変わらない。
    const std::vector<Position> none{Position{0, 2}, Position{2, 2}};
    const ClearResult cleared_none = clear_filled_visible_rows(none, 3, 3, 0);
    assert(cleared_none.cleared_lines == 0);
    assert(cleared_none.cells.size() == 2);

    // 消去: 隠し行は全列が埋まっていても消去対象にしない。
    const std::vector<Position> hidden_full{Position{0, 0}, Position{1, 0}};
    const ClearResult cleared_hidden = clear_filled_visible_rows(hidden_full, 2, 3, 1);
    assert(cleared_hidden.cleared_lines == 0);
    assert(cleared_hidden.cells.size() == 2);

    // 不正入力: 幅・高さが1未満、隠し行数が範囲外、占有セルが盤面外は拒否する。
    bool rejected_dimensions = false;
    try {
        (void)can_place_piece(o_piece, Position{0, 0}, empty, 0, 4);
    } catch (const std::invalid_argument&) {
        rejected_dimensions = true;
    }
    assert(rejected_dimensions);

    bool rejected_hidden = false;
    try {
        (void)clear_filled_visible_rows(empty, 3, 3, 4);
    } catch (const std::invalid_argument&) {
        rejected_hidden = true;
    }
    assert(rejected_hidden);

    bool rejected_cell = false;
    try {
        (void)clear_filled_visible_rows(std::vector<Position>{Position{3, 0}}, 3, 3, 0);
    } catch (const std::invalid_argument&) {
        rejected_cell = true;
    }
    assert(rejected_cell);

    return 0;
}
