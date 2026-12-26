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

/*
{
  "責務": { "SemanticAction": "盤面操作の意味単位（左右移動・回転・落下・ホールド）を表す種類" },
  "補足": ["semantic_action_nameで表示用の名前を得る"]
}
*/
enum class SemanticAction : std::uint8_t {
    MoveLeft,
    MoveRight,
    RotateClockwise,
    RotateCounterClockwise,
    SoftDrop,
    HardDrop,
    Hold,
};

/*
{
  "責務": { "SemanticCommand": "1プレイヤーへの1件の操作入力を、tickとsequenceつきで表す" },
  "フィールド": {
    "player": "対象プレイヤーの番号（0始まり）",
    "tick": "操作を適用するtick",
    "sequence": "同じプレイヤー・同じtick内での適用順",
    "action": "操作の種類"
  },
  "補足": ["コマンドはプレイヤー順、次にsequence順に適用される"]
}
*/
struct SemanticCommand {
    std::size_t player{};
    std::uint64_t tick{};
    std::uint64_t sequence{};
    SemanticAction action{};
};

/*
{
  "責務": { "PlayerProposal": "1プレイヤーの連続した操作列を、開始sequenceつきで表す" },
  "フィールド": {
    "player": "対象プレイヤーの番号（0始まり）",
    "first_sequence": "actionsの先頭に割り当てるsequence。以降は1つずつ連番になる",
    "actions": "順に適用する操作の列。空の場合は何も登録しない"
  }
}
*/
struct PlayerProposal {
    std::size_t player{};
    std::uint64_t first_sequence{};
    std::vector<SemanticAction> actions;
};

/*
{
  "責務": { "TickResult": "advance()の結果として、処理したtickと適用したコマンド数を返す" },
  "フィールド": {
    "tick": "処理したtick番号",
    "commands_processed": "そのtickで適用したコマンド数"
  }
}
*/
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

/*
{
  "責務": { "semantic_action_name": "操作の種類を表示用の名前に変換する" },
  "処理": ["actionに対応する名前を返す。対応しない値の場合は空の文字列を返す"],
  "引数": { "action": "変換する操作の種類" },
  "戻り値": { "std::string_view": "操作の名前。不正な値の場合は空" },
  "補足": ["noexceptで、例外を投げない", "submit_proposalsが不正な操作の検出に使う"]
}
*/
[[nodiscard]] std::string_view semantic_action_name(SemanticAction action) noexcept;

