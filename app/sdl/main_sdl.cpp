// SDL2 の最小ウィンドウのサンプル。
// 640x480 のウィンドウを開き、SDL_QUIT を受けるか --frames N で指定したフレーム数を描画すると終了する。

#include <SDL.h>

#include "bitmap_font.hpp"
#include "board_layout.hpp"
#include "cpu_autoplay.hpp"
#include "hud_layout.hpp"
#include "opponent_layout.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/solo_level.hpp"
#include "kadoka/tetris/solo_score.hpp"
#include "kadoka/tetris/versus_session.hpp"
#include "kadoka/tetris/runtime/data_paths.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/runtime/input_bindings.hpp"
#include "kadoka/tetris/runtime/input_config.hpp"
#include "kadoka/tetris/runtime/input_file_loader.hpp"
#include "kadoka/tetris/runtime/versus_response.hpp"
#include "sdl_cpu_settings.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <deque>
#include <exception>
#include <filesystem>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// 名前空間の別名。本ファイル内の長い完全修飾名を短くする
namespace rt = kadoka::tetris::runtime;

// 対戦表示のウィンドウの幅と高さ（ピクセル）。既存のウィンドウと同じ大きさにする
constexpr int kVersusWindowWidth = 640;
constexpr int kVersusWindowHeight = 480;
// 相手盤面の縮小率（3/4）。セルの一辺は、右側の領域と盤面の高さに収まる大きさの 3/4 になる
constexpr int kOpponentShrinkNum = 3;
constexpr int kOpponentShrinkDen = 4;
// 対戦の CPU の強さ。--versus の CLI の既定値（easy）と同じにする
constexpr kadoka::tetris::CpuStrength kVersusStrength = kadoka::tetris::CpuStrength::Easy;

/*
{
  "責務": "対戦表示の CPU の状態（各プレイヤーの操作列と、操作列を作った時点のロック ID）を保持する",
  "フィールド": {
    "queue": "プレイヤーごとの残りの操作列。先頭から1フレームに1件ずつ適用する",
    "plan_lock_id": "プレイヤーごとに操作列を作った時点の最後のロック ID（未作成なら empty）"
  },
  "副作用": "なし。値を保持するだけ",
  "補足": "ロック ID が進んだ（新しいミノが出た）時に操作列を作り直す。--cpu の単独表示と同じ規則である"
}
*/
struct VersusCpuState {
    std::array<std::deque<rt::SemanticAction>, 2> queue{};
    std::array<std::optional<std::uint64_t>, 2> plan_lock_id{};
};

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
  "責務": "コマンドライン引数に --cpu があるかを調べ、player 0 を CPU の自動操作に任せるかを決める",
  "処理": [
    "引数列を先頭から走査し、--cpu と完全一致する要素があれば真を返す",
    "見つからなければ偽を返す（既定は人間の操作）"
  ],
  "引数": {
    "argc": "引数の個数",
    "argv": "引数文字列の配列（argv[0] はプログラム名）"
  },
  "戻り値": "--cpu が指定されていれば true、無ければ false",
  "副作用": "なし。引数を変更しない",
  "エラー": "なし。--cpu には値を取らず、余分な値は無視する",
  "補足": "--cpu のとき、player 0 のキー入力は無視し（P による一時停止は従来どおり効く）、CPU の操作列で動かす"
}
*/
static bool has_cpu_flag(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--cpu") == 0) {
            return true;
        }
    }
    return false;
}

/*
{
  "責務": "コマンドライン引数に --versus があるかを調べ、CPU 対 CPU の対戦表示にするかを決める",
  "処理": [
    "引数列を先頭から走査し、--versus と完全一致する要素があれば真を返す",
    "見つからなければ偽を返す（単独表示）"
  ],
  "引数": {
    "argc": "引数の個数",
    "argv": "引数文字列の配列（argv[0] はプログラム名）"
  },
  "戻り値": "--versus が指定されていれば true、無ければ false",
  "副作用": "なし。引数を変更しない",
  "エラー": "なし。--versus には値を取らず、余分な値は無視する",
  "補足": "--versus のときは両プレイヤーを CPU が動かし、キー入力は P（一時停止）以外を無視する"
}
*/
static bool has_versus_flag(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--versus") == 0) {
            return true;
        }
    }
    return false;
}

