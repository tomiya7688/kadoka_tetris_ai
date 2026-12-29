#pragma once

#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris {

// {
//   責務: [既定値: 旧版 VisiblePerfectClearReadinessEvaluator の探索範囲の既定値を保持する]
//   フィールド: [kDefaultMaxCompletionPieces: 補完に使う仮想ミノの最大数 kDefaultMaxTargetRows: 完成対象とする下段の最大行数]
//   処理: [既定引数として perfect_clear_readiness_score に渡す]
//   補足: [旧版の値 3 と 4 をそのまま移した。値を変える場合は旧版と合わせて判断する]
// }
inline constexpr int kDefaultMaxCompletionPieces = 3;
inline constexpr int kDefaultMaxTargetRows = 4;

// {
//   責務: [perfect_clear_readiness_score: 可視の固定セルから、少数の仮想ミノでパーフェクトクリアに届くかを点数化する]
//   処理: [1: 探索範囲の引数を検証する 2: 空の盤面または盤面寸法が1未満なら0を返す 3: 仮想ミノ数を1から上限まで順に試す 4: 対象行数が探索範囲内で、固定セルが下段の対象領域に収まるか調べる 5: 残りセルを仮想ミノで埋められ、途中で行が完成しない順序があるか探索する 6: 最初に成立した仮想ミノ数から点数を求める 7: どれも成立しなければ0を返す]
//   引数: {
//     "cells": "固定済みの可視セルの座標の列。重複は無視する",
//     "width": "盤面の列数（1以上）",
//     "height": "盤面の表示行数（1以上）。下端の行が height - 1 になる",
//     "max_completion_pieces": "仮想ミノの最大数（1以上）。既定値は kDefaultMaxCompletionPieces",
//     "max_target_rows": "完成対象とする下段の最大行数（1以上）。既定値は kDefaultMaxTargetRows"
//   }
//   戻り値: [準備度の点数。0から max_completion_pieces までの整数。仮想ミノ数が p のとき max_completion_pieces + 1 - p を返し、成立しなければ0]
//   副作用: [なし。引数を変更せず、乱数や外部状態を使わない]
//   エラー: [max_completion_pieces または max_target_rows が0以下なら std::invalid_argument を送出する]
//   補足: [旧版 Python の score と同じ判定条件・同じ点数を用いる。盤面の隠し行や未知の将来ミノは扱わず、可視セルの幾何だけを見る]
//   補足: [空の cells は旧版と同じく0を返す。準備度の最大値は仮想ミノ1個で完成する場合の max_completion_pieces とする]
// }
[[nodiscard]] int perfect_clear_readiness_score(const std::vector<Position>& cells, int width, int height,
                                                int max_completion_pieces = kDefaultMaxCompletionPieces,
                                                int max_target_rows = kDefaultMaxTargetRows);

} // namespace kadoka::tetris