// Deterministic headless command boundary. GameState remains the sole owner of
// each player's canonical state; commands are ordered by player then sequence.
/*
{
  "責務": { "HeadlessRuntime": "決定的な入力境界として、プレイヤーごとのGameStateへ操作を順に適用し、tickを進める" },
  "フィールド": {
    "games_": "プレイヤーごとの正本GameState。ここが唯一の所有者",
    "gravity_policies_": "重力が有効な時だけ、games_と同じ順で持つGravityPolicy",
    "gravity_options_": "構築時に受け取った重力設定",
    "pending_": "tickごとに登録された待機コマンド",
    "current_tick_": "次に処理するtick"
  },
  "補足": ["コマンドはプレイヤー順、次にsequence順に適用する", "同じ入力列なら同じ結果になる（決定性）"]
}
*/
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

    /*
    {
      "責務": { "HeadlessRuntime::submit": "1件のコマンドを、指定tickの入力として登録する" },
      "処理": ["commandのplayer・tick・sequence・actionを1件の操作列としてsubmit_proposalへ渡す"],
      "引数": { "command": "登録するコマンド" },
      "戻り値": [],
      "エラー": { "std::invalid_argument": "submit_proposalsと同じ条件で拒否される" },
      "副作用": { "pending_": "検証が通った場合のみ、そのtickの待機コマンドに追加される" }
    }
    */
    void submit(const SemanticCommand& command);
    // Validate every action before queueing any of them. Sequence numbers are
    // assigned consecutively from first_sequence.
    /*
    {
      "責務": { "HeadlessRuntime::submit_proposal": "1プレイヤー分の操作列を、指定tickの入力として登録する" },
      "処理": ["submit_proposalsへ1件のPlayerProposalとして委譲する"],
      "引数": {
        "player": "対象プレイヤーの番号",
        "tick": "操作を適用するtick",
        "first_sequence": "先頭操作のsequence。以降は連番",
        "actions": "順に登録する操作の列"
      },
      "戻り値": [],
      "エラー": { "std::invalid_argument": "submit_proposalsと同じ条件で拒否される" },
      "副作用": { "pending_": "検証が通った場合のみ、そのtickの待機コマンドに追加される" }
    }
    */
    void submit_proposal(
        std::size_t player,
        std::uint64_t tick,
        std::uint64_t first_sequence,
        const std::vector<SemanticAction>& actions);
    // Validate every proposal and sequence as one transaction before queueing.
    /*
    {
      "責務": { "HeadlessRuntime::submit_proposals": "複数プレイヤーの操作列を、1つの取引として指定tickの入力に登録する" },
      "処理": [
        "全プレイヤーの番号・tick・sequenceの範囲・操作の種類を検証する",
        "sequenceの重複を、同じ呼び出し内と登録済みの待機コマンドの両方で検証する",
        "全件が通った場合だけ、コマンドを作ってpending_へ統合する"
      ],
      "引数": {
        "tick": "操作を適用するtick。current_tick_より前は拒否する",
        "proposals": "プレイヤーごとの操作列"
      },
      "戻り値": [],
      "エラー": {
        "std::invalid_argument": "プレイヤー番号が範囲外、tickが過去、sequence範囲がオーバーフロー、操作が不正、またはsequenceが重複する場合"
      },
      "副作用": { "pending_": "成功時のみ、そのtickの待機コマンドが追加される" },
      "補足": ["操作列が空のプレイヤーは、検証後に読み飛ばされる"]
    }
    */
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
    /*
    {
      "責務": { "HeadlessRuntime::current_tick": "次にadvance()で処理されるtickを返す" },
      "引数": [],
      "戻り値": { "std::uint64_t": "現在のtick番号" },
      "補足": ["読み取りのみで、状態を変えない"]
    }
    */
    [[nodiscard]] std::uint64_t current_tick() const noexcept { return current_tick_; }
    /*
    {
      "責務": { "HeadlessRuntime::player_count": "プレイヤー数を返す" },
      "引数": [],
      "戻り値": { "std::size_t": "プレイヤー数（games_の件数）" },
      "補足": ["読み取りのみで、状態を変えない"]
    }
    */
    [[nodiscard]] std::size_t player_count() const noexcept { return games_.size(); }
    /*
    {
      "責務": { "HeadlessRuntime::game": "指定プレイヤーの正本のGameStateを読み取り専用で返す" },
      "処理": ["playerがプレイヤー数未満か確認し、games_[player]を返す"],
      "引数": { "player": "プレイヤー番号（0始まり）" },
      "戻り値": { "GameState": "そのプレイヤーの盤面状態への参照" },
      "エラー": { "std::out_of_range": "playerが範囲外の場合" },
      "補足": ["GameStateの所有者はこのクラスであり、呼び出し側は変更できない"]
    }
    */
    [[nodiscard]] const GameState& game(std::size_t player) const;
    /*
    {
      "責務": { "HeadlessRuntime::observe": "指定プレイヤーの観測情報を返す" },
      "処理": ["指定プレイヤーのGameStateから観測情報を作る"],
      "引数": { "player": "プレイヤー番号（0始まり）" },
      "戻り値": { "PlayerObservation": "そのプレイヤーの観測情報" },
      "エラー": { "std::out_of_range": "playerが範囲外の場合" },
      "補足": ["読み取りのみで、状態を変えない"]
    }
    */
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
