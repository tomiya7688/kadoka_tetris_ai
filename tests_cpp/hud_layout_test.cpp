#include "hud_layout.hpp"

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <string>

using kadoka::tetris::view::CellRect;
using kadoka::tetris::view::PixelRect;
using kadoka::tetris::view::lines_bar_rects;
using kadoka::tetris::view::score_digit_rects;
using kadoka::tetris::view::level_field_rect;
using kadoka::tetris::view::score_field_rect;
using kadoka::tetris::view::versus_winner_label;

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

// {
//   責務: [expect_score_invalid: 渡された処理が std::invalid_argument を投げることを確認する]
//   処理: [1: call を呼ぶ 2: invalid_argument なら戻る 3: 例外が無ければ失敗で終了する]
//   引数: [call: 検査する処理 / message: 失敗時の表示]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
// }
template <typename Call>
void expect_score_invalid(Call call, const char* message) {
    try {
        call();
    } catch (const std::invalid_argument&) {
        return;
    }
    check(false, message);
}

// 2つの矩形が1ピクセルでも重なるかを返す
bool overlaps(const PixelRect& a, const PixelRect& b) {
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

// inner が outer の内側に収まるかを返す
bool contains(const PixelRect& outer, const PixelRect& inner) {
    return inner.x >= outer.x && inner.y >= outer.y && inner.x + inner.width <= outer.x + outer.width &&
           inner.y + inner.height <= outer.y + outer.height;
}

}  // namespace

// {
//   責務: [main: lines_bar_rects の空入力、個数、折り返し、不正引数の例外を検査する]
//   処理: [1: lines=0 で空を確認 2: lines=3 で3個を確認 3: columns=2 で2行目の x が origin_x に戻ることを確認 4: 不正引数の例外を確認 5: 得点の欄が盤面と重ならないこと・数字の図形の個数・丸めを確認]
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

    // 盤面は左上 (220, 40)、10x20 セル、1セル20px。得点の欄は右側の HUD 位置（main_sdl.cpp と同じ座標）に置く
    const PixelRect board{220, 40, 10 * 20, 20 * 20};
    const PixelRect score_field = score_field_rect(560, 40, 10, 7);
    // 得点の欄は盤面と重ならず、盤面の右側に置かれる
    check(!overlaps(score_field, board), "得点の欄は盤面と重ならないべき");
    check(score_field.x >= board.x + board.width, "得点の欄は盤面の右側にあるべき");
    // 欄の幅は桁数ぶんの並びで、最後の桁の後ろの間隔を含まない（7桁 × 30 - 10 = 200）
    check(score_field.width == 200 && score_field.height == 40, "7桁・digit_size=10 の欄は 200x40 であるべき");

    // 得点 0 は0の図形1桁ぶん（6セグメント）。欄の内側に収まる
    const std::vector<PixelRect> zero = score_digit_rects(0, 7, 10, 560, 40);
    check(zero.size() == 6, "得点 0 は6セグメントであるべき");
    // 得点 1 は右側の2セグメントだけ点灯する
    check(score_digit_rects(1, 7, 10, 560, 40).size() == 2, "得点 1 は2セグメントであるべき");
    // 得点 8 は全7セグメント
    check(score_digit_rects(8, 7, 10, 560, 40).size() == 7, "得点 8 は7セグメントであるべき");
    // 得点 10 は「1」（2）と「0」（6）の8セグメント。空き桁は描かない
    check(score_digit_rects(10, 7, 10, 560, 40).size() == 8, "得点 10 は8セグメントであるべき");
    // 表示上限（7桁なら 9999999）を超える得点は、9 を7桁ぶん（6セグメント × 7）として描く
    check(score_digit_rects(12345678, 7, 10, 560, 40).size() == 42, "上限超えの得点は9999999として描くべき");

    // 描いた図形はすべて得点の欄の内側に収まり、盤面とは重ならない
    for (const PixelRect& rect : score_digit_rects(1234567, 7, 10, 560, 40)) {
        check(contains(score_field, rect), "数字の図形は欄の内側に収まるべき");
        check(!overlaps(rect, board), "数字の図形は盤面と重ならないべき");
    }

    // 不正な引数は std::invalid_argument を投げる
    expect_score_invalid([] { (void)score_field_rect(0, 0, 0, 7); }, "digit_size=0 は例外であるべき");
    expect_score_invalid([] { (void)score_field_rect(0, 0, 10, 0); }, "digit_count=0 は例外であるべき");
    expect_score_invalid([] { (void)score_field_rect(0, 0, 10, 10); }, "digit_count=10 は例外であるべき");
    expect_score_invalid([] { (void)score_digit_rects(-1, 7, 10, 0, 0); }, "score<0 は例外であるべき");

    // レベル欄は得点欄の下に置く（得点欄の下端から digit_size だけ空ける）
    const PixelRect level_field = level_field_rect(560, score_field.y + score_field.height + 10, 10, 2);
    // レベル欄は得点欄と重ならず、得点欄の下にある
    check(!overlaps(level_field, score_field), "レベルの欄は得点の欄と重ならないべき");
    check(level_field.y >= score_field.y + score_field.height, "レベルの欄は得点の欄の下にあるべき");
    // 欄の寸法は得点欄と同じ規則（2桁・digit_size=10 なら 50x40）
    check(level_field.width == 50 && level_field.height == 40, "2桁・digit_size=10 のレベル欄は 50x40 であるべき");

    // 不正な引数は std::invalid_argument を投げる
    expect_score_invalid([] { (void)level_field_rect(0, 0, 0, 2); }, "レベル欄の digit_size=0 は例外であるべき");
    expect_score_invalid([] { (void)level_field_rect(0, 0, 10, 0); }, "レベル欄の digit_count=0 は例外であるべき");
    expect_score_invalid([] { (void)level_field_rect(0, 0, 10, 10); }, "レベル欄の digit_count=10 は例外であるべき");

    // 勝者 P0 は「P0 WIN」を返す
    check(versus_winner_label(0) == "P0 WIN", "勝者 0 は P0 WIN であるべき");
    // 勝者 P1 は「P1 WIN」を返す
    check(versus_winner_label(1) == "P1 WIN", "勝者 1 は P1 WIN であるべき");
    // 勝者なし（同時敗北・未決定）は何も出さず、DRAW とも出さない
    check(versus_winner_label(std::nullopt).empty(), "勝者なしは空文字であるべき");
    // プレイヤー番号が 0 と 1 以外なら例外
    expect_score_invalid([] { (void)versus_winner_label(2); }, "勝者 2 は例外であるべき");
    expect_score_invalid([] { (void)versus_winner_label(-1); }, "勝者 -1 は例外であるべき");

    return 0;
}
