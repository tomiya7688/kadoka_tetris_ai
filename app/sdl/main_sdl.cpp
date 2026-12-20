// SDL2 の最小ウィンドウのサンプル。
// 640x480 のウィンドウを開き、SDL_QUIT を受けるか --frames N で指定したフレーム数を描画すると終了する。

#include <SDL.h>

#include "board_layout.hpp"
#include "kadoka/tetris/game_state.hpp"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

/*
{
  "責務": "コマンドライン引数 --frames N を解析し、描画するフレーム数の上限を決める",
  "処理": [
    "引数列を先頭から走査し、--frames の次の要素を十進整数として読む",
    "--frames が無ければ上限なし（0 を返す）として扱う",
    "値が整数として解釈できない、または 1 以上でない場合はエラーにする"
  ],
  "引数": {
    "argc": "引数の個数",
    "argv": "引数文字列の配列（argv[0] はプログラム名）",
    "out_frames": "解析結果の上限フレーム数を書き込む先（0 は上限なし）"
  },
  "戻り値": "解析に成功したら true、不正な指定なら false",
  "エラー": "--frames の値が欠けている、整数でない、または 1 未満の場合は false を返し、標準エラーに理由を出す",
  "補足": "上限を指定しない場合は out_frames に 0 を入れ、SDL_QUIT まで動かす"
}
*/
static bool parse_frame_limit(int argc, char* argv[], std::int64_t* out_frames) {
    // 上限なし（SDL_QUIT まで動く）を既定値にする
    *out_frames = 0;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") != 0) {
            continue;
        }

        // --frames の直後に値が無い場合はエラー
        if (i + 1 >= argc) {
            std::fprintf(stderr, "--frames には値が必要です\n");
            return false;
        }

        // 数値への変換を検査するため errno とエンドポインタを確認する
        char* end = nullptr;
        errno = 0;
        const long long parsed = std::strtoll(argv[i + 1], &end, 10);
        const bool is_number = (end != argv[i + 1]) && (*end == '\0') && (errno == 0);
        if (!is_number || parsed < 1) {
            std::fprintf(stderr, "--frames の値が不正です: %s\n", argv[i + 1]);
            return false;
        }

        *out_frames = static_cast<std::int64_t>(parsed);
        return true;
    }

    return true;
}

/*
{
  "責務": "SDL の初期化、ウィンドウとレンダラの作成、描画ループの実行、後始末までを行う",
  "処理": [
    "SDL_Init(SDL_INIT_VIDEO) で映像系を初期化する",
    "640x480 のウィンドウとレンダラを作成する",
    "イベントを処理し、SDL_QUIT か指定フレーム数に達するまで画面を黒でクリアして表示する",
    "作成したレンダラ・ウィンドウを破棄し、SDL_Quit を呼ぶ"
  ],
  "引数": {
    "argc": "引数の個数",
    "argv": "引数文字列の配列"
  },
  "戻り値": "成功時 0、SDL_Init 失敗・ウィンドウ作成失敗・引数不正時は非 0",
  "エラー": "SDL_Init や SDL_CreateWindow 等が失敗した場合は SDL_GetError の内容を標準エラーに出して 1 を返す",
  "補足": "スモークテスト用に --frames N を指定すると N フレーム描画後に正常終了する"
}
*/
int main(int argc, char* argv[]) {
    // 引数を解析し、不正なら非 0 で終了する
    std::int64_t frame_limit = 0;
    if (!parse_frame_limit(argc, argv, &frame_limit)) {
        return 2;
    }

    // 映像系のみを初期化する
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init に失敗しました: %s\n", SDL_GetError());
        return 1;
    }

    // 640x480 のウィンドウを作成する
    SDL_Window* window = SDL_CreateWindow(
        "kadoka tetris ai",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        640,
        480,
        SDL_WINDOW_SHOWN);
    if (window == nullptr) {
        std::fprintf(stderr, "SDL_CreateWindow に失敗しました: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    // 描画用のレンダラを作成する
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (renderer == nullptr) {
        // ハードウェアアクセラレーションが使えない環境向けにソフトウェア描画で再試行する
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer == nullptr) {
        std::fprintf(stderr, "SDL_CreateRenderer に失敗しました: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // 描画ループ。SDL_QUIT を受けるか、指定フレーム数に達したら抜ける
    bool running = true;
    std::int64_t frames_drawn = 0;

    // 表示用の盤面を作る。穴の位置をずらしたガベージ行を3段積み、盤面の描画を確かめられるようにする
    kadoka::tetris::GameState game(1);
    (void)game.add_garbage({0});
    (void)game.add_garbage({4});
    (void)game.add_garbage({9});
    const int cell_size = 20;
    const int board_x = (640 - 10 * cell_size) / 2;
    const int board_y = (480 - 20 * cell_size) / 2;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event) != 0) {
            if (event.type == SDL_QUIT) {
                running = false;
            }
        }
        if (!running) {
            break;
        }

        // 背景を黒でクリアして表示する
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);

        // 盤面の占有セルを灰色の矩形で描く（座標計算は board_layout が行う）
        SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
        for (const auto& cell : kadoka::tetris::view::board_cell_rects(game.board(), cell_size, board_x, board_y)) {
            SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
            SDL_RenderFillRect(renderer, &rect);
        }
        // 操作中のピースを青で描く（隠し行の部分は描かない）
        SDL_SetRenderDrawColor(renderer, 60, 140, 255, 255);
        for (const auto& cell : kadoka::tetris::view::piece_cell_rects(
                 game.active(), game.board().hidden_rows(), game.board().visible_height(),
                 cell_size, board_x, board_y)) {
            SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
            SDL_RenderFillRect(renderer, &rect);
        }

        // 次のピースを右側のプレビュー欄に黄色で描く
        if (!game.next_pieces().empty()) {
            SDL_SetRenderDrawColor(renderer, 255, 220, 80, 255);
            const int preview_x = board_x + 10 * cell_size + 40;
            for (const auto& cell : kadoka::tetris::view::preview_cell_rects(
                     game.next_pieces().front(), cell_size, preview_x, board_y)) {
                SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
                SDL_RenderFillRect(renderer, &rect);
            }
        }
        SDL_RenderPresent(renderer);

        ++frames_drawn;
        if (frame_limit > 0 && frames_drawn >= frame_limit) {
            break;
        }
    }

    // 作成したリソースを逆順に破棄する
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
