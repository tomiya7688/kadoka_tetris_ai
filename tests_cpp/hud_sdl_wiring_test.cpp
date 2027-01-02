#include "bitmap_font.hpp"
#include "hud_layout.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

using kadoka::tetris::view::bitmap_font_glyph;
using kadoka::tetris::view::bitmap_text_rects;
using kadoka::tetris::view::BitmapGlyph;
using kadoka::tetris::view::CellRect;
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
//   責務: [HudLayout: 得点・レベル・残ライン数の欄の位置と寸法を保持する]
//   フィールド: [hud_x: 欄の左端（ピクセル） / score_y・level_y・lines_y: 各欄の上端（ピクセル） / score_digit_size・cell_size: 数字の基準の大きさと残ライン数の1マスの一辺（ピクセル） / score_digits・level_digits: 得点とレベルの桁数]
//   処理: [値を保持するだけで、計算は行わない]
//   補足: [main_sdl.cpp の HUD の配置と同じ値を写す。SDL に依存しない]
// }
struct HudLayout {
    int hud_x{};
    int score_y{};
    int level_y{};
    int lines_y{};
    int score_digit_size{};
    int score_digits{};
    int level_digits{};
    int cell_size{};
};

// {
//   責務: [make_hud_layout: main_sdl.cpp と同じ手順で HUD の欄を上から順に並べた位置を求める]
//   処理: [1: 得点の欄を上端に置く 2: レベルの欄を得点の欄の高さと1マス分の間隔で下へ置く 3: 残ライン数をレベルの欄の下へ同じ間隔で置く]
//   引数: [なし]
//   戻り値: [HUD の欄の位置]
//   副作用: [なし]
//   エラー: [なし]
//   補足: [寸法は main_sdl.cpp の値（セル20px、数字の大きさ10px、得点7桁、レベル3桁）を写す]
// }
HudLayout make_hud_layout() {
    HudLayout layout;
    layout.cell_size = 20;
    layout.hud_x = 560;
    layout.score_y = 40;
    layout.score_digit_size = layout.cell_size / 2;
    layout.score_digits = 7;
    layout.level_digits = 3;
    layout.level_y = layout.score_y +
                     score_field_rect(layout.hud_x, layout.score_y, layout.score_digit_size, layout.score_digits).height +
                     layout.cell_size;
    layout.lines_y = layout.level_y +
                     level_field_rect(layout.hud_x, layout.level_y, layout.score_digit_size, layout.level_digits).height +
                     layout.cell_size;
    return layout;
}

// {
//   責務: [DrawCall: 描画呼出し1件ぶん（描いた欄の名前と矩形）を記録する]
//   フィールド: [target: 描いた欄の名前（"score"・"level"・"lines"） / rect: 塗りつぶした矩形]
//   処理: [記録を保持するだけで、計算は行わない]
//   補足: [SDL_RenderFillRect の代わりに呼出しの内容を残すために使う]
// }
struct DrawCall {
    std::string target;
    PixelRect rect;
};