/*
{
  "責務": "コマンドライン引数に --versus-human があるかを調べ、人間（player 0）対 CPU（player 1）の対戦表示にするかを決める",
  "処理": [
    "引数列を先頭から走査し、--versus-human と完全一致する要素があれば真を返す",
    "見つからなければ偽を返す"
  ],
  "引数": {
    "argc": "引数の個数",
    "argv": "引数文字列の配列（argv[0] はプログラム名）"
  },
  "戻り値": "--versus-human が指定されていれば true、無ければ false",
  "副作用": "なし。引数を変更しない",
  "エラー": "なし。--versus-human には値を取らず、余分な値は無視する",
  "補足": "指定時は player 0 をキー入力（input.json の割当）で動かし、player 1 を CPU が動かす。--versus と --cpu とは併用できない（main で終了コード 2）"
}
*/
static bool has_versus_human_flag(int argc, char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--versus-human") == 0) {
            return true;
        }
    }
    return false;
}

/*
{
  "責務": "コマンドライン引数 --seed N を解析し、対戦表示の乱数 seed を決める",
  "処理": [
    "既定値 1 を out_seed に入れる",
    "引数列を先頭から走査し、--seed の次の要素を十進の非負整数として読む",
    "値が数字だけで構成され、オーバーフローしなければ out_seed に入れる"
  ],
  "引数": {
    "argc": "引数の個数",
    "argv": "引数文字列の配列（argv[0] はプログラム名）",
    "out_seed": "解析結果の seed を書き込む先（指定が無ければ 1）"
  },
  "戻り値": "解析に成功したら true、不正な指定なら false",
  "副作用": "out_seed を書き換える",
  "エラー": "--seed の値が欠けている、数字以外を含む（負号・空白を含む）、または範囲外の場合は false を返し、標準エラーに理由を出す",
  "補足": "単独表示では使わない。--versus と組み合わせたときだけ seed に反映する"
}
*/
static bool parse_versus_seed(int argc, char* argv[], std::uint64_t* out_seed) {
    // 指定が無ければ既定の seed 1 を使う
    *out_seed = 1;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--seed") != 0) {
            continue;
        }

        // --seed の直後に値が無い場合はエラー
        if (i + 1 >= argc) {
            std::fprintf(stderr, "--seed には値が必要です\n");
            return false;
        }

        // 先頭が数字で、全体が数字として読め、範囲を超えない時だけ受け付ける（負号や + を拒否する）
        const char* text = argv[i + 1];
        char* end = nullptr;
        errno = 0;
        const unsigned long long parsed = std::strtoull(text, &end, 10);
        const bool starts_with_digit = text[0] >= '0' && text[0] <= '9';
        const bool is_number = starts_with_digit && (end != text) && (*end == '\0') && (errno == 0);
        if (!is_number) {
            std::fprintf(stderr, "--seed の値が不正です: %s\n", text);
            return false;
        }

        *out_seed = static_cast<std::uint64_t>(parsed);
        return true;
    }

    return true;
}

