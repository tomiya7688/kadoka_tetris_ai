#include "kadoka/tetris/runtime/versus_autoplay.hpp"

#include "kadoka/tetris/benchmark_metrics.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_controller.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/cpu_action_runner.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/versus_mode.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

namespace kadoka::tetris::runtime {

namespace {

/*
{
  "責務": { "apply_action": "1件の意味操作を GameState の操作へ対応づけて適用する" },
  "処理": [
    "左右移動・回転・ソフトドロップは GameState の移動と回転を1回呼ぶ",
    "ハードドロップは GameState::hard_drop を呼び、置いてロックする",
    "ホールドは扱わず、拒否する"
  ],
  "引数": {
    "game": "適用先の対局状態",
    "action": "適用する操作"
  },
  "戻り値": [],
  "副作用": { "game": "操作中ミノ・盤面・ロック状態が操作に応じて変わる" },
  "エラー": {
    "std::invalid_argument": "Hold が渡された場合、または未知の操作の場合"
  },
  "補足": ["移動・回転の失敗（置けない位置）は無視する。CPUの決定した経路なので通常は起きない"]
}
*/
void apply_action(GameState& game, SemanticAction action) {
    switch (action) {
    case SemanticAction::MoveLeft:
        (void)game.move(-1);
        return;
    case SemanticAction::MoveRight:
        (void)game.move(1);
        return;
    case SemanticAction::RotateClockwise:
        (void)game.rotate(1);
        return;
    case SemanticAction::RotateCounterClockwise:
        (void)game.rotate(-1);
        return;
    case SemanticAction::SoftDrop:
        (void)game.move(0, 1);
        return;
    case SemanticAction::HardDrop:
        (void)game.hard_drop();
        return;
    case SemanticAction::Hold:
        throw std::invalid_argument("versus autoplay does not use hold");
    }
    throw std::invalid_argument("unknown semantic action");
}

/*
{
  "責務": { "step_cpu_player": "VersusSession の指定プレイヤーについて、CPU の1手を決めて盤面へ適用する" },
  "処理": [
    "自分の列高と、相手の文脈（受けるおじゃま量・相手の列高・相手に届くおじゃま量）を VersusModeInput へ入れる",
    "decide_cpu で1回分の決定を得る。置ける候補が無ければ false を返す",
    "cpu_decision_to_commands で指令列へ変換し、順に GameState へ適用する（HardDrop で置いてロックする）",
    "行動間隔ごとに tick を進める"
  ],
  "引数": {
    "session": "対戦セッション。盤面の操作先であり、受けるおじゃま量などの集計元",
    "player": "CPU を動かすプレイヤー番号（0 または 1）",
    "strength": "CPUの強さの段階",
    "tick": "行動の時刻。行動間隔ごとに進める",
    "next_sequence": "指令の連番。指令ごとに進める"
  },
  "戻り値": { "placed": "置ける候補があり1手進めたら true、無ければ false" },
  "副作用": {
    "session": "指定プレイヤーの盤面を操作する。ロックの集計は呼び出し側の advance で行う",
    "tick・next_sequence": "進める"
  },
  "エラー": {
    "std::invalid_argument": "decide_cpu・cpu_decision_to_commands から伝播する場合がある"
  },
  "補足": ["相手の文脈は VersusSession の集計から読むだけで、相手の盤面は変えない"]
}
*/
bool step_cpu_player(VersusSession& session, int player, CpuStrength strength, std::uint64_t& tick,
                     std::uint64_t& next_sequence) {
    const int opponent = 1 - player;
    GameState& game = session.game(player);
    const GameState& opponent_game = session.game(opponent);

    // 攻守の判定に使う状況（自分と相手の列高・受けるおじゃま量）を組み立てる
    VersusModeInput situation{};
    situation.own_height = board_metrics(game.board()).stack_height;
    situation.incoming_garbage = session.result(player).incoming_garbage;
    situation.opponent_height = board_metrics(opponent_game.board()).stack_height;
    situation.opponent_incoming_garbage = session.result(opponent).incoming_garbage;

    const BoardWeights base_weights{};
    const CpuDecision decision =
        decide_cpu(game.board(), game.active().kind, game.next_pieces(), base_weights, strength, situation);
    // 置ける候補が無ければ、呼び出し側へ知らせる
    if (!decision.placement.has_value()) {
        return false;
    }

    const std::vector<SemanticCommand> commands =
        cpu_decision_to_commands(decision, game.active(), player, tick, next_sequence, next_sequence);
    for (const SemanticCommand& command : commands) {
        apply_action(game, command.action);
    }
    tick += static_cast<std::uint64_t>(decision.action_interval_ticks);
    return true;
}

} // namespace

/*
{
  "責務": { "decide_versus_winner": "両プレイヤーの敗北状態から勝者を決める純関数" },
  "処理": [
    "両者が敗北、または両者が生存なら引き分けとして empty を返す",
    "片方だけが敗北した時は、もう片方のプレイヤー番号を返す"
  ],
  "引数": {
    "lost0": "プレイヤー0が敗北（ゲームオーバー、または置ける候補が無い）したか",
    "lost1": "プレイヤー1が敗北したか"
  },
  "戻り値": { "winner": "勝者のプレイヤー番号。引き分けなら empty" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["上限ピース数・tick 上限に達した時の判定は呼び出し側が行い、両者生存として渡す"]
}
*/
std::optional<int> decide_versus_winner(bool lost0, bool lost1) noexcept {
    // 勝敗の規則は core の decide_winner_by_defeat に一本化しており、ここは呼び出すだけにする
    return kadoka::tetris::decide_winner_by_defeat(lost0, lost1);
}

/*
{
  "責務": { "run_versus_autoplay": "2プレイヤーを同じ強さのCPUで自動対戦させ、勝者・総ピース数・攻撃量の合計を返す純関数（tick 上限による時間切れを含む）" },
  "処理": [
    "max_pieces が1未満なら拒否する。max_ticks が0なら拒否する",
    "プレイヤー0を seed、プレイヤー1を seed + 1000 の GameState として VersusSession で対にする",
    "両者が生存し、総ピース数が max_pieces 未満で、経過 tick（両プレイヤーの行動時刻の大きい方）が max_ticks 未満の間、次を繰り返す",
    "生存しているプレイヤーごとに、CPU の1手を進める（置ける候補が無ければ敗北とする）。総ピース数または経過 tick が上限に達したら、以降のプレイヤーは手を進めない",
    "VersusSession::advance でロックを集計し、保留おじゃまを適用する",
    "敗北状態から decide_versus_winner で勝者を決める。上限に達して両者生存なら引き分けになる",
    "勝者・両者の攻撃量の合計・総ピース数・経過 tick を結果へ詰める"
  ],
  "引数": {
    "seed": "ミノ列と穴列を決める乱数の seed。同じ値なら同じ結果になる",
    "strength": "CPUの強さの段階（両プレイヤーで同じ強さ）",
    "max_pieces": "両プレイヤーの総ピース数の上限。1以上",
    "max_ticks": "経過 tick の上限（既定は無制限で、従来と同じ結果になる）。1以上。経過 tick は両プレイヤーの行動時刻のうち大きい方で、呼び出し側が実行側で数える"
  },
  "戻り値": { "result": "対戦1局の結果（VersusAutoplayResult）" },
  "副作用": { "なし": "外部状態を変更しない。ゲーム状態は関数内部に閉じる" },
  "エラー": {
    "std::invalid_argument": "max_pieces が0以下、または max_ticks が0の場合",
    "伝播": "decide_cpu・cpu_decision_to_commands から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "盤面は GameState の既定、評価の重みは BoardWeights の既定値を使う",
    "ホールドは扱わない",
    "総ピース数が上限に達した時点で、残りのプレイヤーは手を進めない（総ピース数は上限を超えない）",
    "tick 上限に達しても決着していなければ引き分けになる。tick 上限の時点で既に片方が敗北していれば、その勝者を返す",
    "tick 上限は超えない。行動の終わり時刻が上限を超える行動は始めないため、ticks_used は max_ticks 以下の実際の値を返す",
    "同じ入力には常に同じ結果を返す"
  ]
}
*/
VersusAutoplayResult run_versus_autoplay(std::uint64_t seed, CpuStrength strength, int max_pieces,
                                         std::uint64_t max_ticks) {
    if (max_pieces <= 0) {
        throw std::invalid_argument("max_pieces must be positive");
    }
    // tick 上限が0だと1手も進めずに引き分けになるため、拒否する
    if (max_ticks == 0) {
        throw std::invalid_argument("max_ticks must be positive");
    }
    const auto piece_limit = static_cast<std::uint64_t>(max_pieces);

    // 相手は別シードの同じ強さの CPU とし、保留おじゃまの穴列も seed から決める
    constexpr std::uint64_t kOpponentSeedOffset = 1000;
    VersusSession session(GameState(seed), GameState(seed + kOpponentSeedOffset), seed);

    // プレイヤーごとの行動時刻と指令の連番
    std::array<std::uint64_t, 2> tick{};
    std::array<std::uint64_t, 2> next_sequence{};
    // 置ける候補が無く敗北したプレイヤーを記録する
    std::array<bool, 2> no_placement{};

    // 敗北状態（ゲームオーバー、または置ける候補が無い）を読む
    const auto lost = [&](int player) {
        const auto index = static_cast<std::size_t>(player);
        return session.game(player).game_over() || no_placement[index];
    };
    // 両プレイヤーの置いたミノ数の合計を読む
    const auto total_pieces = [&]() {
        return static_cast<std::uint64_t>(session.game(0).pieces_locked()) +
               static_cast<std::uint64_t>(session.game(1).pieces_locked());
    };

    // 経過 tick は両プレイヤーの行動時刻のうち大きい方とする（実行側で数える）
    const auto elapsed_ticks = [&]() {
        return std::max(tick[0], tick[1]);
    };

    // CPU の行動間隔は強さから決まる（decide_cpu も同じ値を使う）。行動の前に終わり時刻を求めるため先に読む
    const auto interval = static_cast<std::uint64_t>(search_profile_for(strength).action_interval_ticks);
    // 行動の終わり時刻（行動時刻 + 行動間隔）が tick 上限以内で、生存しているプレイヤーなら行動できる
    const auto can_act = [&](int player) {
        const auto index = static_cast<std::size_t>(player);
        return !lost(player) && tick[index] + interval <= max_ticks;
    };

    // どちらかが敗北するか、総ピース数または tick 上限に達するまで1手ずつ進める
    while (!lost(0) && !lost(1) && total_pieces() < piece_limit && (can_act(0) || can_act(1))) {
        for (int player = 0; player < 2; ++player) {
            // 総ピース数が上限に達したら、以降のプレイヤーは手を進めない
            if (total_pieces() >= piece_limit) {
                break;
            }
            // 終わり時刻が tick 上限を超える行動は始めない（経過 tick を上限以下に保つ）
            if (!can_act(player)) {
                continue;
            }
            const auto index = static_cast<std::size_t>(player);
            if (!step_cpu_player(session, player, strength, tick[index], next_sequence[index])) {
                no_placement[index] = true;
            }
        }

        // 今回のロックを集計し、保留おじゃまを防御側へ適用する
        session.advance();
    }

    VersusAutoplayResult result{};
    result.winner = decide_versus_winner(lost(0), lost(1));
    result.total_pieces = static_cast<int>(total_pieces());
    result.outgoing_attack = {session.result(0).outgoing_attack, session.result(1).outgoing_attack};
    result.ticks_used = elapsed_ticks();
    return result;
}

} // namespace kadoka::tetris::runtime
