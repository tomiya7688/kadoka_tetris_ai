#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "hud_layout.hpp"
#include "bitmap_font.hpp"
#include "winner_text.hpp"

#include <cassert>
#include <cstdint>

namespace view = kadoka::tetris::view;

void check_surface(SDL_Surface* surface, bool drawn) {
    constexpr int left = 274, top = 226, scale = 4;
    constexpr char label[] = "DRAW";
    for (int y = 0; y < surface->h; ++y) {
        const auto* row = static_cast<const std::uint8_t*>(surface->pixels) + y * surface->pitch;
        for (int x = 0; x < surface->w; ++x) {
            const auto* pixel = row + x * 4;
            bool band = drawn && x >= left - scale && x < left + 92 + scale && y >= top - scale && y < top + 28 + scale;
            bool glyph_pixel = false;
            if (band && x >= left && y >= top && y < top + 28) {
                const int index = (x - left) / (6 * scale);
                const int column = ((x - left) / scale) % 6;
                const int row_index = (y - top) / scale;
                if (index < 4 && column < 5) {
                    const auto glyph = view::bitmap_font_glyph(label[index]);
                    assert(glyph);
                    glyph_pixel = glyph->rows[row_index][column] == '1';
                }
            }
            assert(pixel[0] == (glyph_pixel ? 255 : 0));
            assert(pixel[1] == (glyph_pixel ? 220 : 0));
            assert(pixel[2] == (band ? 0 : 255));
        }
    }
}

int main() {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
        return 1;
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, 640, 480, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    if (!renderer) {
        if (surface)
            SDL_FreeSurface(surface);
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderDrawColor(renderer, 0, 0, 255, 255);
    SDL_RenderClear(renderer);
    kadoka::tetris::sdl::draw_winner_text(renderer, "", 640, 480);
    SDL_RenderPresent(renderer);
    check_surface(surface, false);
    const std::string label = view::versus_draw_label(true, false);
    assert(label == "DRAW");
    kadoka::tetris::sdl::draw_winner_text(renderer, label, 640, 480);
    SDL_RenderPresent(renderer);
    check_surface(surface, true);
    assert(view::versus_draw_label(true, true).empty());
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    SDL_Quit();
}