/*
{
  "責務": "コマンドライン引数 --max-pieces N を解析し、対戦の各プレイヤーの配置上限（ピース数）を決める",
  "処理": [
    "既定値 view::kVersusMaxPieces（100）を out_max_pieces に入れる",
    "引数列を先頭から走査し、--max-pieces の次の要素を十進整数として読む",
    "値が数字だけで構成され、1 以上 int の最大値以下なら out_max_pieces に入れる"
  ],
  "引数": {
    "argc": "引数の個数",
    "argv": "引数文字列の配列（argv[0] はプログラム名）",
    "out_max_pieces": "解析結果の配置上限を書き込む先（指定が無ければ 100）"
  },
  "戻り値": "解析に成功したら true、不正な指定なら false",
  "副作用": "out_max_pieces を書き換える",
  "エラー": "--max-pieces の値が欠けている、整数でない、0 以下、または int の範囲外の場合は false を返し、標準エラーに理由を出す",
  "補足": "--versus 以外では使わない。--frames と同じく、値の検査は --versus の有無にかかわらず行う"
}
*/
static bool parse_max_pieces(int argc, char* argv[], int* out_max_pieces) {
    // 指定が無ければ対戦の既定の配置上限（ベンチの既定と同じ 100）を使う
    *out_max_pieces = kadoka::tetris::view::kVersusMaxPieces;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--max-pieces") != 0) {
            continue;
        }

        // --max-pieces の直後に値が無い場合はエラー
        if (i + 1 >= argc) {
            std::fprintf(stderr, "--max-pieces には値が必要です\n");
            return false;
        }

        // 先頭が数字で、全体が数字として読め、int の範囲内で 1 以上の時だけ受け付ける（負号や + を拒否する）
        const char* text = argv[i + 1];
        char* end = nullptr;
        errno = 0;
        const long long parsed = std::strtoll(text, &end, 10);
        const bool starts_with_digit = text[0] >= '0' && text[0] <= '9';
        const bool is_number = starts_with_digit && (end != text) && (*end == '\0') && (errno == 0);
        if (!is_number || parsed < 1 || parsed > std::numeric_limits<int>::max()) {
            std::fprintf(stderr, "--max-pieces の値が不正です: %s\n", text);
            return false;
        }

        *out_max_pieces = static_cast<int>(parsed);
        return true;
    }

    return true;
}

/*
{
  "責務": "1回のロックで得られた消去情報から、単独モードの加算得点を求める",
  "処理": [
    "消去ライン数が 0 のときは combo を 0 とし、1 以上のときは LockEvent の combo（消去後の連続数、1 連目で 1）から 1 を引いて solo_score_for_clear の combo（最初の消去は 0）に渡す",
    "t_spin と back_to_back と perfect_clear は LockEvent の値をそのまま渡す",
    "mini は LockEvent に T-Spin Mini の区別が無いため常に false とする（T-Spin Mini も通常の T-Spin の得点で数える）"
  ],
  "引数": {
    "event": "ロック時の消去情報（GameState::last_lock_event の値）"
  },
  "戻り値": "この消去で加算する単独モードの得点（int）",
  "エラー": "solo_score_for_clear と同じ（std::invalid_argument / std::out_of_range）。LockEvent の lines は盤面の仕様上 0〜4 のため通常は投げない",
  "補足": "B2B とコンボは GameState が LockEvent に記録した値を使う。取れない値を 0 で代用してはいない"
}
*/
static int solo_score_for_lock(const kadoka::tetris::LockEvent& event) {
    // 消去が無いときのコンボは 0。消去があるときは LockEvent の連続数（1 連目で 1）を 0 始まりに直す
    const int combo = event.lines > 0 ? event.combo - 1 : 0;
    return kadoka::tetris::solo_score_for_clear(event.lines, event.t_spin, false, event.back_to_back, combo,
                                                event.perfect_clear);
}

/*
{
  "責務": "対戦表示の1フレーム分として、両プレイヤーの CPU の操作を1件ずつ適用し、VersusSession を1回進める",
  "処理": [
    "各プレイヤーについて、ゲームオーバーなら操作列を捨てて飛ばす",
    "ロック ID が進んでいれば、対戦の文脈を入れた CPU の操作列を作り直す",
    "操作列の先頭を1件だけ適用する（1フレーム1操作）",
    "両プレイヤーの操作の後に VersusSession::advance を1回呼ぶ"
  ],
  "引数": {
    "session": "対戦セッション。両プレイヤーの盤面を操作し、ロックの集計を進める",
    "cpu": "CPU の操作列と計画の状態。呼び出しごとに更新する"
  },
  "戻り値": "なし",
  "副作用": {
    "session": "両プレイヤーの盤面が操作に応じて変わり、ロックの集計と保留おじゃまが進む",
    "cpu": "操作列と計画のロック ID が更新される"
  },
  "エラー": "cpu_versus_actions と apply_cpu_action から伝播する std::invalid_argument は、表示側へ伝えず呼び出し元の例外として扱う",
  "補足": "操作列が空（置ける配置が無い）の時は、その盤面では何もしない。ゲームオーバーの判定は VersusSession の defeated に任せる"
}
*/
static void advance_versus_frame(kadoka::tetris::VersusSession& session, VersusCpuState& cpu) {
    kadoka::tetris::view::advance_cpu_versus_frame(session, cpu.queue, cpu.plan_lock_id, kVersusStrength);
}

