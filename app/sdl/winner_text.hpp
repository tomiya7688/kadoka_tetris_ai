#pragma once

#include <string>

struct SDL_Renderer;

namespace kadoka::tetris::sdl {
void draw_winner_text(SDL_Renderer* renderer, const std::string& text, int window_width, int window_height);
}
