#include "opponent_layout.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace kadoka::tetris::view {

// {
//   責務: [opponent_board_layout の実装。右側の領域に収まる縮小盤面の位置と1セルの一辺を求める]
//   処理: [1: 引数を検査する 2: 右側4分の1を領域とし、その幅と盤面高さに収まる一辺を求める 3: 縮小率を掛けて切り捨てる 4: 1未満なら空の矩形を返す 5: 右上に寄せる]
//   引数: [window_width・window_height・board_width・visible_height・shrink_num・shrink_den は宣言側の説明と同じ]
//   戻り値: [縮小盤面の外枠と1セルの一辺]
//   エラー: [いずれかの引数が1未満、または shrink_num が shrink_den を超えるなら std::invalid_argument]
// }
OpponentLayout opponent_board_layout(int window_width, int window_height, int board_width, int visible_height,
                                     int shrink_num, int shrink_den) {
    // 幅や高さが無い、または縮小率が不正な場合は位置を定義できない
    if (window_width < 1) {
        throw std::invalid_argument("window_width は1以上である必要があります");
    }
    if (window_height < 1) {
        throw std::invalid_argument("window_height は1以上である必要があります");
    }
    if (board_width < 1) {
        throw std::invalid_argument("board_width は1以上である必要があります");
    }
    if (visible_height < 1) {
        throw std::invalid_argument("visible_height は1以上である必要があります");
    }
    if (shrink_num < 1) {
        throw std::invalid_argument("shrink_num は1以上である必要があります");
    }
    if (shrink_den < 1) {
        throw std::invalid_argument("shrink_den は1以上である必要があります");
    }
    // 相手盤面は縮小のみを扱うため、縮小率は1以下でなければならない
    if (shrink_num > shrink_den) {
        throw std::invalid_argument("shrink_num は shrink_den 以下である必要があります");
    }

    // 相手盤面は右側4分の1の領域に置く（左側は自分の盤面などに使う）
    const int region_x = window_width * 3 / 4;
    const int region_width = window_width - region_x;

    // 領域の幅と高さの両方に収まる、縮小前の1セルの一辺を求める
    const int fit_by_width = region_width / board_width;
    const int fit_by_height = window_height / visible_height;
    const int fit = std::min(fit_by_width, fit_by_height);

    // 縮小率を整数の比で掛ける（積は64ビットで求めて溢れを防ぐ）
    const std::int64_t scaled =
        static_cast<std::int64_t>(fit) * static_cast<std::int64_t>(shrink_num) / static_cast<std::int64_t>(shrink_den);

    // 1セルが1ピクセルに満たない場合は描かない（外枠の幅と高さは0）
    if (scaled < 1) {
        return OpponentLayout{PixelRect{region_x, 0, 0, 0}, 0};
    }
    const int cell_size = static_cast<int>(scaled);

    // 盤面の幅と高さ（隠し行は含めない）
    const int width = board_width * cell_size;
    const int height = visible_height * cell_size;

    // 右上に寄せる。幅は領域に収まるため、x は0以上ウィンドウ幅以下になる
    return OpponentLayout{PixelRect{window_width - width, 0, width, height}, cell_size};
}

// {
//   責務: [opponent_cell_rects の実装。相手盤面の占有セルを、縮小した外枠の内側の矩形へ写す]
//   処理: [1: cell_size が1未満なら空を返す 2: 各セルの列と行が盤面内かを調べ、外れるものを除く 3: 残りを外枠の左上を原点として矩形にする]
//   引数: [visible・layout は宣言側の説明と同じ]
//   戻り値: [占有セルに対応する矩形の一覧]
//   エラー: [なし]
// }
std::vector<CellRect> opponent_cell_rects(const BoardEvaluatorInput& visible, const OpponentLayout& layout) {
    // 1セルが描けない（幅0の）レイアウトでは何も描かない
    if (layout.cell_size < 1) {
        return {};
    }

    std::vector<CellRect> rects;
    rects.reserve(visible.occupied.size());
    for (const Position& cell : visible.occupied) {
        // 可視行の外や列の外のセルは描かない（隠し行は入力に含まれない前提）
        if (cell.x < 0 || cell.x >= visible.width || cell.y < 0 || cell.y >= visible.height) {
            continue;
        }
        rects.push_back(CellRect{
            layout.board.x + cell.x * layout.cell_size,
            layout.board.y + cell.y * layout.cell_size,
            layout.cell_size,
        });
    }
    return rects;
}

// {
//   責務: [versus_opponent_cell_rects の実装。相手盤面の固定セルを、既存の変換（占有セル化・外枠・矩形化）へ順に渡す]
//   処理: [1: 相手の番号を 1 - me とする 2: 相手の盤面を const 参照で読み、occupied_cells_for_evaluator で可視行の占有を作る 3: 列数と可視行数で opponent_board_layout を呼ぶ 4: opponent_cell_rects で矩形へ写す]
//   引数: [session・me・window_width・window_height・shrink_num・shrink_den は宣言側の説明と同じ]
//   戻り値: [相手の固定セルに対応する矩形の一覧]
//   副作用: [なし]
//   エラー: [me が 0 か 1 以外、または縮小の引数が不正なら std::invalid_argument]
// }
std::vector<CellRect> versus_opponent_cell_rects(const VersusSession& session, int me, int window_width,
                                                 int window_height, int shrink_num, int shrink_den) {
    // 相手は自分の反対の番号。範囲外の me は game() が例外にする
    const int opponent = 1 - me;
    const Board& board = session.game(opponent).board();
    const BoardEvaluatorInput visible = occupied_cells_for_evaluator(board);
    const OpponentLayout layout =
        opponent_board_layout(window_width, window_height, visible.width, visible.height, shrink_num, shrink_den);
    return opponent_cell_rects(visible, layout);
}

} // namespace kadoka::tetris::view
