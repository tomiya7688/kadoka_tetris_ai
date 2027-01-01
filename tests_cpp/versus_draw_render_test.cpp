#include "bitmap_font.hpp"
#include "hud_layout.hpp"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using kadoka::tetris::view::bitmap_text_rects;
using kadoka::tetris::view::PixelRect;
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

// inner が outer の内側に収まるかを返す
bool contains(const PixelRect& outer, const PixelRect& inner) {
    return inner.x >= outer.x && inner.y >= outer.y && inner.x + inner.width <= outer.x + outer.width &&
           inner.y + inner.height <= outer.y + outer.height;
}

// {
//   責務: [test_draw_label_returns_draw: 引き分けで決着したとき versus_draw_label が DRAW を返すことを確かめる]
//   処理: [1: status_is_draw が真で simultaneous_loss が偽のとき、返り値が "DRAW" であることを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗したとき標準エラーへ出力して終了する]
// }
void test_draw_label_returns_draw() {
    check(versus_draw_label(true, false) == "DRAW", "引き分けの表示は DRAW であるべき");
}

// {
//   責務: [test_draw_text_is_drawn_inside_width: DRAW の文字が描画領域の幅の内側に収まる矩形になることを確かめる]
//   処理: [1: versus_draw_label の文字列を pixel_size=3 で幅と高さの領域に置く 2: bitmap_text_rects の全矩形が領域の内側かを確認する 3: 点灯矩形が1つ以上あることを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗したとき標準エラーへ出力して終了する]
// }
void test_draw_text_is_drawn_inside_width() {
    const std::string label = versus_draw_label(true, false);
    const int pixel_size = 3;
    const int origin_x = 100;
    const int origin_y = 50;
    // 文字列の幅は 4文字ぶん（23 * pixel_size = 69）、高さは 7 * pixel_size
    const PixelRect area{origin_x, origin_y, text_pixel_width(label, pixel_size), 7 * pixel_size};
    check(area.width == 69 && area.height == 21, "DRAW の描画領域は 69x21 であるべき");

    const std::vector<PixelRect> rects = bitmap_text_rects(label, pixel_size, origin_x, origin_y);
    check(!rects.empty(), "DRAW の点灯矩形は1つ以上あるべき");
    for (const PixelRect& rect : rects) {
        check(contains(area, rect), "DRAW の点灯矩形は描画領域の内側に収まるべき");
    }
}

// {
//   責務: [test_draw_is_hidden_when_not_draw_or_simultaneous_loss: 引き分けでない・同時敗北のときは DRAW を出さないことを確かめる]
//   処理: [1: status_is_draw が偽なら空文字であることを確認する 2: 同時敗北なら空文字であることを確認する 3: 空文字のときは描く矩形が無いことを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗したとき標準エラーへ出力して終了する]
// }
void test_draw_is_hidden_when_not_draw_or_simultaneous_loss() {
    check(versus_draw_label(false, false).empty(), "引き分けでなければ DRAW を出さないべき");
    check(versus_draw_label(true, true).empty(), "同時敗北なら DRAW を出さないべき");
    check(bitmap_text_rects(versus_draw_label(false, false), 3, 100, 50).empty(),
          "空文字の表示は矩形を作らないべき");
}

// {
//   責務: [test_draw_differs_from_winner_label: DRAW の文言が勝者表示（P0 WIN・P1 WIN）と異なることを確かめる]
//   処理: [1: DRAW の文字列が P0 WIN と P1 WIN のどちらとも異なることを確認する 2: 勝者表示の文字列が DRAW を含まないことを確認する 3: 勝者表示が描く矩形も描画領域の内側に収まることを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗したとき標準エラーへ出力して終了する]
// }
void test_draw_differs_from_winner_label() {
    const std::string draw = versus_draw_label(true, false);
    const std::string win0 = versus_winner_label(0);
    const std::string win1 = versus_winner_label(1);
    check(win0 == "P0 WIN" && win1 == "P1 WIN", "勝者表示は P0 WIN と P1 WIN であるべき");
    check(draw != win0 && draw != win1, "DRAW は勝者表示と異なるべき");
    check(win0.find("DRAW") == std::string::npos && win1.find("DRAW") == std::string::npos,
          "勝者表示は DRAW を含まないべき");

    // 勝者表示の文字列も同じ方法で描画領域の内側に収まる
    const int pixel_size = 3;
    const PixelRect area{100, 50, text_pixel_width(win0, pixel_size), 7 * pixel_size};
    for (const PixelRect& rect : bitmap_text_rects(win0, pixel_size, 100, 50)) {
        check(contains(area, rect), "P0 WIN の点灯矩形は描画領域の内側に収まるべき");
    }
}

} // namespace

// {
//   責務: [main: 対戦の DRAW 表示が描画要素として作られることを確かめるテストを順に実行する]
//   処理: [1: DRAW の表示文字列を確認する 2: DRAW の矩形が描画領域に収まることを確認する 3: 表示しない場合を確認する 4: 勝者表示との文言の違いを確認する]
//   引数: [なし]
//   戻り値: [全検査が通れば0、失敗時は非0]
//   副作用: [失敗時に標準エラーへ出力する]
// }
int main() {
    test_draw_label_returns_draw();
    test_draw_text_is_drawn_inside_width();
    test_draw_is_hidden_when_not_draw_or_simultaneous_loss();
    test_draw_differs_from_winner_label();
    return 0;
}
