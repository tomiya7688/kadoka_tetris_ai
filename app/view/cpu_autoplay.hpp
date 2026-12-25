#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/tetromino.hpp"
#include "kadoka/tetris/versus_session.hpp"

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

// {
//   責務: [cpu_versus_actions: 対戦セッションのプレイヤーについて、攻守の文脈を含めた CPU の操作列を返す純関数]
//   処理: [1: 自分と相手の列高・受けるおじゃま量を集める 2: decide_cpu で配置を選ぶ 3: 配置が無ければ空を返す 4: 配置があれば操作中のミノから placement_to_actions で操作列にする]
//   引数: [session: 対戦セッション（読むだけで変更しない） / player: CPU を動かすプレイヤー番号（0 または 1） / strength: CPU の強さ]
//   戻り値: [回転・左右移動・HardDrop の順に並ぶ操作列。置ける配置が無ければ空]
//   副作用: [なし。session と外部状態を変更しない]
//   エラー: [player が 0 か 1 以外なら VersusSession::game の std::invalid_argument。decide_cpu・placement_to_actions から伝播する場合がある]
//   補足: [run_versus_autoplay の CPU 判断と同じ入力を使う（相手の列高とおじゃま量を見る）。保有は使わない]
// }
[[nodiscard]] std::vector<runtime::SemanticAction> cpu_versus_actions(const VersusSession& session, int player,
                                                                      CpuStrength strength = CpuStrength::Normal);

// {
//   責務: [apply_cpu_action: CPU の1件の意味操作を GameState の操作へ対応づけて適用する]
//   処理: [1: 左右移動・回転・ソフトドロップは GameState の移動と回転を1回呼ぶ 2: ハードドロップは hard_drop を呼び、置いてロックする 3: Hold と未知の値は例外にする]
//   引数: [game: 適用先の対局状態（盤面・操作中のミノが変わる） / action: 適用する意味操作（cpu_autoplay_actions の要素）]
//   戻り値: [なし]
//   副作用: [game の操作中ミノ・盤面・ロック状態が操作に応じて変わる]
//   エラー: [Hold が渡された場合、または未知の操作の場合 std::invalid_argument]
//   補足: [移動・回転の失敗（置けない位置）は無視する。CPU が決めた経路なので通常は起きない。runtime の versus_autoplay と同じ対応づけである]
// }
void apply_cpu_action(GameState& game, runtime::SemanticAction action);

} // namespace kadoka::tetris::view
