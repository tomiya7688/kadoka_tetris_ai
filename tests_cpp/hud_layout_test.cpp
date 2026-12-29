#include "hud_layout.hpp"
#include "bitmap_font.hpp"

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

using kadoka::tetris::view::bitmap_font_glyph;
using kadoka::tetris::view::bitmap_text_rects;
using kadoka::tetris::view::BitmapGlyph;
using kadoka::tetris::view::CellRect;
using kadoka::tetris::view::kBitmapFontGlyphs;
using kadoka::tetris::view::level_field_rect;
using kadoka::tetris::view::lines_bar_rects;
using kadoka::tetris::view::PixelRect;
using kadoka::tetris::view::score_digit_rects;
using kadoka::tetris::view::score_field_rect;
using kadoka::tetris::view::text_pixel_width;
using kadoka::tetris::view::versus_draw_label;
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
template <typename Call> void expect_score_invalid(Call call, const char* message) {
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

// {
//   責務: [expect_text_inside_width: 文字列の点灯矩形がすべて描画領域の内側に収まることを確認する]
//   処理: [1: text_pixel_width の幅と 7 * pixel_size の高さで領域を作る 2: bitmap_text_rects の各矩形が領域の内側かを検査する 3: 外に出る矩形があれば失敗で終了する]
//   引数: [text: 描く文字列 / pixel_size: 1画素の一辺（ピクセル、1以上） / origin_x・origin_y: 文字列の左上（ピクセル） / message: 失敗時の表示]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
// }
void expect_text_inside_width(const std::string& text, int pixel_size, int origin_x, int origin_y,
                              const char* message) {
    const PixelRect area{origin_x, origin_y, text_pixel_width(text, pixel_size), 7 * pixel_size};
    for (const PixelRect& rect : bitmap_text_rects(text, pixel_size, origin_x, origin_y)) {
        check(contains(area, rect), message);
    }
}

} // namespace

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

    // 引き分けで決着し同時敗北でなければ「DRAW」を返す
    check(versus_draw_label(true, false) == "DRAW", "引き分けは DRAW であるべき");
    // 同時敗北は引き分けでも DRAW と出さない
    check(versus_draw_label(true, true).empty(), "同時敗北は空文字であるべき");
    // 引き分けでなければ（勝者あり・未決定）何も出さない
    check(versus_draw_label(false, false).empty(), "引き分けでなければ空文字であるべき");
    // DRAW の字形 D・R・A・W が揃っていて、点灯画素の合計は 69 であるべき（D16 R18 A18 W17）
    check(bitmap_font_glyph('D').has_value() && bitmap_font_glyph('R').has_value() &&
              bitmap_font_glyph('A').has_value() && bitmap_font_glyph('W').has_value(),
          "DRAW の字形 D・R・A・W は定義されているべき");
    check(bitmap_text_rects("DRAW", 1, 0, 0).size() == 69, "DRAW の点灯画素は69であるべき");

    // 字形の点灯画素数が既知の文字は、その数と一致する（1 は10、0 は19、I は11、- は5、空白は0）
    check(bitmap_text_rects("1", 1, 0, 0).size() == 10, "字形 1 の点灯画素は10であるべき");
    check(bitmap_text_rects("0", 1, 0, 0).size() == 19, "字形 0 の点灯画素は19であるべき");
    check(bitmap_text_rects("I", 1, 0, 0).size() == 11, "字形 I の点灯画素は11であるべき");
    check(bitmap_text_rects("-", 1, 0, 0).size() == 5, "字形 - の点灯画素は5であるべき");
    check(bitmap_text_rects(" ", 1, 0, 0).empty(), "空白は点灯画素を持たないべき");

    // 定義したすべての字形について、描く矩形の数は字形の '1' の数と一致する
    for (const BitmapGlyph& glyph : kBitmapFontGlyphs) {
        std::size_t lit = 0;
        for (const std::string_view row : glyph.rows) {
            for (const char cell : row) {
                lit += cell == '1' ? 1 : 0;
            }
        }
        check(bitmap_text_rects(std::string(1, glyph.character), 1, 0, 0).size() == lit,
              "字形の矩形数は点灯画素数と一致するべき");
    }
    // A-Z と 0-9 は必ず字形を持つ
    for (char c = 'A'; c <= 'Z'; ++c) {
        check(bitmap_font_glyph(c).has_value(), "A-Z は字形を持つべき");
    }
    for (char c = '0'; c <= '9'; ++c) {
        check(bitmap_font_glyph(c).has_value(), "0-9 は字形を持つべき");
    }

    // 文字列の幅は 文字数 * 6 * pixel_size - pixel_size（字形5列と字間1列）
    check(text_pixel_width("P0 WIN", 2) == 70, "P0 WIN を pixel_size=2 で描く幅は70であるべき");
    check(text_pixel_width("A", 3) == 15, "A を pixel_size=3 で描く幅は15であるべき");
    check(text_pixel_width("AB", 1) == 11, "AB を pixel_size=1 で描く幅は11であるべき");
    check(text_pixel_width("", 4) == 0, "空文字の幅は0であるべき");
    // 描く矩形はすべて、幅と高さ（7 * pixel_size）の領域の内側に収まる
    const int width = text_pixel_width("P0 WIN", 3);
    for (const PixelRect& rect : bitmap_text_rects("P0 WIN", 3, 100, 50)) {
        check(rect.x >= 100 && rect.x + rect.width <= 100 + width, "文字列の矩形は幅の内側に収まるべき");
        check(rect.y >= 50 && rect.y + rect.height <= 50 + 7 * 3, "文字列の矩形は高さの内側に収まるべき");
    }

    // 未定義の文字（小文字と記号の無いもの）は消灯として幅だけ送る
    check(!bitmap_font_glyph('a').has_value(), "小文字 a は未定義であるべき");
    check(!bitmap_font_glyph('?').has_value(), "? は未定義であるべき");
    check(bitmap_text_rects("?", 1, 0, 0).empty(), "未定義の文字は矩形を作らないべき");
    check(text_pixel_width("?", 1) == 5, "未定義の文字も5画素の幅として数えるべき");
    // 未定義の文字の後の 1 は、送りの幅（6画素）だけ右にずれる。1 の最も左の点灯画素は 6 + 1 = 7（2行目の列1）
    const std::vector<PixelRect> after_unknown = bitmap_text_rects("?1", 1, 0, 0);
    check(after_unknown.size() == 10, "未定義の文字の後でも 1 の点灯画素は10であるべき");
    int min_x = after_unknown.front().x;
    for (const PixelRect& rect : after_unknown) {
        min_x = rect.x < min_x ? rect.x : min_x;
    }
    check(min_x == 7, "未定義の文字の後の 1 は x=7 から始まるべき");

    // pixel_size が1未満なら std::invalid_argument を投げる
    expect_score_invalid([] { (void)text_pixel_width("A", 0); }, "text_pixel_width の pixel_size=0 は例外であるべき");
    expect_score_invalid([] { (void)bitmap_text_rects("A", 0, 0, 0); },
                         "bitmap_text_rects の pixel_size=0 は例外であるべき");

    // 文字列の矩形が描画領域の外に出ないことを確認する（100, 50 を左上にして検査する）
    // A-Z は pixel_size 1 と 3 の両方で幅の内側に収まる
    expect_text_inside_width("ABCDEFGHIJKLMNOPQRSTUVWXYZ", 1, 100, 50, "A-Z（pixel_size=1）の矩形は幅の外に出ないべき");
    expect_text_inside_width("ABCDEFGHIJKLMNOPQRSTUVWXYZ", 3, 100, 50, "A-Z（pixel_size=3）の矩形は幅の外に出ないべき");
    // 0-9 は幅の内側に収まる
    expect_text_inside_width("0123456789", 2, 100, 50, "0-9 の矩形は幅の外に出ないべき");
    // 空白と記号（! - . :）は幅の内側に収まる
    expect_text_inside_width("   !-.:  ", 2, 100, 50, "空白と記号の矩形は幅の外に出ないべき");
    // 未定義の文字（小文字と ?）を混ぜても、描く矩形は幅の内側に収まる
    expect_text_inside_width("a?B9-", 3, 100, 50, "未定義の文字を含む矩形は幅の外に出ないべき");

    // 空文字は幅0で、矩形を作らない
    check(text_pixel_width("", 3) == 0, "空文字の幅は0であるべき（描画領域）");
    check(bitmap_text_rects("", 3, 100, 50).empty(), "空文字は矩形を作らないべき");
    expect_text_inside_width("", 3, 100, 50, "空文字の矩形は幅の外に出ないべき");

    // 1文字（A と 8）は幅 5 * pixel_size で、矩形はその内側に収まる
    check(text_pixel_width("A", 2) == 10, "1文字 A を pixel_size=2 で描く幅は10であるべき");
    expect_text_inside_width("A", 2, 100, 50, "1文字 A の矩形は幅の外に出ないべき");
    expect_text_inside_width("8", 4, 100, 50, "1文字 8 の矩形は幅の外に出ないべき");

    // 長い文字列（幅が400を超える）でも、すべての矩形は幅の内側に収まる
    const std::string long_text = "THE QUICK BROWN FOX 0123456789 -.!:ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ";
    check(text_pixel_width(long_text, 2) > 400, "長い文字列の幅は400を超えるべき");
    expect_text_inside_width(long_text, 2, 100, 50, "長い文字列の矩形は幅の外に出ないべき");

    return 0;
}
