#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris::view {

/*
{
  "責務": { "cpu_autoplay_actions": "盤面と操作中のミノから、CPU が次に行う操作列（意味操作の列）を純関数として返す。SDL に依存しない" },
  "処理": [
    "盤面の最大列高を求め、単独対戦の攻守状況（相手と妨害は 0）を作る",
    "decide_cpu で強さに応じた最良の配置を選ぶ",
    "配置が無ければ空の列を返す",
    "配置があれば、操作中のミノから目標配置までの操作列を placement_to_actions で返す"
  ],
  "引数": {
    "board": "配置先の盤面。変更しない",
    "active": "操作中のミノ（種類と現在位置）。操作列の出発点になる",
    "next": "ネクストのミノ列。先頭から順に先読みに使う",
    "strength": "CPU の強さ。既定は Normal"
  },
  "戻り値": { "actions": "回転・左右移動・HardDrop の順に並ぶ操作列。置ける配置が無ければ空" },
  "副作用": { "なし": "入力を変更せず、外部状態も変更しない。同じ入力には同じ結果を返す" },
  "エラー": {
    "伝播": "decide_cpu または placement_to_actions から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "操作列の最後は必ず HardDrop になる",
    "保有（Hold）は使わないため、操作列に Hold は含まれない（decide_cpu は保有を見ない）"
  ]
}
*/
[[nodiscard]] std::vector<runtime::SemanticAction> cpu_autoplay_actions(const Board& board, const ActivePiece& active,
                                                                        const std::vector<PieceType>& next,
                                                                        CpuStrength strength = CpuStrength::Normal);

} // namespace kadoka::tetris::view
