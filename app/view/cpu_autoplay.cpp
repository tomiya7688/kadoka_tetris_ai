#include "cpu_autoplay.hpp"

#include "kadoka/tetris/benchmark_metrics.hpp"
#include "kadoka/tetris/cpu_controller.hpp"
#include "kadoka/tetris/placement_actions.hpp"
#include "kadoka/tetris/versus_mode.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstddef>
#include <stdexcept>

namespace kadoka::tetris::view {

namespace {

/*
{
  "責務": { "max_stack_height": "盤面の占有セルのうち最も高い位置を、盤面の底からの行数として返す" },
  "処理": [
    "隠し行を含む全行を上から順に走査する",
    "占有セルを含む最初の行を見つけたら、その行の底からの高さ（総行数 - 行番号）を返す",
    "占有セルが無ければ 0 を返す"
  ],
  "引数": { "board": "調べる盤面。変更しない" },
  "戻り値": { "height": "最も高い占有行の高さ（行数）。空の盤面なら 0" },
  "副作用": { "なし": "盤面を変更しない" },
  "エラー": { "なし": "Board::occupied の範囲外アクセスは起きない（走査は盤面の範囲内）" },
  "補足": ["攻守の切替判定の入力（VersusModeInput::own_height）に使う"]
}
*/
int max_stack_height(const Board& board) {
    // 上の行から見て、最初に占有セルがある行が最も高い
    for (int y = 0; y < board.height(); ++y) {
        for (int x = 0; x < board.width(); ++x) {
            if (board.occupied(x, y)) {
                return board.height() - y;
            }
        }
    }
    return 0;
}

} // namespace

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
std::vector<runtime::SemanticAction> cpu_autoplay_actions(const Board& board, const ActivePiece& active,
                                                          const std::vector<PieceType>& next, CpuStrength strength) {
    // 単独対戦として、相手の盤面と妨害は 0 とする
    VersusModeInput situation{};
    situation.own_height = max_stack_height(board);

    // 基礎の重みは既定値を使う。保有は見ないので HoldContext は既定（保有なし）のまま
    const CpuDecision decision = decide_cpu(board, active.kind, next, BoardWeights{}, strength, situation);

    // 置ける配置が無ければ、何も操作しない
    if (!decision.placement.has_value()) {
        return {};
    }

    // 操作中のミノの現在位置から、決めた配置までの操作列を返す
    return placement_to_actions(active, decision.placement->placement);
}

// {
//   責務: [cpu_versus_actions の実装。対戦の文脈（列高・おじゃま量）を入れて decide_cpu で配置を選び、操作列へ変換する]
//   処理: [1: 自分と相手の列高・受けるおじゃま量を VersusModeInput へ入れる 2: decide_cpu で配置を選ぶ 3: 配置が無ければ空を返す 4: placement_to_actions で操作列にする]
//   引数: [session・player・strength は宣言側の説明と同じ]
//   戻り値: [操作列。置ける配置が無ければ空]
//   副作用: [なし]
//   エラー: [VersusSession::game・decide_cpu・placement_to_actions から伝播する std::invalid_argument]
// }
std::vector<runtime::SemanticAction> cpu_versus_actions(const VersusSession& session, int player,
                                                        CpuStrength strength) {
    const int opponent = 1 - player;
    const GameState& game = session.game(player);
    const GameState& opponent_game = session.game(opponent);

    // 攻守の判定に使う状況（自分と相手の列高・受けるおじゃま量）を組み立てる
    VersusModeInput situation{};
    situation.own_height = board_metrics(game.board()).stack_height;
    situation.incoming_garbage = session.result(player).incoming_garbage;
    situation.opponent_height = board_metrics(opponent_game.board()).stack_height;
    situation.opponent_incoming_garbage = session.result(opponent).incoming_garbage;

    const CpuDecision decision =
        decide_cpu(game.board(), game.active().kind, game.next_pieces(), BoardWeights{}, strength, situation);
    // 置ける候補が無ければ空の列を返す（呼び出し側は敗北として扱う）
    if (!decision.placement.has_value()) {
        return {};
    }
    return placement_to_actions(game.active(), decision.placement->placement);
}

// {
//   責務: [apply_cpu_action の実装。意味操作を GameState の移動・回転・ハードドロップへ対応づける]
//   処理: [1: 左右移動・回転・ソフトドロップは対応する操作を1回呼ぶ 2: ハードドロップは hard_drop を呼ぶ 3: Hold と未知の値は例外にする]
//   引数: [game・action は宣言側の説明と同じ]
//   戻り値: [なし]
//   副作用: [game の状態を操作に応じて変える]
//   エラー: [Hold または未知の操作なら std::invalid_argument]
// }
void apply_cpu_action(GameState& game, runtime::SemanticAction action) {
    switch (action) {
    case runtime::SemanticAction::MoveLeft:
        (void)game.move(-1);
        return;
    case runtime::SemanticAction::MoveRight:
        (void)game.move(1);
        return;
    case runtime::SemanticAction::RotateClockwise:
        (void)game.rotate(1);
        return;
    case runtime::SemanticAction::RotateCounterClockwise:
        (void)game.rotate(-1);
        return;
    case runtime::SemanticAction::SoftDrop:
        (void)game.move(0, 1);
        return;
    case runtime::SemanticAction::HardDrop:
        (void)game.hard_drop();
        return;
    case runtime::SemanticAction::Hold:
        throw std::invalid_argument("CPU の操作列は Hold を使わない");
    }
    throw std::invalid_argument("未知の操作です");
}

// {
//   責務: [advance_cpu_versus_frame の実装。ゲームオーバーの飛ばし、操作列の作り直し、先頭1件の適用、session.advance の1回呼び出しを行う]
//   処理: [1: 敗北したプレイヤーは操作列を捨てて飛ばす 2: 最後のロック ID が計画と違えば cpu_versus_actions で操作列を作り直す 3: 先頭の操作を apply_cpu_action で1件適用して取り除く 4: 両者の後に session.advance を1回呼ぶ]
//   引数: [session・queue・plan_lock_id・strength は宣言側の説明と同じ]
//   戻り値: [なし]
//   副作用: [session・queue・plan_lock_id が宣言側の説明どおりに変わる]
//   エラー: [cpu_versus_actions・apply_cpu_action から伝播する std::invalid_argument]
// }
namespace {

/*
{
  "責務": { "advance_cpu_player_once": "指定プレイヤーの CPU 操作を1件だけ適用する。敗北した盤面は操作列を捨てる" },
  "処理": [
    "ゲームオーバーなら操作列を捨てて戻る",
    "最後のロック ID が計画と違えば cpu_versus_actions で操作列を作り直す",
    "操作列の先頭を1件 apply_cpu_action で適用して取り除く"
  ],
  "引数": {
    "session": "対戦セッション。指定プレイヤーの盤面を操作する",
    "player": "CPU を動かすプレイヤー番号（0 または 1）",
    "queue": "プレイヤーごとの残り操作列。指定プレイヤーの分だけ更新する",
    "plan_lock_id": "プレイヤーごとに操作列を作った時のロック ID。指定プレイヤーの分だけ更新する",
    "strength": "CPU の強さ"
  },
  "戻り値": { "なし": "状態の更新のみを行う" },
  "副作用": { "session・queue・plan_lock_id": "指定プレイヤーの盤面と操作列が1件分変わる。session.advance は呼ばない" },
  "エラー": { "伝播": "cpu_versus_actions と apply_cpu_action から std::invalid_argument が伝播する" },
  "補足": ["呼び出し側が session.advance を1回だけ呼ぶ。advance_cpu_versus_frame と advance_human_versus_frame が共有する"]
}
*/
void advance_cpu_player_once(VersusSession& session, int player, std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                             std::array<std::optional<std::uint64_t>, 2>& plan_lock_id, CpuStrength strength) {
    GameState& game = session.game(player);
    const auto index = static_cast<std::size_t>(player);
    // 敗北した盤面は操作しない（残りの操作列も捨てる）
    if (game.game_over()) {
        queue[index].clear();
        return;
    }

    // 新しいロックがあったら（新しいミノが出たら）、盤面から操作列を作り直す
    const auto& last_lock = game.last_lock_event();
    const std::uint64_t lock_id = last_lock.has_value() ? last_lock->lock_id : 0;
    if (!plan_lock_id[index].has_value() || *plan_lock_id[index] != lock_id) {
        const std::vector<runtime::SemanticAction> planned = cpu_versus_actions(session, player, strength);
        queue[index].assign(planned.begin(), planned.end());
        plan_lock_id[index] = lock_id;
    }

    // 操作列の先頭を1件だけ適用する
    if (!queue[index].empty()) {
        apply_cpu_action(game, queue[index].front());
        queue[index].pop_front();
    }
}

} // namespace

// {
//   責務: [advance_cpu_versus_frame の実装。両プレイヤーの CPU 操作を1件ずつ適用してから session.advance を1回呼ぶ]
//   処理: [1: player 0 と 1 のそれぞれについて advance_cpu_player_once を呼ぶ 2: session.advance を1回呼ぶ]
//   引数: [session・queue・plan_lock_id・strength は宣言側の説明と同じ]
//   戻り値: [なし]
//   副作用: [session・queue・plan_lock_id が宣言側の説明どおりに変わる]
//   エラー: [advance_cpu_player_once から伝播する std::invalid_argument]
// }
void advance_cpu_versus_frame(VersusSession& session, std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                              std::array<std::optional<std::uint64_t>, 2>& plan_lock_id, CpuStrength strength) {
    for (int player = 0; player < 2; ++player) {
        advance_cpu_player_once(session, player, queue, plan_lock_id, strength);
    }

    // 両者の操作の後に1回だけ進め、新しいロックの集計と保留おじゃまの適用を行う
    session.advance();
}

// {
//   責務: [advance_human_versus_frame の実装。人間の操作を player 0 へ届いた順に適用し、player 1 の CPU 操作を1件適用してから session.advance を1回呼ぶ]
//   処理: [1: player 0 がゲームオーバーなら以降の操作を捨てる 2: 届いた順に apply_cpu_action で適用し、Hold は無視する 3: player 1 は advance_cpu_player_once で1件適用する 4: session.advance を1回呼ぶ]
//   引数: [session・human_actions・queue・plan_lock_id・strength は宣言側の説明と同じ]
//   戻り値: [なし]
//   副作用: [session・queue[1]・plan_lock_id[1] が宣言側の説明どおりに変わる]
//   エラー: [apply_cpu_action と advance_cpu_player_once から伝播する std::invalid_argument]
// }
void advance_human_versus_frame(VersusSession& session, const std::vector<runtime::SemanticAction>& human_actions,
                                std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                                std::array<std::optional<std::uint64_t>, 2>& plan_lock_id, CpuStrength strength) {
    GameState& me = session.game(0);
    for (const runtime::SemanticAction action : human_actions) {
        // 敗北した後は、残りの人間の操作を無視する（盤面を変えない）
        if (me.game_over()) {
            break;
        }
        // 対戦では保有を使わないため、Hold は無視する
        if (action == runtime::SemanticAction::Hold) {
            continue;
        }
        apply_cpu_action(me, action);
    }

    // CPU（player 1）の操作を1件だけ適用する
    advance_cpu_player_once(session, 1, queue, plan_lock_id, strength);

    // 両者の操作の後に1回だけ進める
    session.advance();
}

} // namespace kadoka::tetris::view
