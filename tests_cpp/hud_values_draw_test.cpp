#include "bitmap_font.hpp"
#include "hud_layout.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

using kadoka::tetris::view::bitmap_font_glyph;
using kadoka::tetris::view::bitmap_text_rects;
using kadoka::tetris::view::BitmapGlyph;
using kadoka::tetris::view::kBitmapGlyphHeight;
using kadoka::tetris::view::kBitmapGlyphWidth;
using kadoka::tetris::view::level_field_rect;
using kadoka::tetris::view::lines_bar_rects;
using kadoka::tetris::view::PixelRect;
using kadoka::tetris::view::score_digit_rects;
using kadoka::tetris::view::score_field_rect;
using kadoka::tetris::view::text_pixel_width;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

// {
//   責務: [sorted_rects: 矩形の一覧を位置と大きさの順に並べ替えた写しを返す]
//   処理: [1: 一覧を写す 2: x・y・width・height の順に比べて並べる]
//   引数: [rects: 並べ替える矩形の一覧]
//   戻り値: [並べ替えた矩形の一覧]
//   副作用: [なし]
//   エラー: [なし]
// }
std::vector<PixelRect> sorted_rects(std::vector<PixelRect> rects) {
    std::sort(rects.begin(), rects.end(), [](const PixelRect& a, const PixelRect& b) {
        return std::tie(a.x, a.y, a.width, a.height) < std::tie(b.x, b.y, b.width, b.height);
    });
    return rects;
}

// {
//   責務: [same_rects: 二つの矩形の一覧が順番によらず同じ矩形を含むかを確かめる]
//   処理: [1: 両方を並べ替える 2: 個数を比べる 3: 順に各矩形の4つの値を比べる]
//   引数: [actual: 実際の一覧 / expected: 期待する一覧]
//   戻り値: [一致すれば true]
//   副作用: [なし]
//   エラー: [なし]
// }
bool same_rects(const std::vector<PixelRect>& actual, const std::vector<PixelRect>& expected) {
    const std::vector<PixelRect> a = sorted_rects(actual);
    const std::vector<PixelRect> e = sorted_rects(expected);
    if (a.size() != e.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].x != e[i].x || a[i].y != e[i].y || a[i].width != e[i].width || a[i].height != e[i].height) {
            return false;
        }
    }
    return true;
}

// {
//   責務: [inside: 矩形が外枠の内側に収まるかを求める]
//   処理: [1: 矩形の左上が外枠の左上以上か調べる 2: 矩形の右下が外枠の右下以下か調べる]
//   引数: [r: 調べる矩形 / outer: 外枠の矩形]
//   戻り値: [収まれば true]
//   副作用: [なし]
//   エラー: [なし]
// }
bool inside(const PixelRect& r, const PixelRect& outer) {
    return r.x >= outer.x && r.y >= outer.y && r.x + r.width <= outer.x + outer.width &&
           r.y + r.height <= outer.y + outer.height;
}

// {
//   責務: [all_inside: 矩形の一覧がすべて外枠の内側に収まるかを求める]
//   処理: [1: 各矩形について inside を呼ぶ 2: 一つでも外れれば false を返す]
//   引数: [rects: 調べる矩形の一覧 / outer: 外枠の矩形]
//   戻り値: [すべて収まれば true]
//   副作用: [なし]
//   エラー: [なし]
// }
bool all_inside(const std::vector<PixelRect>& rects, const PixelRect& outer) {
    for (const PixelRect& r : rects) {
        if (!inside(r, outer)) {
            return false;
        }
    }
    return true;
}

