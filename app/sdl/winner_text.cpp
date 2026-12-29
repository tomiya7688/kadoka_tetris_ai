#include "winner_text.hpp"
#include "bitmap_font.hpp"
#include "hud_layout.hpp"

#include <SDL.h>

namespace kadoka::tetris::sdl {

// {
//   責務: [draw_winner_text: 対戦の勝者の文字列を、ウィンドウの中央に5x7ビットマップの黄色い画素で描く]
//   処理: [1: 文字列が空なら何もしない 2: 1画素4ピクセルとして文字列の幅と高さ（7画素ぶん）から中央の左上を求める 3: 文字の周りに黒い帯を1画素ぶん敷く 4: bitmap_text_rects の点灯画素を黄色で塗る]
//   引数: [renderer: 描画先のレンダラ / text: 勝者の文字列（P0 WIN など）。空なら何も描かない / window_width・window_height: ウィンドウの幅と高さ（ピクセル）]
//   戻り値: [なし]
//   副作用: [レンダラの描画色を変える。描画先に文字を重ねる]
//   エラー: [なし。描画に失敗した場合は SDL の内部状態に任せる]
//   補足: [文字の矩形の計算は hud_layout の bitmap_text_rects が行う。ここでは SDL の描画だけを行う]
// }
void draw_winner_text(SDL_Renderer* renderer, const std::string& text, int window_width, int window_height) {
    // 勝者が決まらないとき（同時敗北や未決定）は文字を描かない
    if (text.empty()) {
        return;
    }
    // 1画素は4ピクセル。5x7 の字形を文字の幅と高さに広げる
    const int pixel_size = 4;
    const int text_width = kadoka::tetris::view::text_pixel_width(text, pixel_size);
    const int text_height = static_cast<int>(kadoka::tetris::view::kBitmapGlyphHeight) * pixel_size;
    const int origin_x = (window_width - text_width) / 2;
    const int origin_y = (window_height - text_height) / 2;

    // 文字が盤面の上でも読めるように、文字の周りに黒い帯を1画素ぶん敷く
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_Rect back{origin_x - pixel_size, origin_y - pixel_size, text_width + 2 * pixel_size,
                  text_height + 2 * pixel_size};
    SDL_RenderFillRect(renderer, &back);

    // 点灯した画素だけを黄色で塗る（矩形の計算は bitmap_text_rects が行う）
    SDL_SetRenderDrawColor(renderer, 255, 220, 0, 255);
    for (const auto& pixel : kadoka::tetris::view::bitmap_text_rects(text, pixel_size, origin_x, origin_y)) {
        SDL_Rect rect{pixel.x, pixel.y, pixel.width, pixel.height};
        SDL_RenderFillRect(renderer, &rect);
    }
}

} // namespace kadoka::tetris::sdl
