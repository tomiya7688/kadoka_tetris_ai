#pragma once

#include "kadoka/tetris/benchmark_metrics.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_controller.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/cpu_action_runner.hpp"
#include "kadoka/tetris/runtime/versus_autoplay.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/versus_mode.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "MirroredVersusResult": "同じ seed の2人を座席で入れ替えた2局（通常・反転）の結果を保持する" },
  "フィールド": {
    "normal": "seed 側を player 0 に置いた対戦結果",
    "mirrored": "seed 側を player 1 に置いた対戦結果（座席を入れ替えた局）"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": ["2局は同じ garbage seed を使う。盤面の seed は座席に付いて移動する"]
}
*/
struct MirroredVersusResult {
    VersusAutoplayResult normal{};
    VersusAutoplayResult mirrored{};
};

/*
{
  "責務": { "SeatTally": "2局の勝者を座席（player 番号）ごとに数えた集計を保持する" },
  "フィールド": {
    "first_wins": "player 0 が勝った局数",
    "second_wins": "player 1 が勝った局数",
    "draws": "引き分けの局数"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": ["先後（座席）の差を見るための集計で、局の並び順に依存しない"]
}
*/
struct SeatTally {
    int first_wins{0};
    int second_wins{0};
    int draws{0};
};

namespace detail {

/*
{
  "責務": { "apply_seat_action": "1件の意味操作を GameState の操作へ対応づけて適用する（座席対戦用）" },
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
  "補足": ["versus_autoplay.cpp の apply_action と同じ対応にする（無名空間の内部関数のため複製している）"]
}
*/
inline void apply_seat_action(GameState& game, SemanticAction action) {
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
  "責務": { "step_seat_player": "VersusSession の指定プレイヤーについて、CPU の1手を決めて盤面へ適用する（座席対戦用）" },
  "処理": [
    "自分の列高と、相手の文脈を VersusModeInput へ入れる",
    "decide_cpu で1回分の決定を得る。置ける候補が無ければ false を返す",
    "cpu_decision_to_commands で指令列へ変換し、順に GameState へ適用する",
    "行動間隔ごとに tick を進める"
  ],
  "引数": {
    "session": "対戦セッション。盤面の操作先",
    "player": "CPU を動かすプレイヤー番号（0 または 1）",
    "strength": "CPUの強さの段階",
    "tick": "行動の時刻",
    "next_sequence": "指令の連番"
  },
  "戻り値": { "placed": "置ける候補があり1手進めたら true、無ければ false" },
  "副作用": {
    "session": "指定プレイヤーの盤面を操作する",
    "tick・next_sequence": "進める"
  },
  "エラー": {
    "std::invalid_argument": "decide_cpu・cpu_decision_to_commands から伝播する場合がある"
  },
  "補足": ["versus_autoplay.cpp の step_cpu_player と同じ手順にする（無名空間の内部関数のため複製している）"]
}
*/
inline bool step_seat_player(VersusSession& session, int player, CpuStrength strength, std::uint64_t& tick,
                             std::uint64_t& next_sequence) {
    const int opponent = 1 - player;
    GameState& game = session.game(player);
    const GameState& opponent_game = session.game(opponent);

    VersusModeInput situation{};
    situation.own_height = board_metrics(game.board()).stack_height;
    situation.incoming_garbage = session.result(player).incoming_garbage;
    situation.opponent_height = board_metrics(opponent_game.board()).stack_height;
    situation.opponent_incoming_garbage = session.result(opponent).incoming_garbage;

    const BoardWeights base_weights{};
    const CpuDecision decision =
        decide_cpu(game.board(), game.active().kind, game.next_pieces(), base_weights, strength, situation);
    if (!decision.placement.has_value()) {
        return false;
    }

    const std::vector<SemanticCommand> commands =
        cpu_decision_to_commands(decision, game.active(), player, tick, next_sequence, next_sequence);
    for (const SemanticCommand& command : commands) {
        apply_seat_action(game, command.action);
    }
    tick += static_cast<std::uint64_t>(decision.action_interval_ticks);
    return true;
}

} // namespace detail