// {
//   責務: [expected_text_rects: 文字列を5x7字形で描いたときの点灯画素の期待値を、字形の定義から直接作る]
//   処理: [1: 各文字を左から送り幅（字形幅 + 字間）ずつ置く 2: 字形の '1' の画素ごとに pixel_size 四方の矩形を作る]
//   引数: [text: 描く文字列 / pixel_size: 1画素の一辺 / origin_x・origin_y: 文字列の左上]
//   戻り値: [期待する点灯画素の矩形の一覧]
//   副作用: [なし]
//   エラー: [なし]
// }
std::vector<PixelRect> expected_text_rects(const std::string& text, int pixel_size, int origin_x, int origin_y) {
    std::vector<PixelRect> rects;
    const int advance = static_cast<int>(kBitmapGlyphWidth + 1) * pixel_size;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::optional<BitmapGlyph> glyph = bitmap_font_glyph(text[i]);
        if (!glyph.has_value()) {
            continue;
        }
        const int glyph_x = origin_x + static_cast<int>(i) * advance;
        for (std::size_t row = 0; row < kBitmapGlyphHeight; ++row) {
            for (std::size_t col = 0; col < kBitmapGlyphWidth; ++col) {
                if (glyph->rows[row][col] == '1') {
                    rects.push_back(PixelRect{glyph_x + static_cast<int>(col) * pixel_size,
                                              origin_y + static_cast<int>(row) * pixel_size, pixel_size, pixel_size});
                }
            }
        }
    }
    return rects;
}

// {
//   責務: [expected_digit_at: 1桁の数字を、欄の指定した桁の位置に7セグメントで描いたときの期待値を作る]
//   処理: [1: 数字を1桁の得点として score_digit_rects へ渡す 2: 欄の左から数えた桁の位置 slot_index に応じて x をずらす]
//   引数: [digit: 0〜9 の数字 / slot_index: 欄の左から数えた桁の位置（0 が最も左） / digit_size: 数字の基準の大きさ / origin_x・origin_y: 欄の左上]
//   戻り値: [その桁に描く矩形の一覧]
//   副作用: [なし]
//   エラー: [なし]
// }
std::vector<PixelRect> expected_digit_at(int digit, int slot_index, int digit_size, int origin_x, int origin_y) {
    // 1桁ぶんの送りは「幅 + 桁の間隔」= 3 * digit_size
    const int slot_width = 3 * digit_size;
    return score_digit_rects(digit, 1, digit_size, origin_x + slot_index * slot_width, origin_y);
}

// {
//   責務: [check_score_1200: 得点 1200 が得点欄の正しい桁に描かれることを確かめる]
//   処理: [1: 6桁の欄に 1200 を描く 2: 下の桁から 0・0・2・1 の並びを期待値として組む 3: 矩形が一致し、欄の内側に収まることを確かめる 4: 点灯数 19（0:6 + 0:6 + 2:5 + 1:2）を確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
//   エラー: [なし]
// }
void check_score_1200() {
    const int digit_size = 4;
    const int digit_count = 6;
    const int origin_x = 10;
    const int origin_y = 20;

    const std::vector<PixelRect> actual = score_digit_rects(1200, digit_count, digit_size, origin_x, origin_y);
    const PixelRect field = score_field_rect(origin_x, origin_y, digit_size, digit_count);

    // 6桁の欄では左から 空・空・1・2・0・0 の並び。1200 は左から index 2〜5 に置かれる
    std::vector<PixelRect> expected;
    const std::vector<PixelRect> d1 = expected_digit_at(1, 2, digit_size, origin_x, origin_y);
    const std::vector<PixelRect> d2 = expected_digit_at(2, 3, digit_size, origin_x, origin_y);
    const std::vector<PixelRect> d0 = expected_digit_at(0, 4, digit_size, origin_x, origin_y);
    const std::vector<PixelRect> d0b = expected_digit_at(0, 5, digit_size, origin_x, origin_y);
    for (const auto* part : {&d0, &d0b, &d2, &d1}) {
        expected.insert(expected.end(), part->begin(), part->end());
    }

    check(actual.size() == 19, "得点 1200 の点灯セグメント数は 19 であるべき");
    check(same_rects(actual, expected), "得点 1200 の描画が 1200 の桁配置と一致するべき");
    check(all_inside(actual, field), "得点 1200 の図形は得点欄の内側に収まるべき");
}

