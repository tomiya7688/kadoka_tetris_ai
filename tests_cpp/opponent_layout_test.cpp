#include "cpu_autoplay.hpp"
#include "opponent_layout.hpp"

#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <utility>
#include <vector>

using kadoka::tetris::BoardEvaluatorInput;
using kadoka::tetris::Position;
using kadoka::tetris::view::CellRect;
using kadoka::tetris::view::opponent_board_layout;
using kadoka::tetris::view::opponent_cell_rects;
using kadoka::tetris::view::OpponentLayout;
using kadoka::tetris::view::versus_opponent_cell_rects;
namespace view = kadoka::tetris::view;
using kadoka::tetris::GameState;
using kadoka::tetris::occupied_cells_for_evaluator;
using kadoka::tetris::VersusSession;
using kadoka::tetris::runtime::SemanticAction;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

// {
//   責務: [inside_window: 矩形がウィンドウの内側に収まるかを調べる]
//   処理: [左上が0以上、右下がウィンドウの幅と高さ以下であれば真を返す]
//   引数: [rect: 調べる矩形 / window_width・window_height: ウィンドウの幅と高さ]
//   戻り値: [内側に収まればtrue]
//   副作用: [なし]
//   エラー: [なし]
// }
bool inside_window(const kadoka::tetris::view::PixelRect& rect, int window_width, int window_height) {
    return rect.x >= 0 && rect.y >= 0 && rect.width >= 0 && rect.height >= 0 && rect.x + rect.width <= window_width &&
           rect.y + rect.height <= window_height;
}

// {
//   責務: [make_occupancy: 幅と可視行数を持つ占有の入力を作る]
//   処理: [BoardEvaluatorInput に幅・高さ・占有セル一覧を詰める]
//   引数: [width・height: 盤面の列数と可視行数 / occupied: 占有セル（可視行の上端を0とする）]
//   戻り値: [占有の入力]
//   副作用: [なし]
//   エラー: [なし]
// }
BoardEvaluatorInput make_occupancy(int width, int height, std::vector<Position> occupied) {
    return BoardEvaluatorInput{width, height, std::move(occupied)};
}

// {
//   責務: [expect_invalid: 引数が不正なとき std::invalid_argument が投げられることを確認する]
//   処理: [1: opponent_board_layout を呼ぶ 2: invalid_argument なら戻る 3: 例外が無ければ失敗で終了する]
//   引数: [window_width・window_height・board_width・visible_height・shrink_num・shrink_den: 検査する引数 / message: 失敗時の表示]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
// }
void expect_invalid(int window_width, int window_height, int board_width, int visible_height, int shrink_num,
                    int shrink_den, const char* message) {
    try {
        (void)opponent_board_layout(window_width, window_height, board_width, visible_height, shrink_num, shrink_den);
    } catch (const std::invalid_argument&) {
        return;
    }
    check(false, message);
}

} // namespace