/*
{
  "責務": "人間対 CPU の対戦表示の1フレームを進める。届いた人間の操作を player 0 へ適用し、player 1 は CPU が動かす",
  "処理": [
    "view::advance_human_versus_frame に、このフレームに届いた操作列と CPU の残り操作列を渡す",
    "CPU の強さは kVersusStrength（既定の easy）を使う"
  ],
  "引数": {
    "session": "対戦セッション。両プレイヤーの盤面を更新する",
    "human_actions": "このフレームに届いた人間の意味操作（届いた順）",
    "cpu": "CPU（player 1）の残り操作列と計画ロック ID。呼び出しごとに更新する"
  },
  "戻り値": "なし",
  "副作用": "session と cpu が1フレーム分変わる",
  "エラー": "view 側から伝播する std::invalid_argument は呼び出し元の例外として扱う",
  "補足": "HeadlessRuntime は使わない（VersusSession を直接操作する）"
}
*/
static void advance_human_frame(kadoka::tetris::VersusSession& session,
                                const std::vector<rt::SemanticAction>& human_actions, VersusCpuState& cpu) {
    kadoka::tetris::view::advance_human_versus_frame(session, human_actions, cpu.queue, cpu.plan_lock_id,
                                                     kVersusStrength);
}

/*
{
  "責務": "対戦表示の1フレームを描く。左に自分の盤面、右上に縮小した相手の固定セルを描く",
  "処理": [
    "背景を黒でクリアする",
    "自分の盤面（player 0）の固定セルを灰色、操作中のミノを青で描く。ゲームオーバーなら赤い帯を重ねる",
    "相手の盤面（player 1）の固定セルだけを、opponent_layout の矩形へ灰色で描く。相手が敗北なら赤い帯を重ねる"
  ],
  "引数": {
    "renderer": "描画先のレンダラ",
    "session": "対戦セッション。読み取り専用で参照する",
    "window_width": "ウィンドウの幅（ピクセル）",
    "window_height": "ウィンドウの高さ（ピクセル）"
  },
  "戻り値": "なし",
  "副作用": "レンダラの描画色と描画内容を変える。session は変えない",
  "エラー": "なし。描画に失敗した場合は SDL の内部状態に任せる",
  "補足": "相手の操作中のミノ・ホールド・NEXT は描かない（SDL2画面設計.md の決定事項7）。HUD（得点・レベル・残ライン）は対戦では出さない"
}
*/
static void draw_versus_frame(SDL_Renderer* renderer, const kadoka::tetris::VersusSession& session, int window_width,
                              int window_height) {
    // 自分の盤面は単独表示と同じ1セル20ピクセルで、ウィンドウの中央に置く
    const int cell_size = 20;
    const kadoka::tetris::GameState& me = session.game(0);
    const int my_board_x = (window_width - me.board().width() * cell_size) / 2;
    const int my_board_y = (window_height - me.board().visible_height() * cell_size) / 2;

    // 背景を黒でクリアする
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // 自分の固定セルを灰色で描く（座標計算は board_layout が行う）
    SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
    for (const auto& cell : kadoka::tetris::view::board_cell_rects(me.board(), cell_size, my_board_x, my_board_y)) {
        SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
        SDL_RenderFillRect(renderer, &rect);
    }
    // 自分の操作中のミノを青で描く（隠し行の部分は描かない）
    SDL_SetRenderDrawColor(renderer, 60, 140, 255, 255);
    for (const auto& cell : kadoka::tetris::view::piece_cell_rects(
             me.active(), me.board().hidden_rows(), me.board().visible_height(), cell_size, my_board_x, my_board_y)) {
        SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
        SDL_RenderFillRect(renderer, &rect);
    }
    // 敗北した盤面には赤い帯を重ねる（単独表示と同じ扱い）
    if (me.game_over()) {
        const auto banner = kadoka::tetris::view::game_over_banner_rect(
            my_board_x, my_board_y, me.board().width() * cell_size, me.board().visible_height() * cell_size);
        SDL_SetRenderDrawColor(renderer, 200, 30, 30, 255);
        SDL_Rect rect{banner.x, banner.y, banner.width, banner.height};
        SDL_RenderFillRect(renderer, &rect);
    }

    // 相手の固定セルを、右上の縮小盤面へ灰色で描く（入力と矩形の計算は opponent_layout が行う）
    const kadoka::tetris::GameState& opponent = session.game(1);
    const auto layout = kadoka::tetris::view::opponent_board_layout(
        window_width, window_height, opponent.board().width(), opponent.board().visible_height(), kOpponentShrinkNum,
        kOpponentShrinkDen);
    SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
    for (const auto& cell : kadoka::tetris::view::versus_opponent_cell_rects(session, 0, window_width, window_height,
                                                                             kOpponentShrinkNum, kOpponentShrinkDen)) {
        SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
        SDL_RenderFillRect(renderer, &rect);
    }
    // 相手が敗北したら、縮小盤面の上に赤い帯を重ねる（縮小後の盤面が描ける時だけ）
    if (opponent.game_over() && layout.cell_size > 0) {
        const auto banner = kadoka::tetris::view::game_over_banner_rect(layout.board.x, layout.board.y,
                                                                        layout.board.width, layout.board.height);
        SDL_SetRenderDrawColor(renderer, 200, 30, 30, 255);
        SDL_Rect rect{banner.x, banner.y, banner.width, banner.height};
        SDL_RenderFillRect(renderer, &rect);
    }
}

