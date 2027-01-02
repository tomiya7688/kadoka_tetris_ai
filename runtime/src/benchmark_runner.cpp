#include "kadoka/tetris/runtime/benchmark_runner.hpp"

#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_controller.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/cpu_action_runner.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/versus_mode.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstddef>
#include <cstdint>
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
        throw std::invalid_argument("benchmark runner does not use hold");
    }
    throw std::invalid_argument("unknown semantic action");
}

/*
{
  "責務": { "step_cpu_player": "VersusSession の指定プレイヤーについて、CPU の1手を決めて盤面へ適用する" },
  "処理": [
    "自分の列高と、相手の文脈（受けるおじゃま量・相手の列高・相手に届くおじゃま量）を VersusModeInput へ入れる",
    "decide_cpu で1回分の決定を得る。評価の重みは weights を使う。置ける候補が無ければ false を返す",
    "cpu_decision_to_commands で指令列へ変換し、順に GameState へ適用する（HardDrop で置いてロックする）",
    "行動間隔ごとに tick を進める"
  ],
  "引数": {
    "session": "対戦セッション。盤面の操作先であり、受けるおじゃま量などの集計元",
    "player": "CPU を動かすプレイヤー番号（0 または 1）",
    "strength": "CPUの強さの段階",
    "weights": "盤面評価に使う重み（BoardWeights）。呼び出し側から受け取った値をそのまま使う",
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
bool step_cpu_player(VersusSession& session, int player, CpuStrength strength, const BoardWeights& weights,
                     std::uint64_t& tick, std::uint64_t& next_sequence) {
    const int opponent = 1 - player;
    GameState& game = session.game(player);
    const GameState& opponent_game = session.game(opponent);

    VersusModeInput situation{};
    situation.own_height = board_metrics(game.board()).stack_height;
    situation.incoming_garbage = session.result(player).incoming_garbage;
    situation.opponent_height = board_metrics(opponent_game.board()).stack_height;
    situation.opponent_incoming_garbage = session.result(opponent).incoming_garbage;

    const CpuDecision decision =
        decide_cpu(game.board(), game.active().kind, game.next_pieces(), weights, strength, situation);
    // 置ける候補が無ければ、呼び出し側へ知らせる
    if (!decision.placement.has_value()) {
        return false;
    }

    const std::vector<SemanticCommand> commands =
        cpu_decision_to_commands(decision, game.active(), 0, tick, next_sequence, next_sequence);
    for (const SemanticCommand& command : commands) {
        apply_action(game, command.action);
    }
    tick += static_cast<std::uint64_t>(decision.action_interval_ticks);
    return true;
}

} // namespace

/*
{
  "責務": { "run_benchmark_game": "1ゲームを固定シードと強さで、最大ピース数まで決定的に進めて結果を返す" },
  "処理": [
    "max_pieces が1未満なら拒否する",
    "プレイヤー0を自分（seed）、プレイヤー1を相手（seed + 1000）として VersusSession で対にする",
    "自分がゲームオーバーでなく配置数が max_pieces 未満の間、次を繰り返す",
    "自分の CPU が1手進める。置ける候補が無ければゲームオーバーとして終了する",
    "相手が生存していれば、相手の CPU も1手進める（相手の攻撃は VersusSession が自分の保留おじゃまへ積む）",
    "VersusSession::advance でロックを集計し、保留おじゃまを適用する",
    "終了時に消去行数と盤面指標を結果へ詰める"
  ],
  "引数": {
    "seed": "ミノ列を決める乱数の seed。同じ値なら同じ結果になる。相手と保留おじゃまの穴列にも派生して使う",
    "strength": "CPUの強さの段階（自分と相手で同じ強さ）",
    "max_pieces": "置くミノ数の上限。1以上",
    "weights": "盤面評価に使う重み（BoardWeights）。省略時は BoardWeights の既定値を使う。自分と相手の両方に同じ重みを使う"
  },
  "戻り値": { "result": "1ゲームのベンチマーク結果（BenchmarkGameResult）" },
  "副作用": { "なし": "外部状態を変更しない。ゲーム状態は関数内部に閉じる" },
  "エラー": {
    "std::invalid_argument": "max_pieces が0以下の場合",
    "伝播": "decide_cpu・cpu_decision_to_commands から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "盤面は GameState の既定（幅10・可視20行・隠し2行・NEXT 5個）を使う。評価の重みは weights を使う（省略時は既定値）",
    "相手は同じ強さの CPU を別シードで動かし、その攻撃量を受けるおじゃまとして自分へ渡す",
    "相手がゲームオーバーになった後は相手の手を進めず、攻撃も増えない",
    "ホールドは扱わない",
    "同じ入力には常に同じ結果を返す"
  ]
}
*/
BenchmarkGameResult run_benchmark_game(std::uint64_t seed, CpuStrength strength, int max_pieces,
                                       const BoardWeights& weights) {
    if (max_pieces <= 0) {
        throw std::invalid_argument("max_pieces must be positive");
    }
    const auto piece_limit = static_cast<std::uint64_t>(max_pieces);

    // 相手は別シードの同じ強さの CPU とし、保留おじゃまの穴列も seed から決める
    constexpr std::uint64_t kOpponentSeedOffset = 1000;
    VersusSession session(GameState(seed), GameState(seed + kOpponentSeedOffset), seed);

    std::uint64_t tick = 0;
    std::uint64_t next_sequence = 0;
    std::uint64_t opponent_tick = 0;
    std::uint64_t opponent_next_sequence = 0;
    bool no_placement = false;

    // ゲームオーバーでなく、配置数が上限に達するまで1手ずつ進める
    while (!session.game(0).game_over() && session.game(0).pieces_locked() < piece_limit) {
        // 自分の CPU が置けなければ、ゲームオーバーとして終了する
        if (!step_cpu_player(session, 0, strength, weights, tick, next_sequence)) {
            no_placement = true;
            break;
        }

        // 相手が生存していれば、相手も1手進めて攻撃を発生させる
        if (!session.game(1).game_over()) {
            (void)step_cpu_player(session, 1, strength, weights, opponent_tick, opponent_next_sequence);
        }

        session.advance();
    }

    const GameState& game = session.game(0);
    BenchmarkGameResult result{};
    result.placements = static_cast<int>(game.pieces_locked());
    result.lines = game.lines();
    result.game_over = game.game_over() || no_placement;
    result.reached_piece_limit = game.pieces_locked() >= piece_limit;
    result.final_metrics = board_metrics(game.board());
    return result;
}

} // namespace kadoka::tetris::runtime
