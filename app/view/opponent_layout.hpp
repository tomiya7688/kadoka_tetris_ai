#pragma once

#include "board_layout.hpp"
#include "hud_layout.hpp"

#include "kadoka/tetris/board_occupancy.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <vector>

namespace kadoka::tetris::view {

// {
//   責務: [OpponentLayout: 相手盤面を縮小して描く外枠と、縮小後の1セルの一辺を保持する]
//   フィールド: [board: 相手盤面の外枠（ピクセル、幅・高さが0なら描かない） cell_size: 縮小後の1セルの一辺（ピクセル、0なら描かない）]
//   処理: [描画側が外枠と1セルの大きさをそのまま使えるように値を保持する]
//   補足: [SDL に依存しない。描画ライブラリの型へは描画側で変換する]
// }
struct OpponentLayout {
    PixelRect board{};
    int cell_size{};
};

// {
//   責務: [opponent_board_layout: ウィンドウ幅と高さから、相手盤面を右側の小さい領域に縮小して置く位置を求める純関数]
//   処理: [1: 引数を検査する 2: 右側4分の1の領域の幅を求める 3: 領域の幅と盤面高さに収まる1セルの一辺を求め、縮小率 shrink_num / shrink_den を整数で掛ける（切り捨て） 4: 1セルが1ピクセル未満なら幅と高さが0の矩形を返す 5: 盤面を右上（y=0）に寄せて置く]
//   引数: [window_width・window_height: ウィンドウの幅と高さ（ピクセル、1以上） / board_width: 盤面の列数（1以上） / visible_height: 可視行数（1以上、隠し行を含まない） / shrink_num・shrink_den: 縮小率の分子と分母（いずれも1以上で、shrink_num は shrink_den 以下。例: 1/2 なら半分）]
//   戻り値: [相手盤面の外枠と縮小後の1セルの一辺。外枠は必ずウィンドウの内側に収まる]
//   副作用: [なし]
//   エラー: [window_width・window_height・board_width・visible_height・shrink_num・shrink_den のいずれかが1未満、または shrink_num が shrink_den を超えるとき std::invalid_argument]
//   補足: [縮小後の幅は board_width 掛ける cell_size、高さは visible_height 掛ける cell_size。隠し行は高さに含めない。縮小後の1セルが1ピクセル未満になる狭いウィンドウでは描画対象を空にする（幅0の扱い）。左側の盤面との重なりは検査しない]
// }
[[nodiscard]] OpponentLayout opponent_board_layout(int window_width, int window_height, int board_width,
                                                   int visible_height, int shrink_num, int shrink_den);

// {
//   責務: [opponent_cell_rects: 相手盤面の可視行の占有セルを、縮小後の描画用の矩形一覧へ変換する純関数]
//   処理: [1: 1セルの一辺が0なら空を返す 2: 各占有セルのうち列と可視行の範囲外のものを除く 3: 残りを layout.board の左上を原点とする矩形へ写す]
//   引数: [visible: 相手盤面の占有（呼び出し側が用意する。座標は可視行の上端を0とする） / layout: opponent_board_layout の結果]
//   戻り値: [占有セルに対応する矩形の一覧。セルが無い、または描画しないレイアウトなら空]
//   副作用: [なし]
//   エラー: [なし。範囲外のセルは例外にせず描かない]
//   補足: [隠し行のセルは visible に含まれない前提で、範囲外の行は読み飛ばす。矩形の一辺は layout.cell_size で、盤面の高さ visible.height 行ぶんに収まる]
// }
[[nodiscard]] std::vector<CellRect> opponent_cell_rects(const BoardEvaluatorInput& visible,
                                                        const OpponentLayout& layout);

// {
//   責務: [versus_opponent_cell_rects: 対戦セッションの相手盤面の固定セルを、右上の縮小盤面の矩形一覧へ変換する]
//   処理: [1: 相手の番号を 1 - me で求める 2: 相手の盤面から occupied_cells_for_evaluator で可視行の占有セルを作る 3: 盤面の列数と可視行数から opponent_board_layout で外枠を求める 4: opponent_cell_rects で矩形へ写す]
//   引数: [session: 対戦セッション（盤面を読むだけで変更しない） / me: 自分のプレイヤー番号（0 または 1） / window_width・window_height: ウィンドウの幅と高さ（ピクセル、1以上） / shrink_num・shrink_den: 縮小率の分子と分母（opponent_board_layout と同じ条件）]
//   戻り値: [相手の固定セルに対応する矩形の一覧。セルが無い、または描画しない寸法なら空]
//   副作用: [なし。session の状態は変えない]
//   エラー: [me が 0 か 1 以外なら VersusSession::game の std::invalid_argument。縮小率や寸法が不正なら opponent_board_layout の std::invalid_argument]
//   補足: [相手の操作中のミノ・ホールド・NEXT は含めない（SDL2画面設計.md の決定事項7）。隠し行は occupied_cells_for_evaluator で除外される]
// }
[[nodiscard]] std::vector<CellRect> versus_opponent_cell_rects(const VersusSession& session, int me, int window_width,
                                                               int window_height, int shrink_num, int shrink_den);

} // namespace kadoka::tetris::view