// {
//   責務: [same_rect: 二つの矩形の4つの値が等しいかを求める]
//   処理: [x・y・width・height を順に比べる]
//   引数: [a・b: 比べる矩形]
//   戻り値: [4つの値がすべて等しければ true]
//   副作用: [なし]
//   エラー: [なし]
// }
bool same_rect(const PixelRect& a, const PixelRect& b) {
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

// {
//   責務: [same_sequence: 二つの矩形の一覧が、同じ順番で同じ矩形を並べているかを求める]
//   処理: [1: 個数を比べる 2: 先頭から順に same_rect で比べる]
//   引数: [actual: 実際の一覧 / expected: 期待する一覧]
//   戻り値: [順番も含めて一致すれば true]
//   副作用: [なし]
//   エラー: [なし]
// }
bool same_sequence(const std::vector<PixelRect>& actual, const std::vector<PixelRect>& expected) {
    if (actual.size() != expected.size()) {
        return false;
    }
    for (std::size_t i = 0; i < actual.size(); ++i) {
        if (!same_rect(actual[i], expected[i])) {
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
//   責務: [draw_hud_calls: 得点・レベル・残ライン数の値を、main_sdl.cpp と同じ順と引数で描画の関数へ渡し、呼出しの記録を返す]
//   処理: [1: 得点を 9999999 で丸めて score_digit_rects へ渡す 2: レベルを 999 で丸めて score_digit_rects へ渡す 3: 残ライン数を lines_bar_rects へ渡す（1行10個） 4: 返った矩形を順に記録する]
//   引数: [layout: 欄の位置 / score: 得点 / level: レベル / lines: 累計の消去行数]
//   戻り値: [描画呼出しの記録（欄名と矩形）を得点・レベル・残ライン数の順に並べた一覧]
//   副作用: [なし]
//   エラー: [各描画の関数が不正な引数で std::invalid_argument を投げたときは、そのまま伝播する]
//   補足: [丸めの上限は main_sdl.cpp の値を写す。残ライン数の矩形は main_sdl.cpp と同じく1辺を1ピクセル短くする]
// }
std::vector<DrawCall> draw_hud_calls(const HudLayout& layout, std::int64_t score, std::int64_t level,
                                     std::int64_t lines) {
    std::vector<DrawCall> calls;

    const int shown_score = static_cast<int>(std::min<std::int64_t>(score, 9999999));
    for (const PixelRect& digit :
         score_digit_rects(shown_score, layout.score_digits, layout.score_digit_size, layout.hud_x, layout.score_y)) {
        calls.push_back(DrawCall{"score", digit});
    }

    const int shown_level = static_cast<int>(std::min<std::int64_t>(level, 999));
    for (const PixelRect& digit :
         score_digit_rects(shown_level, layout.level_digits, layout.score_digit_size, layout.hud_x, layout.level_y)) {
        calls.push_back(DrawCall{"level", digit});
    }

    for (const CellRect& cell :
         lines_bar_rects(static_cast<int>(std::min<std::int64_t>(lines, 1000000)), layout.cell_size, layout.hud_x,
                         layout.lines_y, 10)) {
        calls.push_back(DrawCall{"lines", PixelRect{cell.x, cell.y, cell.size - 1, cell.size - 1}});
    }
    return calls;
}

// {
//   責務: [rects_of: 呼出しの記録から、指定した欄の矩形だけを順番どおりに取り出す]
//   処理: [1: 記録を先頭から見る 2: 欄名が一致するものの矩形を追加する]
//   引数: [calls: 描画呼出しの記録 / target: 欄の名前]
//   戻り値: [その欄に描かれた矩形の一覧]
//   副作用: [なし]
//   エラー: [なし]
// }
std::vector<PixelRect> rects_of(const std::vector<DrawCall>& calls, const std::string& target) {
    std::vector<PixelRect> rects;
    for (const DrawCall& call : calls) {
        if (call.target == target) {
            rects.push_back(call.rect);
        }
    }
    return rects;
}

// {
//   責務: [lit_pixels: 文字列の各字形で点灯している画素の合計を求める]
//   処理: [1: 各文字の字形を bitmap_font_glyph で引く 2: 定義されている文字について '1' の個数を数える 3: 合計を返す]
//   引数: [text: 数字などの文字列]
//   戻り値: [点灯画素の合計。未定義の文字は 0 として数える]
//   副作用: [なし]
//   エラー: [なし]
// }
std::size_t lit_pixels(const std::string& text) {
    std::size_t total = 0;
    for (const char c : text) {
        const std::optional<BitmapGlyph> glyph = bitmap_font_glyph(c);
        if (!glyph.has_value()) {
            continue;
        }
        for (std::size_t row = 0; row < kBitmapGlyphHeight; ++row) {
            for (std::size_t col = 0; col < kBitmapGlyphWidth; ++col) {
                if (glyph->rows[row][col] == '1') {
                    ++total;
                }
            }
        }
    }
    return total;
}

// {
//   責務: [value_text_rects: 数値を10進の文字列にして、5x7字形の点灯画素の矩形へ変換する]
//   処理: [1: std::to_string で値を文字列にする 2: bitmap_text_rects へ画素1つ分の大きさで渡す]
//   引数: [value: 表示する数値 / origin_x・origin_y: 文字列の左上（ピクセル）]
//   戻り値: [点灯画素の矩形の一覧]
//   副作用: [なし]
//   エラー: [なし]
// }
std::vector<PixelRect> value_text_rects(std::int64_t value, int origin_x, int origin_y) {
    return bitmap_text_rects(std::to_string(value), 1, origin_x, origin_y);
}

// {
//   責務: [check_score_wiring: 得点 1200 の値が、得点の欄の描画呼出しまで正しく渡ることを確かめる]
//   処理: [1: 描画呼出しの得点の矩形が score_digit_rects の直接の結果と順番どおり一致するか調べる 2: 点灯数 19 と欄の内側に収まることを確かめる 3: 数字の文字列 "1200" の画素数と幅を確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
//   エラー: [なし]
// }
void check_score_wiring() {
    const HudLayout layout = make_hud_layout();
    const std::vector<DrawCall> calls = draw_hud_calls(layout, 1200, 0, 0);
    const std::vector<PixelRect> score_rects = rects_of(calls, "score");

    const std::vector<PixelRect> expected =
        score_digit_rects(1200, layout.score_digits, layout.score_digit_size, layout.hud_x, layout.score_y);
    const PixelRect field = score_field_rect(layout.hud_x, layout.score_y, layout.score_digit_size, layout.score_digits);

    check(score_rects.size() == 19, "描画呼出しの得点 1200 の点灯数は 19 であるべき");
    check(same_sequence(score_rects, expected), "得点の描画呼出しは score_digit_rects の結果を順番どおり渡すべき");
    check(all_inside(score_rects, field), "得点の描画呼出しは得点欄の内側に収まるべき");

    // 文字列 "1200" は 4 文字、幅は 4 * 6 - 1 = 23 画素
    const std::vector<PixelRect> text = value_text_rects(1200, 0, 0);
    check(text.size() == lit_pixels("1200"), "数字の文字列 \"1200\" の点灯画素数は字形の合計と一致するべき");
    check(text_pixel_width("1200", 1) == 23, "数字の文字列 \"1200\" の幅は 23 画素であるべき");
}

// {
//   責務: [check_level_and_lines: レベル 12 と残ライン数 10 が、それぞれの欄の描画呼出しまで正しく渡ることを確かめる]
//   処理: [1: レベル 12 の描画呼出しが3桁の欄の期待値と一致し、欄の内側に収まるか調べる 2: 残ライン 10 が1行10個の正方形として期待する位置に並ぶか調べる 3: 残ライン 0 では描かないことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
//   エラー: [なし]
// }
void check_level_and_lines() {
    const HudLayout layout = make_hud_layout();

    const std::vector<DrawCall> calls = draw_hud_calls(layout, 0, 12, 10);
    const std::vector<PixelRect> level_rects = rects_of(calls, "level");
    const std::vector<PixelRect> level_expected =
        score_digit_rects(12, layout.level_digits, layout.score_digit_size, layout.hud_x, layout.level_y);
    const PixelRect level_field = level_field_rect(layout.hud_x, layout.level_y, layout.score_digit_size, layout.level_digits);
    check(same_sequence(level_rects, level_expected), "レベルの描画呼出しは score_digit_rects の結果を順番どおり渡すべき");
    check(all_inside(level_rects, level_field), "レベルの描画呼出しはレベル欄の内側に収まるべき");

    // 残ライン 10 は 1 行 10 個（main_sdl.cpp と同じ列数）なので、10 列 1 行の範囲に 10 個並ぶ。先頭は欄の左上
    const std::vector<PixelRect> lines_rects = rects_of(calls, "lines");
    check(lines_rects.size() == 10, "残ライン 10 の描画呼出しは 10 個であるべき");
    check(lines_rects.front().x == layout.hud_x && lines_rects.front().y == layout.lines_y,
          "残ライン 10 の先頭の正方形は残ライン欄の左上に置くべき");
    const PixelRect lines_box{layout.hud_x, layout.lines_y, 10 * layout.cell_size, layout.cell_size};
    check(all_inside(lines_rects, lines_box), "残ライン 10 の描画呼出しは 10 列 1 行の範囲に収まるべき");

    const std::vector<DrawCall> zero_calls = draw_hud_calls(layout, 0, 0, 0);
    check(rects_of(zero_calls, "lines").empty(), "残ライン 0 のときは残ライン欄の描画呼出しを行わないべき");
}

// {
//   責務: [check_clamp_and_order: 表示の上限で丸めた値が渡ることと、欄が上から順に並ぶことを確かめる]
//   処理: [1: 得点 12345678 が 9999999 として渡るか調べる 2: レベル 1234 が 999 として渡るか調べる 3: 丸めた数字の文字列の幅を確かめる 4: 得点欄・レベル欄・残ライン欄が重ならず上から並ぶか調べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
//   エラー: [なし]
// }
void check_clamp_and_order() {
    const HudLayout layout = make_hud_layout();

    const std::vector<DrawCall> calls = draw_hud_calls(layout, 12345678, 1234, 0);
    const std::vector<PixelRect> score_expected =
        score_digit_rects(9999999, layout.score_digits, layout.score_digit_size, layout.hud_x, layout.score_y);
    check(same_sequence(rects_of(calls, "score"), score_expected), "得点は 9999999 に丸めて描画呼出しへ渡すべき");
    check(text_pixel_width("9999999", 1) == 41, "丸めた得点の文字列 \"9999999\" の幅は 41 画素であるべき");

    const std::vector<PixelRect> level_expected =
        score_digit_rects(999, layout.level_digits, layout.score_digit_size, layout.hud_x, layout.level_y);
    check(same_sequence(rects_of(calls, "level"), level_expected), "レベルは 999 に丸めて描画呼出しへ渡すべき");

    // 欄は上から、得点・レベル・残ライン数の順に重ならず並ぶ
    const PixelRect score_field = score_field_rect(layout.hud_x, layout.score_y, layout.score_digit_size, layout.score_digits);
    const PixelRect level_field = level_field_rect(layout.hud_x, layout.level_y, layout.score_digit_size, layout.level_digits);
    check(score_field.y + score_field.height <= layout.level_y, "得点欄はレベル欄より上に収まるべき");
    check(level_field.y + level_field.height <= layout.lines_y, "レベル欄は残ライン欄より上に収まるべき");

    // 呼出しの順は得点、レベル、残ライン数の順であるべき
    std::size_t last_rank = 0;
    for (const DrawCall& call : calls) {
        const std::size_t rank = call.target == "score" ? 0 : (call.target == "level" ? 1 : 2);
        check(rank >= last_rank, "描画呼出しは得点、レベル、残ライン数の順に並ぶべき");
        last_rank = rank;
    }
}

} // namespace

// {
//   責務: [main: HUD の値（得点・レベル・残ライン数）が SDL の描画呼出しの直前まで正しく渡ることを確かめるテストを実行する]
//   処理: [1: 得点 1200 の配線を検査 2: レベル 12 と残ライン 10 の配線を検査 3: 上限での丸めと欄の並びを検査 4: すべて通れば成功を表示する]
//   引数: [なし]
//   戻り値: [0 は成功。失敗時は検査関数が終了する]
//   副作用: [成功時に標準出力へ結果を表示する。SDL の描画は行わない]
//   エラー: [検査が失敗したとき標準エラーへ出力して非0で終了する]
// }
int main() {
    check_score_wiring();
    check_level_and_lines();
    check_clamp_and_order();
    std::printf("hud_sdl_wiring_test: OK\n");
    return 0;
}