// {
//   責務: [check_lines_10: 残ライン 10 がバーとして5列で折り返して描かれることを確かめる]
//   処理: [1: 残ライン 10 で lines_bar_rects を呼ぶ 2: 期待する10個の位置（5列折り返し）を組む 3: 一致することを確かめる 4: 残ライン 0 では何も描かないことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
//   エラー: [なし]
// }
void check_lines_10() {
    const int cell_size = 6;
    const int origin_x = 100;
    const int origin_y = 200;
    const int columns = 5;

    const std::vector<PixelRect> actual = [&] {
        const std::vector<kadoka::tetris::view::CellRect> cells =
            lines_bar_rects(10, cell_size, origin_x, origin_y, columns);
        std::vector<PixelRect> rects;
        for (const auto& c : cells) {
            rects.push_back(PixelRect{c.x, c.y, c.size, c.size});
        }
        return rects;
    }();

    // 残ライン i 番目は、行 i / 5、列 i % 5 に置く
    std::vector<PixelRect> expected;
    for (int i = 0; i < 10; ++i) {
        expected.push_back(PixelRect{origin_x + (i % columns) * cell_size, origin_y + (i / columns) * cell_size,
                                     cell_size, cell_size});
    }
    check(same_rects(actual, expected), "残ライン 10 のバーが期待する位置に並ぶべき");

    const auto zero = lines_bar_rects(0, cell_size, origin_x, origin_y, columns);
    check(zero.empty(), "残ライン 0 のときはバーを描かないべき");
}

// {
//   責務: [check_level_2: レベル 2 が、レベル欄の右端の桁に描かれることを確かめる]
//   処理: [1: 2桁のレベル欄に 2 を描く 2: 右端の桁（slot 0）に数字 2 の期待値を組む 3: 一致し欄の内側に収まることを確かめる 4: 数字 2 の点灯数 5 を確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
//   エラー: [なし]
// }
void check_level_2() {
    const int digit_size = 4;
    const int digit_count = 2;
    const int origin_x = 30;
    const int origin_y = 60;

    const PixelRect field = level_field_rect(origin_x, origin_y, digit_size, digit_count);
    const std::vector<PixelRect> actual = score_digit_rects(2, digit_count, digit_size, origin_x, origin_y);

    // 2桁の欄では、1桁のレベル 2 は右端（左から index 1）に描かれる
    const std::vector<PixelRect> expected = expected_digit_at(2, 1, digit_size, origin_x, origin_y);

    check(actual.size() == 5, "レベル 2 の点灯セグメント数は 5 であるべき");
    check(same_rects(actual, expected), "レベル 2 の描画が右端の桁の位置に一致するべき");
    check(all_inside(actual, field), "レベル 2 の図形はレベル欄の内側に収まるべき");
}

// {
//   責務: [check_text_values: 得点・残ライン・レベルの数字の文字列が、5x7字形の画素どおりに描かれることを確かめる]
//   処理: [1: "1200"・"10"・"2" を1画素で bitmap_text_rects へ渡す 2: 字形の定義から作った期待値と比べる 3: 文字列の幅が期待どおりか確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
//   エラー: [なし]
// }
void check_text_values() {
    const std::vector<std::string> texts = {"1200", "10", "2"};
    const std::vector<int> widths = {23, 11, 5};

    for (std::size_t i = 0; i < texts.size(); ++i) {
        const std::vector<PixelRect> actual = bitmap_text_rects(texts[i], 1, 0, 0);
        const std::vector<PixelRect> expected = expected_text_rects(texts[i], 1, 0, 0);
        check(same_rects(actual, expected), "数字の文字列の点灯画素が字形の定義と一致するべき");
        check(text_pixel_width(texts[i], 1) == widths[i], "数字の文字列の幅が期待どおりであるべき");
    }
}

} // namespace

// {
//   責務: [main: 得点・残ライン・レベルの値が、描画の矩形と文字列に正しく出ることを確かめるテストを実行する]
//   処理: [1: 得点 1200 の検査 2: 残ライン 10 の検査 3: レベル 2 の検査 4: 数字の文字列の検査 5: すべて通れば成功を表示する]
//   引数: [なし]
//   戻り値: [0 は成功。失敗時は検査関数が終了する]
//   副作用: [成功時に標準出力へ結果を表示する]
//   エラー: [検査が失敗したとき標準エラーへ出力して非0で終了する]
// }
int main() {
    check_score_1200();
    check_lines_10();
    check_level_2();
    check_text_values();
    std::printf("hud_values_draw_test: OK\n");
    return 0;
}
