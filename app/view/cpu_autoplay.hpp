#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/tetromino.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace kadoka::tetris::view {

/*
{
  "責務": { "kVersusMaxPieces": "SDL の --versus で、各プレイヤーの配置上限（ピース数）の既定値を表す" },
  "値": "100。ベンチ CLI（app/benchmark/main_benchmark.cpp の --max-pieces）の既定と同じ値",
  "使い方": "main_sdl.cpp が VersusSession::outcome へ渡す。両者がこの数に達して決着しなければ DRAW になる",
  "副作用": "なし。定数である",
  "補足": ["値を変えるとベンチの既定とずれるため、両者を同時に変える", "上限到達の DRAW の判定はテスト（cpu_autoplay_test.cpp）で固定する"]
}
*/
constexpr int kVersusMaxPieces = 100;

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

// {
//   責務: [advance_cpu_versus_frame: 対戦表示の1フレーム分として、両プレイヤーの CPU 操作を1件ずつ適用し、VersusSession を1回進める。SDL に依存しない]
//   処理: [1: 各プレイヤーについて、ゲームオーバーなら操作列を捨てて飛ばす 2: ロック ID が進んでいれば、対戦の文脈を入れた操作列を作り直す 3: 操作列の先頭を1件だけ適用する 4: 両者の操作の後に VersusSession::advance を1回呼ぶ]
//   引数: [session: 対戦セッション。両プレイヤーの盤面を操作し、ロックの集計を進める / queue: プレイヤーごとの残り操作列。呼び出しごとに更新する / plan_lock_id: プレイヤーごとに操作列を作った時のロック ID。呼び出しごとに更新する / strength: CPU の強さ]
//   戻り値: [なし]
//   副作用: [session の盤面と集計が進む。queue の先頭が1件減るか作り直され、plan_lock_id が更新される]
//   エラー: [cpu_versus_actions と apply_cpu_action から伝播する std::invalid_argument。表示側へは伝えず、呼び出し元の例外として扱う]
//   補足: [操作列が空（置ける配置が無い）の時は、その盤面では何もしない。ゲームオーバーの判定は VersusSession の defeated に任せる。main_sdl.cpp の advance_versus_frame から呼ぶ]
// }
void advance_cpu_versus_frame(VersusSession& session, std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                              std::array<std::optional<std::uint64_t>, 2>& plan_lock_id,
                              CpuStrength strength = CpuStrength::Normal);

// {
//   責務: [advance_human_versus_frame: 人間対 CPU の表示の1フレーム分として、届いた人間の操作を player 0 へ順に適用し、CPU（player 1）の操作を1件適用してから VersusSession を1回進める。SDL に依存しない]
//   処理: [1: player 0 がゲームオーバーなら人間の操作を無視する 2: 人間の操作を届いた順に1件ずつ apply_cpu_action で適用する（Hold は無視し、途中で敗北したら残りを捨てる） 3: player 1 は advance_cpu_player_once で操作を1件だけ適用する 4: session.advance を1回呼ぶ]
//   引数: [session: 対戦セッション。player 0 と 1 の盤面を操作し、ロックの集計を進める / human_actions: このフレームに届いた人間の意味操作（届いた順）。変更しない / queue: プレイヤーごとの残り操作列。player 1 の分だけ更新する（player 0 の分は使わない） / plan_lock_id: プレイヤーごとに操作列を作った時のロック ID。player 1 の分だけ更新する / strength: CPU の強さ]
//   戻り値: [なし]
//   副作用: [session の盤面と集計が進む。queue[1] と plan_lock_id[1] が更新される。queue[0] と plan_lock_id[0] は変えない]
//   エラー: [apply_cpu_action と cpu_versus_actions から伝播する std::invalid_argument。表示側へは伝えず、呼び出し元の例外として扱う]
//   補足: [HeadlessRuntime は使わず、VersusSession の盤面へ直接適用する。人間対 CPU の表示（main_sdl.cpp の --versus-human）から呼ぶ]
// }
void advance_human_versus_frame(VersusSession& session, const std::vector<runtime::SemanticAction>& human_actions,
                                std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                                std::array<std::optional<std::uint64_t>, 2>& plan_lock_id,
                                CpuStrength strength = CpuStrength::Normal);

} // namespace kadoka::tetris::view