// {
//   責務: [draw_winner_text: 対戦の勝者の文字列を、ウィンドウの中央に5x7ビットマップの黄色い画素で描く]
//   処理: [1: 文字列が空なら何もしない 2: 1画素4ピクセルとして文字列の幅と高さ（7画素ぶん）から中央の左上を求める 3: 文字の周りに黒い帯を1画素ぶん敷く 4: bitmap_text_rects の点灯画素を黄色で塗る]
//   引数: [renderer: 描画先のレンダラ / text: 勝者の文字列（P0 WIN など）。空なら何も描かない / window_width・window_height: ウィンドウの幅と高さ（ピクセル）]
//   戻り値: [なし]
//   副作用: [レンダラの描画色を変える。描画先に文字を重ねる]
//   エラー: [なし。描画に失敗した場合は SDL の内部状態に任せる]
//   補足: [文字の矩形の計算は hud_layout の bitmap_text_rects が行う。ここでは SDL の描画だけを行う]
// }
static void draw_winner_text(SDL_Renderer* renderer, const std::string& text, int window_width, int window_height) {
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

/*
{
  "責務": "--versus の終了時に、対戦の結果（勝者または引き分け）を標準出力へ1行で出す",
  "処理": [
    "引数の MatchResult（最初に勝者・引き分けが決まった時点の結果。main が保持する）を受け取る",
    "runtime の versus_response_to_json で1行の JSON に組み立てる（ベンチ CLI と同じ 1 行 JSON の流儀）",
    "組み立てた文字列と改行を std::cout へ出す"
  ],
  "引数": {
    "match": "対戦の結果。勝者・引き分けが最初に決まった時点の MatchResult"
  },
  "戻り値": "なし",
  "副作用": "標準出力へ1行書く。盤面や対戦の状態は変えない",
  "エラー": "versus_response_to_json が例外を投げた場合は、呼び出し元（main）へそのまま伝える",
  "補足": "出力形式は {\"ok\":true,\"winner\":0,\"draw\":false}（勝者 0）、{\"ok\":true,\"winner\":1,\"draw\":false}（勝者 1）、{\"ok\":true,\"winner\":null,\"draw\":true}（引き分け）。未決定（--frames で先に終わった）のときは winner が null で draw が false になる"
}
*/
static void print_versus_result_line(const kadoka::tetris::VersusSession::MatchResult& match) {
    std::cout << kadoka::tetris::runtime::versus_response_to_json(match) << '\n';
}

/*
{
  "責務": "SDL の初期化、ウィンドウとレンダラの作成、描画ループの実行、後始末までを行う",
  "処理": [
    "input.json を読み、使えれば player 0 のキー割当に使う（使えなければ既定の割当）",
    "SDL_Init(SDL_INIT_VIDEO) で映像系を初期化する",
    "640x480 のウィンドウとレンダラを作成する",
    "--cpu があれば player 0 の操作を CPU に任せる（キー入力は無視する）",
    "イベントを処理し、P キーで一時停止と再開を切り替える（停止中は advance を呼ばない）",
    "ロックが新しく確定したら、その消去の得点を単独モードの得点として積算し、消去行数を累計へ加える（同じロックは1回だけ数える）",
    "累計の消去行数から solo_level_for_lines でレベルを求め、得点と残ライン数の間の欄に描く",
    "--versus のとき、勝者が最初に決まったフレームで勝者の文字列（P0 WIN など）をウィンドウのタイトルへ1回だけ出す（同時敗北は何も出さない）",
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
    // --seed を解析する（--versus と --versus-human のときだけ使う）。不正なら非 0 で終了する
    std::uint64_t versus_seed = 1;
    if (!parse_versus_seed(argc, argv, &versus_seed)) {
        return 2;
    }
    // --max-pieces を解析する（--versus のときだけ使う）。不正なら 2 で終了する
    int versus_max_pieces = kadoka::tetris::view::kVersusMaxPieces;
    if (!parse_max_pieces(argc, argv, &versus_max_pieces)) {
        return 2;
    }
    // standard_cpu.json を読む（S78）。失敗しても既定値で続行し、理由を1行標準エラーに出す
    try {
        const std::string cpu_root =
            rt::resolve_data_root(std::nullopt, false, std::string{}, std::filesystem::current_path().string());
        const kadoka::tetris::view::SdlCpuSettings cpu_settings = kadoka::tetris::view::load_sdl_cpu_settings(cpu_root);
        if (!cpu_settings.error.empty()) {
            std::fprintf(stderr, "standard_cpu.json を読めないため既定値で続行します: %s\n", cpu_settings.error.c_str());
        }
    } catch (...) {
        std::fprintf(stderr, "standard_cpu.json の確認中に例外が起きたため既定値で続行します\n");
    }
    // --versus-human は --versus と併用できない（対戦の種類が決まらないため）。--cpu とも併用できない（player 0 が二重に操作されるため）
    if (has_versus_human_flag(argc, argv) && (has_versus_flag(argc, argv) || has_cpu_flag(argc, argv))) {
        std::fprintf(stderr, "--versus-human は --versus および --cpu と同時に指定できません\n");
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
    // 得点の欄を一番上に置き、レベルの欄はその下、残ライン数はさらにその下へ順にずらす（欄の高さと1セル分の間隔）
    const int score_digit_size = cell_size / 2;
    const int score_digits = 7;
    const int score_y = hud_y;
    const int level_y = score_y +
                        kadoka::tetris::view::score_field_rect(hud_x, score_y, score_digit_size, score_digits).height +
                        cell_size;
    const int level_digits = 3;
    const int lines_y = level_y +
                        kadoka::tetris::view::level_field_rect(hud_x, level_y, score_digit_size, level_digits).height +
                        cell_size;
    // 単独モードの得点。ロックごとに solo_score_for_lock の値を積算する（64bit で保持し、表示は上限で丸める）
    std::int64_t solo_score = 0;
    // 単独モードの累計消去行数。得点と同じロックの判定で、ロックごとに event.lines を加える（64bit で保持する）
    std::int64_t solo_lines = 0;
    // 最後に得点へ加えたロックの ID。同じロックを2回数えないために使う
    std::uint64_t scored_lock_id = 0;
    // --cpu のとき player 0 の操作を CPU に任せる。既定（無し）は従来どおりキー入力で操作する
    const bool cpu_enabled = has_cpu_flag(argc, argv);
    // --versus のとき CPU 対 CPU の対戦を表示する。VersusSession は seed と seed + 1000 の盤面で作る（ベンチ CLI と同じ規則）
    const bool versus_enabled = has_versus_flag(argc, argv);
    // --versus-human のとき人間（player 0）対 CPU（player 1）の対戦を表示する。盤面の作り方は --versus と同じ
    const bool versus_human_enabled = has_versus_human_flag(argc, argv);
    std::optional<kadoka::tetris::VersusSession> versus_session;
    VersusCpuState versus_cpu{};
    // 1フレームに届いた人間の意味操作（届いた順）。フレームの処理で player 0 へ適用してから空にする
    std::vector<rt::SemanticAction> human_actions;
    // 対戦の勝者。最初に勝者が決まったフレームの値を保持し、同時敗北や未決定の間は空のまま
    std::optional<int> versus_winner;
    // 対戦の結果の最初の決着（勝者または引き分け）。決まったフレームで1回だけ保持し、終了時の1行出力に使う（後から盤面が進んでも変えない）
    std::optional<kadoka::tetris::VersusSession::MatchResult> versus_decided;
    // 盤面の上に描く勝者の文字列（P0 WIN など）。勝者が決まったフレームに設定し、勝者なしのときは空のまま
    std::string winner_text;
    if (versus_enabled || versus_human_enabled) {
        versus_session.emplace(kadoka::tetris::GameState(versus_seed), kadoka::tetris::GameState(versus_seed + 1000),
                               versus_seed);
    }
    // CPU が決めた操作列の残り。1フレームに先頭の1件だけを HeadlessRuntime へ投入する
    std::deque<rt::SemanticAction> cpu_queue;
    // 操作列を作った時点の最後のロック ID。ロックが新しく確定したら（新しいミノが出たら）作り直す
    std::optional<std::uint64_t> cpu_plan_lock_id;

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
                // P は一時停止の切り替えで、操作の割当には含めない。--cpu のときはキー入力を無視する
                if (name == "p") {
                    paused = !paused;
                } else if (!paused && !cpu_enabled && !versus_enabled) {
                    const auto action = player0_keys.has_value() ? rt::action_for_config_key(*player0_keys, name)
                                                                 : rt::action_for_key(0, name);
                    if (action.has_value() && versus_human_enabled) {
                        // 人間対 CPU では、届いた順に溜めて、フレームの処理で VersusSession へ適用する
                        human_actions.push_back(*action);
                    } else if (action.has_value()) {
                        runtime.submit({0, runtime.current_tick(), sequence++, *action});
                    }
                }
            }
        }
        if (!running) {
            break;
        }

        // --versus のときは対戦の表示だけを行う。単独の盤面・HUD の処理と描画は通さない
        if (versus_session.has_value()) {
            if (!paused) {
                if (versus_human_enabled) {
                    advance_human_frame(*versus_session, human_actions, versus_cpu);
                } else {
                    advance_versus_frame(*versus_session, versus_cpu);
                }
            }
            // 一時停止中に溜まった操作は捨てる（届いたフレームで使い切る）
            human_actions.clear();
            // 勝者が決まったフレームで1回だけ、勝者の文字列をウィンドウのタイトルへ出す（文字の描画は未実装のため）
            if (!versus_winner.has_value()) {
                versus_winner = versus_session->winner();
                const std::string winner_label = kadoka::tetris::view::versus_winner_label(versus_winner);
                if (!winner_label.empty()) {
                    SDL_SetWindowTitle(window, ("kadoka tetris ai - " + winner_label).c_str());
                    winner_text = winner_label;
                }
            }
            // 配置上限は --max-pieces の値（既定は view::kVersusMaxPieces の 100）を使う。最初に決着した結果を1回だけ保持する
            if (!versus_decided.has_value()) {
                const auto current = versus_session->outcome(versus_max_pieces);
                if (current.status != kadoka::tetris::VersusSession::MatchStatus::undecided) {
                    versus_decided = current;
                }
            }
            // 引き分け（上限到達）で決着したら DRAW を画面に出す。同時敗北と未決定は出さない
            if (winner_text.empty()) {
                const auto match = versus_session->outcome(versus_max_pieces);
                const bool simultaneous_loss = versus_session->game(0).game_over() && versus_session->game(1).game_over();
                winner_text = kadoka::tetris::view::versus_draw_label(
                    match.status == kadoka::tetris::VersusSession::MatchStatus::draw, simultaneous_loss);
            }
            draw_versus_frame(renderer, *versus_session, kVersusWindowWidth, kVersusWindowHeight);
            draw_winner_text(renderer, winner_text, kVersusWindowWidth, kVersusWindowHeight);
            SDL_RenderPresent(renderer);

            ++frames_drawn;
            if (frame_limit > 0 && frames_drawn >= frame_limit) {
                break;
            }
            continue;
        }

        // 停止中は tick を進めず、盤面も変わらない。再開後に同じ盤面から続ける
        if (!paused) {
            // --cpu のとき、ロックが新しく確定していれば（新しいミノが出ていれば）盤面から操作列を作り直す
            if (cpu_enabled && !runtime.game(0).game_over()) {
                const auto& plan_lock = runtime.game(0).last_lock_event();
                const std::uint64_t lock_id = plan_lock.has_value() ? plan_lock->lock_id : 0;
                if (!cpu_plan_lock_id.has_value() || *cpu_plan_lock_id != lock_id) {
                    const std::vector<rt::SemanticAction> planned = kadoka::tetris::view::cpu_autoplay_actions(
                        runtime.game(0).board(), runtime.game(0).active(), runtime.game(0).next_pieces());
                    cpu_queue.assign(planned.begin(), planned.end());
                    cpu_plan_lock_id = lock_id;
                }
                // 操作列の先頭を1件だけ、現在の tick へ投入する（1フレーム1操作）
                if (!cpu_queue.empty()) {
                    runtime.submit({0, runtime.current_tick(), sequence++, cpu_queue.front()});
                    cpu_queue.pop_front();
                }
            }

            // 1フレームにつき1tick進め、受け付けた操作を盤面へ反映する
            (void)runtime.advance();

            // 新しく確定したロックがあれば、その消去の得点を積算する（ロック ID が進んだものだけ数える）
            const auto& last_lock = runtime.game(0).last_lock_event();
            if (last_lock.has_value() && last_lock->lock_id > scored_lock_id) {
                solo_score += solo_score_for_lock(*last_lock);
                solo_lines += last_lock->lines;
                scored_lock_id = last_lock->lock_id;
            }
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

        // 得点を白の7セグメント風の数字で、残ライン数の表示の上に描く（表示は 7 桁を上限に丸める）
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
        const int shown_score = static_cast<int>(std::min<std::int64_t>(solo_score, 9999999));
        for (const auto& digit :
             kadoka::tetris::view::score_digit_rects(shown_score, score_digits, score_digit_size, hud_x, score_y)) {
            SDL_Rect rect{digit.x, digit.y, digit.width, digit.height};
            SDL_RenderFillRect(renderer, &rect);
        }

        // レベルを同じ数字描画で、得点の欄の下に描く。累計の消去行数から求め、表示は3桁を上限に丸める
        const int level =
            kadoka::tetris::solo_level_for_lines(static_cast<int>(std::min<std::int64_t>(solo_lines, 1000000)));
        const int shown_level = std::min(level, 999);
        for (const auto& digit :
             kadoka::tetris::view::score_digit_rects(shown_level, level_digits, score_digit_size, hud_x, level_y)) {
            SDL_Rect rect{digit.x, digit.y, digit.width, digit.height};
            SDL_RenderFillRect(renderer, &rect);
        }

        // 残ライン数を灰色の正方形の並びで描く（1行10個で折り返す）。レベルの欄の下に置く
        SDL_SetRenderDrawColor(renderer, 160, 160, 160, 255);
        for (const auto& cell :
             kadoka::tetris::view::lines_bar_rects(runtime.game(0).lines(), cell_size, hud_x, lines_y, 10)) {
            SDL_Rect rect{cell.x, cell.y, cell.size - 1, cell.size - 1};
            SDL_RenderFillRect(renderer, &rect);
        }
        SDL_RenderPresent(renderer);

        ++frames_drawn;
        if (frame_limit > 0 && frames_drawn >= frame_limit) {
            break;
        }
    }

    // --versus のときは、終了時点の対戦の結果を標準出力へ1行で出す（勝者または引き分け）
    if (versus_enabled && versus_session.has_value()) {
        print_versus_result_line(versus_decided.value_or(versus_session->outcome(versus_max_pieces)));
    }

    // 作成したリソースを逆順に破棄する
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
