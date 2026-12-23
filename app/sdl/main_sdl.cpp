// SDL2 の最小ウィンドウのサンプル。
// 640x480 のウィンドウを開き、SDL_QUIT を受けるか --frames N で指定したフレーム数を描画すると終了する。

#include <SDL.h>

#include "board_layout.hpp"
#include "hud_layout.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/data_paths.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/runtime/input_bindings.hpp"
#include "kadoka/tetris/runtime/input_config.hpp"
#include "kadoka/tetris/runtime/input_file_loader.hpp"

#include <cctype>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// 名前空間の別名。本ファイル内の長い完全修飾名を短くする
namespace rt = kadoka::tetris::runtime;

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
    "input.json を読み、使えれば player 0 のキー割当に使う（使えなければ既定の割当）",
    "SDL_Init(SDL_INIT_VIDEO) で映像系を初期化する",
    "640x480 のウィンドウとレンダラを作成する",
    "イベントを処理し、P キーで一時停止と再開を切り替える（停止中は advance を呼ばない）",
    "SDL_QUIT か指定フレーム数に達するまで画面を黒でクリアして表示する（ゲームオーバー時は盤面に帯を重ねる）",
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

    // input.json の設定ディレクトリを求め、読込結果を受けて player 0 の割当を決める。
    // 使えない時は既定の割当（rt::action_for_key）で続行し、失敗した時だけ理由を1行標準エラーに出す
    std::optional<rt::PlayerKeyConfig> player0_keys;
    try {
        const std::string root =
            rt::resolve_data_root(std::nullopt, false, std::string{}, std::filesystem::current_path().string());
        const rt::InputFileLoadResult loaded = rt::load_player0_key_config(rt::config_dir(root));
        if (loaded.status == rt::InputFileStatus::kLoaded) {
            player0_keys = loaded.keys;
        } else if (loaded.status == rt::InputFileStatus::kFailed) {
            std::fprintf(stderr, "%s。既定の割当を使います\n", loaded.reason.c_str());
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "input.json の場所を決められないため既定の割当を使います: %s\n", e.what());
    }

    // 映像系のみを初期化する
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init に失敗しました: %s\n", SDL_GetError());
        return 1;
    }

    // 640x480 のウィンドウを作成する
    SDL_Window* window = SDL_CreateWindow("kadoka tetris ai", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640, 480,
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
    // 一時停止中は true。P キーで切り替え、停止中は advance を呼ばず操作も受け付けない
    bool paused = false;

    // 表示用の盤面を作る。穴の位置をずらしたガベージ行を3段積み、盤面の描画を確かめられるようにする
    // 1人分の対局を HeadlessRuntime で持つ。盤面の変更は必ずこの経路を通す
    // 重力を有効にする。落下間隔とロック待ちは docs の既定値（30tick）を使う
    kadoka::tetris::runtime::RuntimeGravityOptions gravity{};
    gravity.enabled = true;
    gravity.gravity_interval_ticks = 30;
    gravity.lock_delay_ticks = 30;
    kadoka::tetris::runtime::HeadlessRuntime runtime({1}, 10, 20, 2, 5, gravity);
    std::uint64_t sequence = 0;
    const int cell_size = 20;
    const int board_x = (640 - 10 * cell_size) / 2;
    const int board_y = (480 - 20 * cell_size) / 2;
    // 残ライン数の HUD は、プレビュー欄の右側に盤面の上端と揃えて置く
    const int preview_x = board_x + 10 * cell_size + 40;
    const int hud_x = preview_x + 5 * cell_size;
    const int hud_y = board_y;

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event) != 0) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
                // キー名を小文字にして、player 0 の割当で操作に変換する（input.json が使えなければ既定の割当）
                std::string name = SDL_GetKeyName(event.key.keysym.sym);
                for (char& c : name) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
                // P は一時停止の切り替えで、操作の割当には含めない
                if (name == "p") {
                    paused = !paused;
                } else if (!paused) {
                    const auto action = player0_keys.has_value() ? rt::action_for_config_key(*player0_keys, name)
                                                                 : rt::action_for_key(0, name);
                    if (action.has_value()) {
                        runtime.submit({0, runtime.current_tick(), sequence++, *action});
                    }
                }
            }
        }
        if (!running) {
            break;
        }

        // 停止中は tick を進めず、盤面も変わらない。再開後に同じ盤面から続ける
        if (!paused) {
            // 1フレームにつき1tick進め、受け付けた操作を盤面へ反映する
            (void)runtime.advance();
        }

        // 背景を黒でクリアして表示する
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);

        // 盤面の占有セルを灰色の矩形で描く（座標計算は board_layout が行う）
        SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
        for (const auto& cell :
             kadoka::tetris::view::board_cell_rects(runtime.game(0).board(), cell_size, board_x, board_y)) {
            SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
            SDL_RenderFillRect(renderer, &rect);
        }
        // 操作中のピースを青で描く（隠し行の部分は描かない）
        SDL_SetRenderDrawColor(renderer, 60, 140, 255, 255);
        for (const auto& cell : kadoka::tetris::view::piece_cell_rects(
                 runtime.game(0).active(), runtime.game(0).board().hidden_rows(),
                 runtime.game(0).board().visible_height(), cell_size, board_x, board_y)) {
            SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
            SDL_RenderFillRect(renderer, &rect);
        }
        // ゲームオーバー時は盤面の中央に赤い帯を重ねる（GAME OVER の文字は描けないため、帯で代替する）
        if (runtime.game(0).game_over()) {
            const auto banner =
                kadoka::tetris::view::game_over_banner_rect(board_x, board_y, 10 * cell_size, 20 * cell_size);
            SDL_SetRenderDrawColor(renderer, 200, 30, 30, 255);
            SDL_Rect rect{banner.x, banner.y, banner.width, banner.height};
            SDL_RenderFillRect(renderer, &rect);
        }

        // 次のピースを右側のプレビュー欄に黄色で描く
        if (!runtime.game(0).next_pieces().empty()) {
            SDL_SetRenderDrawColor(renderer, 255, 220, 80, 255);
            for (const auto& cell : kadoka::tetris::view::preview_cell_rects(runtime.game(0).next_pieces().front(),
                                                                             cell_size, preview_x, board_y)) {
                SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
                SDL_RenderFillRect(renderer, &rect);
            }
        }

        // 残ライン数を灰色の正方形の並びで描く（1行10個で折り返す）
        SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
        for (const auto& cell :
             kadoka::tetris::view::lines_bar_rects(runtime.game(0).lines(), cell_size, hud_x, hud_y, 10)) {
            SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
            SDL_RenderFillRect(renderer, &rect);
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
