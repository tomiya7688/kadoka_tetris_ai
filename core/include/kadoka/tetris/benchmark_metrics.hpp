#pragma once

#include "kadoka/tetris/board.hpp"

namespace kadoka::tetris {

// {
//   責務: [BoardMetrics: 可視盤面から求めたCPUベンチマークの盤面指標を保持する]
//   フィールド: [stack_height: 可視盤面の最大列高 holes: 各列の最上段より下にある空セル数 bumpiness: 隣接列高差の合計]
//   処理: [board_metricsの計算結果を不変の値として呼び出し元へ渡す]
//   補足: [旧版 src/tetris/benchmark/board_metrics.py の VisibleBoardMetrics と同じ定義とする]
// }
struct BoardMetrics {
    int stack_height{};
    int holes{};
    int bumpiness{};

    friend constexpr bool operator==(BoardMetrics, BoardMetrics) = default;
};

// {
//   責務: [board_metrics: 盤面の可視領域から高さ・穴・凹凸を数える]
//   処理: [1: 列ごとに可視領域の最上の占有セルを探し、列高を求める 2: その最上段より下の空セルを穴として数える 3: 隣接列の高さ差を合計して凹凸とする]
//   引数: [board: 指標を求める盤面。隠し行の占有は数えない]
//   戻り値: [stack_height、holes、bumpinessを持つBoardMetrics。空盤面は全て0]
//   副作用: [盤面を変更しない]
//   エラー: [盤面内の座標だけを参照するため、例外を送出しない]
//   補足: [列高は board.height() から最上段の行番号を引いた値とする。旧版の可視行の原点（上端0）と一致する]
// }
[[nodiscard]] BoardMetrics board_metrics(const Board& board);

} // namespace kadoka::tetris
