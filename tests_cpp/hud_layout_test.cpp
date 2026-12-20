#include "hud_layout.hpp"

#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using kadoka::tetris::view::CellRect;
using kadoka::tetris::view::lines_bar_rects;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

// {
//   責務: [expect_invalid: 引数が不正なとき std::invalid_argument が投げられることを確認する]
//   処理: [1: lines_bar_rects を呼ぶ 2: invalid_argument なら戻る 3: 例外が無ければ失敗で終了する]
//   引数: [lines・cell_size・origin_x・origin_y・columns: 検査する引数 / message: 失敗時の表示]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
// }
void expect_invalid(int lines, int cell_size, int origin_x, int origin_y, int columns, const char* message) {
    try {
        (void)lines_bar_rects(lines, cell_size, origin_x, origin_y, columns);
    } catch (const std::invalid_argument&) {
        return;
    }
    check(false, message);
}

}  // namespace

// {
//   責務: [main: lines_bar_rects の空入力、個数、折り返し、不正引数の例外を検査する]
//   処理: [1: lines=0 で空を確認 2: lines=3 で3個を確認 3: columns=2 で2行目の x が origin_x に戻ることを確認 4: 不正引数の例外を確認]
//   引数: [なし]
//   戻り値: [全検査が通れば0、失敗時は非0]
//   副作用: [失敗時に標準エラーへ出力する]
// }
int main() {
    // 残ライン0は空を返す
    check(lines_bar_rects(0, 4, 10, 20, 5).empty(), "lines=0 は空であるべき");
    // 負の残ライン数も空を返す
    check(lines_bar_rects(-2, 4, 10, 20, 5).empty(), "lines<0 は空であるべき");

    // lines=3 のとき3個できる
    const std::vector<CellRect> three = lines_bar_rects(3, 4, 10, 20, 5);
    check(three.size() == 3, "lines=3 は3個であるべき");
    // 1個目は origin に置かれ、サイズは cell_size になる
    check(three[0].x == 10 && three[0].y == 20 && three[0].size == 4, "1個目は origin に置かれるべき");
    // 同じ行では右へ cell_size ずつ進む
    check(three[1].x == 14 && three[1].y == 20, "2個目は1個目の右であるべき");

    // columns=2 のとき、3個目（2行目の先頭）の x は origin_x に戻る
    const std::vector<CellRect> wrapped = lines_bar_rects(3, 4, 10, 20, 2);
    check(wrapped.size() == 3, "columns=2 でも lines=3 は3個であるべき");
    check(wrapped[2].x == 10, "columns=2 の2行目の x は origin_x であるべき");
    // 2行目の y は1行ぶん下がる
    check(wrapped[2].y == 24, "columns=2 の2行目の y は cell_size だけ下であるべき");

    // 不正な引数は std::invalid_argument を投げる
    expect_invalid(3, 0, 0, 0, 2, "cell_size=0 は例外であるべき");
    expect_invalid(3, -1, 0, 0, 2, "cell_size<0 は例外であるべき");
    expect_invalid(3, 4, 0, 0, 0, "columns=0 は例外であるべき");
    expect_invalid(3, 4, 0, 0, -1, "columns<0 は例外であるべき");
    // 引数の検査は lines に関係なく先に行われる
    expect_invalid(0, 0, 0, 0, 2, "lines=0 でも cell_size 不正は例外であるべき");

    return 0;
}
