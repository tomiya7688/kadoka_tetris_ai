#include "kadoka/tetris/versus_session.hpp"

#include "kadoka/tetris/attack_rules.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

namespace kadoka::tetris {

VersusSession::VersusSession(GameState first, GameState second, std::uint64_t garbage_seed)
    : games_{std::move(first), std::move(second)}, garbage_state_(garbage_seed) {
    // 生成時点までのロックは処理済みとして扱い、以後の新しいロックだけを攻撃へ変換する。
    seen_lock_ids_[0] = games_[0].pieces_locked();
    seen_lock_ids_[1] = games_[1].pieces_locked();
}

GameState& VersusSession::game(int player) {
    return games_[checked_player(player)];
}

const GameState& VersusSession::game(int player) const {
    return games_[checked_player(player)];
}

const VersusSession::PlayerResult& VersusSession::result(int player) const {
    return results_[checked_player(player)];
}

void VersusSession::record_lock(int player, const LockEvent& event) {
    const std::size_t index = checked_player(player);
    seen_lock_ids_[index] = event.lock_id;

    PlayerResult& stats = results_[index];
    stats.lines_cleared += event.lines;
    stats.t_spins += event.t_spin ? 1 : 0;
    stats.perfect_clears += event.perfect_clear ? 1 : 0;
    if (event.combo > stats.max_combo) {
        stats.max_combo = event.combo;
    }

    // 攻撃量の式は attack_for_clear に任せる。
    const int attack =
        attack_for_clear(event.lines, event.combo, event.back_to_back, event.t_spin, event.perfect_clear);
    if (attack > 0) {
        queue_attack(player, attack);
    }
}

void VersusSession::queue_attack(int player, int amount) {
    const std::size_t index = checked_player(player);
    if (amount < 0) {
        throw std::invalid_argument("attack amount must be nonnegative");
    }
    const std::size_t opponent = 1 - index;
    results_[index].outgoing_attack += amount;
    results_[opponent].incoming_garbage += amount;
}

void VersusSession::advance() {
    // 未処理のロックを、プレイヤー0・1の順に集計する。
    std::array<bool, 2> locked{false, false};
    for (int player = 0; player < 2; ++player) {
        const std::size_t index = static_cast<std::size_t>(player);
        const std::optional<LockEvent>& event = games_[index].last_lock_event();
        if (!event.has_value() || event->lock_id <= seen_lock_ids_[index]) {
            continue;
        }
        locked[index] = true;
        record_lock(player, *event);
    }

    // 保留おじゃま同士を相殺し、相殺量を両者へ記録する。
    const auto [remaining_0, remaining_1] = cancel_attack(results_[0].incoming_garbage, results_[1].incoming_garbage);
    const int cancelled = std::min(results_[0].incoming_garbage, results_[1].incoming_garbage);
    results_[0].incoming_garbage = remaining_0;
    results_[1].incoming_garbage = remaining_1;
    if (cancelled > 0) {
        results_[0].cancelled_garbage += cancelled;
        results_[1].cancelled_garbage += cancelled;
    }

    // ロックしたプレイヤーにだけ保留おじゃまを適用する。
    for (int player = 0; player < 2; ++player) {
        if (locked[static_cast<std::size_t>(player)]) {
            apply_pending_garbage(player);
        }
    }

    for (std::size_t index = 0; index < 2; ++index) {
        results_[index].defeated = games_[index].game_over();
    }
}

/*
{
  "責務": { "decide_winner_by_defeat": "両プレイヤーの敗北状態から勝者を決める純関数。対戦の勝敗判定の唯一の定義" },
  "処理": [
    "両者が敗北、または両者が生存なら勝者なしとして std::nullopt を返す",
    "片方だけが敗北した時は、もう片方のプレイヤー番号を返す"
  ],
  "引数": {
    "lost0": "プレイヤー0が敗北（game over、または置ける候補が無い）したか",
    "lost1": "プレイヤー1が敗北したか"
  },
  "戻り値": { "winner": "勝者のプレイヤー番号（0 または 1）。勝者が決まらない場合は std::nullopt" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": [
    "VersusSession::winner と outcome、runtime の decide_versus_winner はこの関数を呼ぶ",
    "上限ピース数・tick 上限に達した時の判定は呼び出し側が行い、両者生存として渡す"
  ]
}
*/
std::optional<int> decide_winner_by_defeat(bool lost0, bool lost1) noexcept {
    // 片方だけが敗北した時に限り、もう片方を勝者とする
    if (lost0 == lost1) {
        return std::nullopt;
    }
    return lost0 ? 1 : 0;
}

std::optional<int> VersusSession::winner() const {
    // 片方だけが game over の時に、生存しているもう一方を勝者とする。判定は共通関数に任せる。
    return decide_winner_by_defeat(games_[0].game_over(), games_[1].game_over());
}

VersusSession::MatchResult VersusSession::outcome(int max_pieces_per_player) const {
    if (max_pieces_per_player < 1) {
        throw std::invalid_argument("max_pieces_per_player must be positive");
    }

    // 片方だけの game over は勝者、両方の game over は同時敗北として引き分けにする。
    const bool first_over = games_[0].game_over();
    const bool second_over = games_[1].game_over();
    const std::optional<int> decided = decide_winner_by_defeat(first_over, second_over);
    if (decided.has_value()) {
        return MatchResult{MatchStatus::winner, decided};
    }
    if (first_over) {
        return MatchResult{MatchStatus::draw, std::nullopt};
    }

    // 両者が配置上限に達した時点で、勝敗は決まらないまま終わるため引き分けとする。
    const auto limit = static_cast<std::uint64_t>(max_pieces_per_player);
    if (games_[0].pieces_locked() >= limit && games_[1].pieces_locked() >= limit) {
        return MatchResult{MatchStatus::draw, std::nullopt};
    }
    return MatchResult{MatchStatus::undecided, std::nullopt};
}

void VersusSession::apply_pending_garbage(int player) {
    const std::size_t index = checked_player(player);
    const int amount = results_[index].incoming_garbage;
    if (amount <= 0) {
        return;
    }

    // 行ごとに1つずつ穴の列を選ぶ。
    const int width = games_[index].board().width();
    std::vector<int> holes;
    holes.reserve(static_cast<std::size_t>(amount));
    for (int row = 0; row < amount; ++row) {
        holes.push_back(draw_hole_column(width));
    }

    // 溢れは GameState::game_over() へ反映されるため、戻り値は使わない。
    (void)games_[index].add_garbage(holes);
    results_[index].incoming_garbage = 0;
    results_[index].garbage_received += amount;
}

int VersusSession::draw_hole_column(int width) {
    if (width < 1) {
        throw std::invalid_argument("board width must be positive");
    }
    const auto bound = static_cast<std::uint64_t>(width);
    if (bound == 1) {
        return 0;
    }

    // 2^64 個の値を bound で割り切れない端数は棄却し、剰余の偏りを避ける。
    const std::uint64_t threshold = (std::numeric_limits<std::uint64_t>::max() - bound + 1) % bound;
    while (true) {
        const std::uint64_t value = next_random();
        if (value >= threshold) {
            return static_cast<int>(value % bound);
        }
    }
}

std::uint64_t VersusSession::next_random() noexcept {
    // SevenBag と同じく、符号なし64bitの桁あふれで状態を進める。
    garbage_state_ += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = garbage_state_;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31U);
}

std::size_t VersusSession::checked_player(int player) {
    if (player != 0 && player != 1) {
        throw std::invalid_argument("player must be 0 or 1");
    }
    return static_cast<std::size_t>(player);
}

} // namespace kadoka::tetris
