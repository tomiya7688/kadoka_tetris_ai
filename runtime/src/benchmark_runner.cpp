#include "kadoka/tetris/runtime/benchmark_runner.hpp"

#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_controller.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/cpu_action_runner.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/versus_mode.hpp"

#include <cstddef>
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

} // namespace

/*
{
  "責務": { "run_benchmark_game": "1ゲームを固定シードと強さで、最大ピース数まで決定的に進めて結果を返す" },
  "処理": [
    "max_pieces が1未満なら拒否する",
    "GameState を seed で作り、ゲームオーバーでなく配置数が max_pieces 未満の間は繰り返す",
    "盤面の指標から自分の列高を求め、decide_cpu で1回分の決定を得る",
    "決定に配置が無ければ、ゲームオーバーとして終了する",
    "cpu_decision_to_commands で指令列へ変換し、順に GameState へ適用する（HardDrop で置いてロックする）",
    "行動間隔ごとに tick を進める",
    "ロック後の状態でゲームオーバーを判定し、消去行数と終了時の盤面指標を結果へ詰める"
  ],
  "引数": {
    "seed": "ミノ列を決める乱数の seed。同じ値なら同じ結果になる",
    "strength": "CPUの強さの段階",
    "max_pieces": "置くミノ数の上限。1以上"
  },
  "戻り値": { "result": "1ゲームのベンチマーク結果（BenchmarkGameResult）" },
  "副作用": { "なし": "外部状態を変更しない。ゲーム状態は関数内部に閉じる" },
  "エラー": {
    "std::invalid_argument": "max_pieces が0以下の場合",
    "伝播": "decide_cpu・cpu_decision_to_commands から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "盤面は GameState の既定（幅10・可視20行・隠し2行・NEXT 5個）、評価の重みは BoardWeights の既定値を使う",
    "攻守の判定に使う状況は、自分の列高のみを入れ、妨害と相手の盤面は0とする",
    "ホールドは扱わない",
    "同じ入力には常に同じ結果を返す"
  ]
}
*/
BenchmarkGameResult run_benchmark_game(std::uint64_t seed, CpuStrength strength, int max_pieces) {
    if (max_pieces <= 0) {
        throw std::invalid_argument("max_pieces must be positive");
    }
    const auto piece_limit = static_cast<std::uint64_t>(max_pieces);

    GameState game(seed);
    const BoardWeights base_weights{};
    std::uint64_t tick = 0;
    std::uint64_t next_sequence = 0;
    bool no_placement = false;

    // ゲームオーバーでなく、配置数が上限に達するまで1手ずつ進める
    while (!game.game_over() && game.pieces_locked() < piece_limit) {
        VersusModeInput situation{};
        situation.own_height = board_metrics(game.board()).stack_height;

        const CpuDecision decision =
            decide_cpu(game.board(), game.active().kind, game.next_pieces(), base_weights, strength, situation);
        // 置ける候補が無ければ、ゲームオーバーとして終了する
        if (!decision.placement.has_value()) {
            no_placement = true;
            break;
        }

        const std::vector<SemanticCommand> commands =
            cpu_decision_to_commands(decision, game.active(), 0, tick, next_sequence, next_sequence);
        for (const SemanticCommand& command : commands) {
            apply_action(game, command.action);
        }
        tick += static_cast<std::uint64_t>(decision.action_interval_ticks);
    }

    BenchmarkGameResult result{};
    result.placements = static_cast<int>(game.pieces_locked());
    result.lines = game.lines();
    result.game_over = game.game_over() || no_placement;
    result.reached_piece_limit = game.pieces_locked() >= piece_limit;
    result.final_metrics = board_metrics(game.board());
    return result;
}

} // namespace kadoka::tetris::runtime
