#pragma once

#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/gravity_policy.hpp"
#include "kadoka/tetris/runtime/observation.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string_view>
#include <vector>

namespace kadoka::tetris::runtime {

enum class SemanticAction : std::uint8_t {
    MoveLeft,
    MoveRight,
    RotateClockwise,
    RotateCounterClockwise,
    SoftDrop,
    HardDrop,
    Hold,
};

struct SemanticCommand {
    std::size_t player{};
    std::uint64_t tick{};
    std::uint64_t sequence{};
    SemanticAction action{};
};

struct PlayerProposal {
    std::size_t player{};
    std::uint64_t first_sequence{};
    std::vector<SemanticAction> actions;
};

struct TickResult {
    std::uint64_t tick{};
    std::size_t commands_processed{};
};

/*
{
  "責務": { "RuntimeGravityOptions": "HeadlessRuntimeへ組み込む重力・ロック待ちの設定を保持する" },
  "フィールド": {
    "enabled": "trueの時だけ、advance()の中で各プレイヤーのGravityPolicy::stepを呼ぶ（既定false）",
    "gravity_interval_ticks": "何tickで1行落下するか（既定30、有効時のみ検証する）",
    "lock_delay_ticks": "接地してからロックまでのtick数（既定30、有効時のみ検証する）",
    "max_lock_resets": "ロック待ちリセットの上限回数（既定15、有効時のみ検証する）"
  },
  "補足": [
    "既定は無効。無効時はadvance()の挙動・結果・決定性が従来と完全に同一になる",
    "無効時は3つの値を検証しない。有効時の範囲外は、HeadlessRuntimeの構築時にstd::invalid_argumentで拒否される"
  ]
}
*/
struct RuntimeGravityOptions {
    bool enabled{false};
    int gravity_interval_ticks{30};
    int lock_delay_ticks{30};
    int max_lock_resets{15};
};

[[nodiscard]] std::string_view semantic_action_name(SemanticAction action) noexcept;

// Deterministic headless command boundary. GameState remains the sole owner of
// each player's canonical state; commands are ordered by player then sequence.
class HeadlessRuntime {
public:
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
    explicit HeadlessRuntime(
        const std::vector<std::uint64_t>& seeds,
        int width = 10,
        int visible_height = 20,
        int hidden_rows = 2,
        std::size_t next_count = 5,
        RuntimeGravityOptions gravity = {});

    void submit(const SemanticCommand& command);
    // Validate every action before queueing any of them. Sequence numbers are
    // assigned consecutively from first_sequence.
    void submit_proposal(
        std::size_t player,
        std::uint64_t tick,
        std::uint64_t first_sequence,
        const std::vector<SemanticAction>& actions);
    // Validate every proposal and sequence as one transaction before queueing.
    void submit_proposals(std::uint64_t tick, const std::vector<PlayerProposal>& proposals);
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
    [[nodiscard]] TickResult advance();
    [[nodiscard]] std::uint64_t current_tick() const noexcept { return current_tick_; }
    [[nodiscard]] std::size_t player_count() const noexcept { return games_.size(); }
    [[nodiscard]] const GameState& game(std::size_t player) const;
    [[nodiscard]] PlayerObservation observe(std::size_t player) const;

private:
    /*
    {
      "責務": { "HeadlessRuntime::apply": "1件のコマンドを対象プレイヤーのGameStateへ適用する" },
      "処理": ["終了済みの盤面は何もしない", "操作の種類に応じてGameStateの操作を呼ぶ"],
      "引数": { "command": "適用するコマンド" },
      "戻り値": [],
      "エラー": { "std::invalid_argument": "操作の種類が不正な場合" }
    }
    */
    void apply(const SemanticCommand& command);

    std::vector<GameState> games_;
    // 重力が有効な時だけ、games_と同じ順序で1プレイヤー1件ずつ持つ。無効な時は空
    std::vector<GravityPolicy> gravity_policies_;
    RuntimeGravityOptions gravity_options_{};
    std::map<std::uint64_t, std::vector<SemanticCommand>> pending_;
    std::uint64_t current_tick_{};
};

}  // namespace kadoka::tetris::runtime