/*
{
  "責務": { "run_seated_versus": "指定した2つの盤面を player 0 と player 1 に置いて自動対戦させ、結果を返す純関数" },
  "処理": [
    "max_pieces が0以下なら拒否する。max_ticks が0なら拒否する",
    "first を player 0、second を player 1 として VersusSession で対にする。garbage_seed は保留おじゃまの穴列に使う",
    "両者が生存し、総ピース数と経過 tick が上限に届かない間、生存プレイヤーごとに CPU の1手を進めて advance する",
    "敗北状態から decide_versus_winner で勝者を決め、結果へ詰める"
  ],
  "引数": {
    "first": "player 0 の初期状態",
    "second": "player 1 の初期状態",
    "garbage_seed": "保留おじゃまの穴列を決める seed",
    "strength": "CPUの強さの段階（両プレイヤーで同じ強さ）",
    "max_pieces": "総ピース数の上限。1以上",
    "max_ticks": "経過 tick の上限。1以上"
  },
  "戻り値": { "result": "対戦1局の結果（VersusAutoplayResult）" },
  "副作用": { "なし": "引数の値を複製して使い、外部状態を変更しない" },
  "エラー": {
    "std::invalid_argument": "max_pieces が0以下、または max_ticks が0の場合"
  },
  "補足": [
    "run_versus_autoplay と同じ規則で、座席だけを指定できるようにした版",
    "同じ入力には常に同じ結果を返す"
  ]
}
*/
inline VersusAutoplayResult run_seated_versus(GameState first, GameState second, std::uint64_t garbage_seed,
                                              CpuStrength strength, int max_pieces, std::uint64_t max_ticks) {
    if (max_pieces <= 0) {
        throw std::invalid_argument("max_pieces must be positive");
    }
    if (max_ticks == 0) {
        throw std::invalid_argument("max_ticks must be positive");
    }
    const auto piece_limit = static_cast<std::uint64_t>(max_pieces);

    VersusSession session(std::move(first), std::move(second), garbage_seed);

    std::array<std::uint64_t, 2> tick{};
    std::array<std::uint64_t, 2> next_sequence{};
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
    // 経過 tick は両プレイヤーの行動時刻のうち大きい方とする
    const auto elapsed_ticks = [&]() { return std::max(tick[0], tick[1]); };

    const auto interval = static_cast<std::uint64_t>(search_profile_for(strength).action_interval_ticks);
    // 行動の終わり時刻が tick 上限以内で、生存しているプレイヤーなら行動できる
    const auto can_act = [&](int player) {
        const auto index = static_cast<std::size_t>(player);
        return !lost(player) && tick[index] + interval <= max_ticks;
    };

    while (!lost(0) && !lost(1) && total_pieces() < piece_limit && (can_act(0) || can_act(1))) {
        for (int player = 0; player < 2; ++player) {
            if (total_pieces() >= piece_limit) {
                break;
            }
            if (!can_act(player)) {
                continue;
            }
            const auto index = static_cast<std::size_t>(player);
            if (!detail::step_seat_player(session, player, strength, tick[index], next_sequence[index])) {
                no_placement[index] = true;
            }
        }
        session.advance();
    }

    VersusAutoplayResult result{};
    result.winner = decide_versus_winner(lost(0), lost(1));
    result.total_pieces = static_cast<int>(total_pieces());
    result.outgoing_attack = {session.result(0).outgoing_attack, session.result(1).outgoing_attack};
    result.ticks_used = elapsed_ticks();
    return result;
}

/*
{
  "責務": { "run_mirrored_versus": "同じ seed の2人を座席で入れ替えて2局対戦させ、両方の結果を返す" },
  "処理": [
    "seed を player 0 の盤面、seed + 1000 を player 1 の盤面として通常局を行う",
    "同じ garbage seed のまま、盤面の座席を入れ替えた反転局を行う",
    "2局の結果を MirroredVersusResult へ詰める"
  ],
  "引数": {
    "seed": "盤面と穴列を決める seed。同じ値なら同じ結果になる",
    "strength": "CPUの強さの段階",
    "max_pieces": "1局の総ピース数の上限。1以上",
    "max_ticks": "1局の経過 tick の上限。1以上"
  },
  "戻り値": { "result": "通常局と反転局の結果（MirroredVersusResult）" },
  "副作用": { "なし": "外部状態を変更しない" },
  "エラー": {
    "std::invalid_argument": "run_seated_versus から伝播する場合がある"
  },
  "補足": ["相手の盤面の seed は run_versus_autoplay と同じく seed + 1000 にする"]
}
*/
inline MirroredVersusResult run_mirrored_versus(std::uint64_t seed, CpuStrength strength, int max_pieces,
                                                std::uint64_t max_ticks) {
    constexpr std::uint64_t kOpponentSeedOffset = 1000;
    MirroredVersusResult result{};
    result.normal = run_seated_versus(GameState(seed), GameState(seed + kOpponentSeedOffset), seed, strength,
                                      max_pieces, max_ticks);
    result.mirrored = run_seated_versus(GameState(seed + kOpponentSeedOffset), GameState(seed), seed, strength,
                                        max_pieces, max_ticks);
    return result;
}

/*
{
  "責務": { "tally_seats": "2局の勝者を座席ごとに数える" },
  "処理": [
    "通常局と反転局の勝者を順に見る",
    "player 0 の勝ちは first_wins、player 1 の勝ちは second_wins、引き分けは draws に数える"
  ],
  "引数": {
    "result": "通常局と反転局の結果"
  },
  "戻り値": { "tally": "座席ごとの集計（SeatTally）" },
  "副作用": { "なし": "引数を読むだけで状態を変えない" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["2局の並び順を入れ替えても集計は変わらない"]
}
*/
inline SeatTally tally_seats(const MirroredVersusResult& result) noexcept {
    SeatTally tally{};
    for (const VersusAutoplayResult* leg : {&result.normal, &result.mirrored}) {
        if (!leg->winner.has_value()) {
            ++tally.draws;
        } else if (*leg->winner == 0) {
            ++tally.first_wins;
        } else {
            ++tally.second_wins;
        }
    }
    return tally;
}

/*
{
  "責務": { "swap_legs": "通常局と反転局の並びを入れ替えた結果を返す" },
  "処理": ["normal と mirrored の値を入れ替えて新しい結果を返す"],
  "引数": {
    "result": "元の2局の結果"
  },
  "戻り値": { "swapped": "並びを入れ替えた2局の結果" },
  "副作用": { "なし": "引数を変更せず、複製を返す" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["集計が並び順に依存しないことを確かめるための関数"]
}
*/
inline MirroredVersusResult swap_legs(const MirroredVersusResult& result) {
    MirroredVersusResult swapped{};
    swapped.normal = result.mirrored;
    swapped.mirrored = result.normal;
    return swapped;
}

} // namespace kadoka::tetris::runtime