int main() {
    // 640x480 のウィンドウ、10x20 の盤面、縮小率1/2。右上に 80x160 で置かれ、ウィンドウの内側に収まる
    {
        const OpponentLayout layout = opponent_board_layout(640, 480, 10, 20, 1, 2);
        check(layout.cell_size == 8, "縮小率1/2で1セルは8ピクセルになること");
        check(layout.board.width == 80 && layout.board.height == 160, "縮小後の幅と高さは列数と可視行数に一致すること");
        check(layout.board.x == 640 - 80 && layout.board.y == 0, "盤面は右上に寄せて置くこと");
        check(inside_window(layout.board, 640, 480), "縮小後の矩形はウィンドウの内側に収まること");
    }

    // 様々なウィンドウ寸法でも、矩形はウィンドウの内側に収まり、幅と高さは可視行数に一致する
    {
        const int sizes[][2] = {{640, 480}, {1280, 720}, {100, 50}, {7, 13}, {1920, 1080}, {50, 2000}};
        for (const auto& size : sizes) {
            const OpponentLayout layout = opponent_board_layout(size[0], size[1], 10, 20, 1, 1);
            check(inside_window(layout.board, size[0], size[1]), "どのウィンドウ寸法でも矩形は内側に収まること");
            if (layout.cell_size > 0) {
                check(layout.board.height == 20 * layout.cell_size, "高さは可視行数ぶんの1セル倍であること");
                check(layout.board.width == 10 * layout.cell_size, "幅は列数ぶんの1セル倍であること");
            }
        }
    }

    // 縮小率が整数の比として切り捨てられる（16 * 2 / 3 = 10）
    {
        const OpponentLayout layout = opponent_board_layout(640, 480, 10, 20, 2, 3);
        check(layout.cell_size == 10, "縮小率2/3の切り捨ては整数の比で求めること");
    }

    // 可視行の数と一致する: 可視行の高さは visible_height * cell_size で、隠し行は含めない
    {
        const OpponentLayout layout = opponent_board_layout(640, 480, 10, 20, 1, 1);
        check(layout.board.height == 20 * layout.cell_size, "矩形の高さは可視行数と一致すること");
        // 可視行数を変えると、高さはその行数ぶんの1セル倍になる（隠し行は高さに含まれない）
        const OpponentLayout shorter = opponent_board_layout(640, 480, 10, 10, 1, 1);
        check(shorter.board.height == 10 * shorter.cell_size, "可視行数10では高さも10行ぶんになること");
    }

    // 幅が0になる狭いウィンドウでは、外枠を空にし、描くセルも空にする
    {
        const OpponentLayout layout = opponent_board_layout(3, 3, 10, 20, 1, 1);
        check(layout.cell_size == 0, "1セルが1ピクセル未満なら cell_size は0になること");
        check(layout.board.width == 0 && layout.board.height == 0, "幅と高さが0の矩形になること");
        check(inside_window(layout.board, 3, 3), "幅0の矩形もウィンドウの内側に収まること");

        const BoardEvaluatorInput occupancy = make_occupancy(10, 20, {{0, 19}, {5, 0}});
        check(opponent_cell_rects(occupancy, layout).empty(), "幅0のレイアウトではセルを描かないこと");
    }

    // 占有セルは、外枠の左上を原点として縮小したセルの大きさで写る
    {
        const OpponentLayout layout = opponent_board_layout(640, 480, 10, 20, 1, 2);
        const BoardEvaluatorInput occupancy = make_occupancy(10, 20, {{0, 0}, {9, 19}});
        const auto rects = opponent_cell_rects(occupancy, layout);
        check(rects.size() == 2, "占有2セルは矩形2つになること");
        check(rects[0].x == layout.board.x && rects[0].y == layout.board.y, "左上のセルは外枠の左上に写ること");
        check(rects[0].size == layout.cell_size, "矩形の一辺は縮小後の1セルになること");
        check(rects[1].x == layout.board.x + 9 * 8 && rects[1].y == layout.board.y + 19 * 8,
              "右下のセルは外枠の右下の位置に写ること");
        for (const CellRect& rect : rects) {
            check(rect.x >= layout.board.x && rect.y >= layout.board.y, "セルは外枠の左上より内側に入ること");
            check(rect.x + rect.size <= layout.board.x + layout.board.width &&
                      rect.y + rect.size <= layout.board.y + layout.board.height,
                  "セルは外枠の内側に収まること");
        }
    }

    // 可視行の範囲外（高さ以上の行、負の行や列）のセルは描かない
    {
        const OpponentLayout layout = opponent_board_layout(640, 480, 10, 20, 1, 1);
        const BoardEvaluatorInput occupancy = make_occupancy(10, 20, {{0, 0}, {0, 20}, {-1, 3}, {10, 3}, {4, 19}});
        check(opponent_cell_rects(occupancy, layout).size() == 2, "可視行と列の範囲外のセルは描かないこと");
    }

    // 占有が無ければ矩形も無い
    {
        const OpponentLayout layout = opponent_board_layout(640, 480, 10, 20, 1, 1);
        check(opponent_cell_rects(make_occupancy(10, 20, {}), layout).empty(), "占有が無ければ矩形は空であること");
    }

    // 引数が不正なら std::invalid_argument
    expect_invalid(0, 480, 10, 20, 1, 2, "window_width が0のとき例外になること");
    expect_invalid(640, 0, 10, 20, 1, 2, "window_height が0のとき例外になること");
    expect_invalid(640, 480, 0, 20, 1, 2, "board_width が0のとき例外になること");
    expect_invalid(640, 480, 10, 0, 1, 2, "visible_height が0のとき例外になること");
    expect_invalid(640, 480, 10, 20, 0, 2, "shrink_num が0のとき例外になること");
    expect_invalid(640, 480, 10, 20, 1, 0, "shrink_den が0のとき例外になること");
    expect_invalid(640, 480, 10, 20, 3, 2, "縮小率が1を超えるとき例外になること");

    // 対戦表示: 相手盤面の固定セルは、opponent_layout の既存の変換と同じ座標になる（seed 1 と seed 1001 の盤面）
    {
        VersusSession session(GameState(1), GameState(1001), 1);
        // 相手（player 1）の CPU の操作列を適用し、1個のミノを固定する
        const std::vector<SemanticAction> actions = view::cpu_versus_actions(session, 1);
        check(!actions.empty() && actions.back() == SemanticAction::HardDrop, "CPU の操作列は HardDrop で終わること");
        for (const SemanticAction action : actions) {
            view::apply_cpu_action(session.game(1), action);
        }
        check(session.game(1).last_lock_event().has_value(), "操作列の適用で相手のミノが固定されること");

        const auto rects = versus_opponent_cell_rects(session, 0, 640, 480, 3, 4);
        const BoardEvaluatorInput visible = occupied_cells_for_evaluator(session.game(1).board());
        const OpponentLayout layout = opponent_board_layout(640, 480, visible.width, visible.height, 3, 4);
        const auto expected = opponent_cell_rects(visible, layout);
        check(!rects.empty(), "固定セルがあれば相手の矩形が出ること");
        check(rects.size() == expected.size(), "矩形の数は既存の変換と一致すること");
        check(rects.size() == visible.occupied.size(), "矩形の数は可視行の占有セルの数と一致すること");
        for (std::size_t i = 0; i < rects.size(); ++i) {
            check(rects[i].x == expected[i].x && rects[i].y == expected[i].y && rects[i].size == expected[i].size,
                  "各矩形の位置と大きさは既存の変換と一致すること");
            check(rects[i].size == layout.cell_size, "矩形の一辺は縮小後の1セルの一辺と一致すること");
            check(rects[i].x >= layout.board.x && rects[i].y >= layout.board.y &&
                      rects[i].x + rects[i].size <= layout.board.x + layout.board.width &&
                      rects[i].y + rects[i].size <= layout.board.y + layout.board.height,
                  "矩形は縮小盤面の外枠の内側に収まること");
        }
        check(layout.cell_size == 12 && layout.board.x == 520 && layout.board.y == 0,
              "640x480 で縮小率3/4なら1セル12ピクセルで右上（x=520, y=0）に置くこと");

        // 自分の番号を 1 にすると、相手は player 0 になり、空の盤面なので矩形は出ない
        check(versus_opponent_cell_rects(session, 1, 640, 480, 3, 4).empty(), "相手の盤面が空なら矩形は空であること");
        // 番号が 0 と 1 以外なら例外にする
        bool threw = false;
        try {
            (void)versus_opponent_cell_rects(session, 2, 640, 480, 3, 4);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "me が 0 と 1 以外のとき例外になること");
    }

    // 対戦表示: Hold は CPU の操作列に無く、適用すると例外になる。空の盤面の CPU は操作列を返す
    {
        GameState game(1);
        bool threw = false;
        try {
            view::apply_cpu_action(game, SemanticAction::Hold);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        check(threw, "Hold を適用すると例外になること");

        VersusSession session(GameState(5), GameState(1005), 5);
        check(!view::cpu_versus_actions(session, 0, kadoka::tetris::CpuStrength::Easy).empty(),
              "空の盤面では Easy の CPU も操作列を返すこと");
    }

    std::puts("opponent_layout_test: 全件成功");
    return 0;
}
