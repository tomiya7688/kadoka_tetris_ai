#include "kadoka/tetris/runtime/headless_runtime.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <tuple>

namespace kadoka::tetris::runtime {

std::string_view semantic_action_name(SemanticAction action) noexcept {
    switch (action) {
    case SemanticAction::MoveLeft:
        return "move_left";
    case SemanticAction::MoveRight:
        return "move_right";
    case SemanticAction::RotateClockwise:
        return "rotate_cw";
    case SemanticAction::RotateCounterClockwise:
        return "rotate_ccw";
    case SemanticAction::SoftDrop:
        return "soft_drop";
    case SemanticAction::HardDrop:
        return "hard_drop";
    case SemanticAction::Hold:
        return "hold";
    }
    return {};
}

/*
{
  "責務": { "HeadlessRuntime::HeadlessRuntime": "プレイヤーごとの盤面と、任意の重力設定を用意する" },
  "処理": [
    "seedsが空なら拒否する",
    "seedごとにGameStateを作る",
    "重力が有効なら、プレイヤーごとにGravityPolicyを設定値で作る"
  ],
  "引数": {
    "seeds": "プレイヤーごとの乱数seed。1件以上必要",
    "width": "盤面の幅",
    "visible_height": "盤面の可視の高さ",
    "hidden_rows": "盤面の隠し行数",
    "next_count": "NEXTの数",
    "gravity": "重力設定。既定は無効（RuntimeGravityOptions）"
  },
  "戻り値": [],
  "エラー": {
    "std::invalid_argument": "seedsが空の場合、または重力が有効で設定値が範囲外の場合"
  },
  "補足": ["重力が無効な場合はGravityPolicyを作らず、従来の挙動と同一になる"]
}
*/
HeadlessRuntime::HeadlessRuntime(const std::vector<std::uint64_t>& seeds, int width, int visible_height,
                                 int hidden_rows, std::size_t next_count, RuntimeGravityOptions gravity)
    : gravity_options_(gravity) {
    if (seeds.empty()) {
        throw std::invalid_argument("runtime requires at least one player seed");
    }
    games_.reserve(seeds.size());
    for (const auto seed : seeds) {
        games_.emplace_back(seed, width, visible_height, hidden_rows, next_count);
    }
    // 無効時は検証も構築もしない。有効時の範囲外はここで拒否する
    if (gravity_options_.enabled) {
        gravity_policies_.reserve(games_.size());
        for (std::size_t player = 0; player < games_.size(); ++player) {
            gravity_policies_.emplace_back(gravity_options_.gravity_interval_ticks, gravity_options_.lock_delay_ticks,
                                           gravity_options_.max_lock_resets);
        }
    }
}

void HeadlessRuntime::submit(const SemanticCommand& command) {
    submit_proposal(command.player, command.tick, command.sequence, {command.action});
}

void HeadlessRuntime::submit_proposal(std::size_t player, std::uint64_t tick, std::uint64_t first_sequence,
                                      const std::vector<SemanticAction>& actions) {
    submit_proposals(tick, {{player, first_sequence, actions}});
}

void HeadlessRuntime::submit_proposals(std::uint64_t tick, const std::vector<PlayerProposal>& proposals) {
    std::vector<SemanticCommand> additions;
    for (const auto& proposal : proposals) {
        if (proposal.player >= games_.size()) {
            throw std::invalid_argument("command player is out of range");
        }
        if (tick < current_tick_) {
            throw std::invalid_argument("command tick is in the past");
        }
        if (proposal.actions.empty()) {
            continue;
        }
        const auto last_offset = proposal.actions.size() - 1;
        if (last_offset > std::numeric_limits<std::uint64_t>::max() - proposal.first_sequence) {
            throw std::invalid_argument("proposal sequence range overflows");
        }
        for (std::size_t offset = 0; offset < proposal.actions.size(); ++offset) {
            const auto action = proposal.actions[offset];
            if (semantic_action_name(action).empty()) {
                throw std::invalid_argument("command action is invalid");
            }
            const auto sequence = proposal.first_sequence + static_cast<std::uint64_t>(offset);
            const auto duplicate = std::find_if(additions.begin(), additions.end(), [&](const auto& command) {
                return command.player == proposal.player && command.sequence == sequence;
            });
            if (duplicate != additions.end()) {
                throw std::invalid_argument("command sequence is duplicated for this player and tick");
            }
            additions.push_back({proposal.player, tick, sequence, action});
        }
    }
    if (additions.empty()) {
        return;
    }

    const auto queued = pending_.find(tick);
    if (queued != pending_.end()) {
        for (const auto& addition : additions) {
            const auto duplicate = std::find_if(queued->second.begin(), queued->second.end(), [&](const auto& command) {
                return command.player == addition.player && command.sequence == addition.sequence;
            });
            if (duplicate != queued->second.end()) {
                throw std::invalid_argument("command sequence is duplicated for this player and tick");
            }
        }
    }

    std::vector<SemanticCommand> merged;
    if (queued != pending_.end()) {
        merged = queued->second;
    }
    merged.insert(merged.end(), additions.begin(), additions.end());
    if (queued == pending_.end()) {
        pending_.emplace(tick, std::move(merged));
    } else {
        queued->second = std::move(merged);
    }
}

/*
{
  "責務": { "HeadlessRuntime::advance": "現在tickの入力を適用し、有効な重力を1tick分進めて次のtickへ進める" },
  "処理": [
    "現在tickのコマンドを、プレイヤー順・sequence順に適用する",
    "重力が有効なら、終了していないプレイヤーごとにGravityPolicy::stepを1回呼ぶ",
    "current_tickを1進める"
  ],
  "引数": [],
  "戻り値": { "TickResult": "処理したtickと、適用したコマンド数" },
  "副作用": { "games": "入力と重力により盤面・操作中ミノが変わる。ロックはGameState::lockが行い、LockEventはlast_lock_eventに記録される" },
  "補足": [
    "重力が無効な場合は、従来どおり入力の適用のみ行う",
    "GravityPolicy::stepが返すLockEventは、GameState::lockが既に記録しているため使わない（ロック経路を増やさない）",
    "ライン消去・攻撃算出はGameState::lockの中で行われる"
  ]
}
*/
TickResult HeadlessRuntime::advance() {
    const auto found = pending_.find(current_tick_);
    std::size_t processed = 0;
    if (found != pending_.end()) {
        auto& commands = found->second;
        std::sort(commands.begin(), commands.end(), [](const auto& left, const auto& right) {
            return std::tie(left.player, left.sequence) < std::tie(right.player, right.sequence);
        });
        for (const auto& command : commands) {
            apply(command);
            ++processed;
        }
        pending_.erase(found);
    }

    // 重力は入力の後、ライン消去（GameState::lock内）より前に1tick分だけ進める
    if (gravity_options_.enabled) {
        for (std::size_t player = 0; player < games_.size(); ++player) {
            auto& game = games_[player];
            // 終了済みの盤面は進めない（apply()と同じ扱い）
            if (game.game_over()) {
                continue;
            }
            // 戻り値のLockEventは、GameState::lockが記録済みのため破棄する
            (void)gravity_policies_[player].step(game);
        }
    }

    const TickResult result{current_tick_, processed};
    ++current_tick_;
    return result;
}

const GameState& HeadlessRuntime::game(std::size_t player) const {
    if (player >= games_.size()) {
        throw std::out_of_range("player is out of range");
    }
    return games_[player];
}

PlayerObservation HeadlessRuntime::observe(std::size_t player) const {
    return observe_player(game(player));
}

void HeadlessRuntime::apply(const SemanticCommand& command) {
    auto& game = games_[command.player];
    // A proposal can top out before its last action. Terminal state must not
    // attempt to lock a newly spawned, colliding piece or mutate hold/state.
    if (game.game_over()) {
        return;
    }
    switch (command.action) {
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
        (void)game.hold_piece();
        return;
    }
    throw std::invalid_argument("command action is invalid");
}

} // namespace kadoka::tetris::runtime
