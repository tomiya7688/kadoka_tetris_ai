#pragma once

#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/lock_event.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace kadoka::tetris {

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
[[nodiscard]] std::optional<int> decide_winner_by_defeat(bool lost0, bool lost1) noexcept;

/*
{
  "責務": { "VersusSession": "2プレイヤー分の GameState を受け取り、ロックから攻撃を算出して相殺し、保留おじゃまを防御側へ適用する" },
  "フィールド": {
    "games_": "プレイヤー0と1の GameState",
    "results_": "プレイヤーごとの集計（送った攻撃、受けたおじゃま、相殺量など）",
    "seen_lock_ids_": "プレイヤーごとに処理済みの最後の lock_id",
    "garbage_state_": "おじゃまの穴列を作る決定的RNGの内部状態"
  },
  "処理": [
    "コンストラクタで2つの GameState と garbage_seed を受け取る",
    "advance で両プレイヤーの新しいロックイベントを record_lock へ渡す",
    "保留おじゃま同士を cancel_attack で相殺する",
    "ロックしたプレイヤーの保留おじゃまを add_garbage で適用する",
    "終了判定を defeated へ反映する",
    "winner で片方だけが game over の時に生存側を勝者として返す"
  ],
  "引数": { "garbage_seed": "おじゃまの穴列を決める初期乱数状態" },
  "戻り値": { "なし": "クラス定義のため戻り値はない" },
  "エラー": {
    "std::invalid_argument": "プレイヤー番号が0か1以外、または攻撃量が負の値"
  },
  "補足": [
    "プレイヤー番号は 0 と 1 のみを受け付ける",
    "穴列は SevenBag と同じ SplitMix64 系の混合と棄却サンプリングで作る（Python の random とは一致しない）",
    "同じ garbage_seed と同じ適用順なら同じ穴列になる"
  ]
}
*/
class VersusSession {
  public:
    /*
    {
      "責務": { "PlayerResult": "1プレイヤー分の対戦集計を保持する" },
      "フィールド": {
        "incoming_garbage": "相殺後に保留中のおじゃま量",
        "outgoing_attack": "このプレイヤーが送った攻撃量の合計",
        "cancelled_garbage": "相殺で消えたおじゃま量の合計",
        "garbage_received": "盤面へ適用したおじゃま行数の合計",
        "lines_cleared": "消去ライン数の合計",
        "t_spins": "T-Spin ロックの回数",
        "perfect_clears": "パーフェクトクリアの回数",
        "max_combo": "最大コンボ数",
        "defeated": "GameState が game over になったか"
      },
      "補足": ["Python の PlayerResult と同じ項目を持つ"]
    }
    */
    struct PlayerResult {
        int incoming_garbage{};
        int outgoing_attack{};
        int cancelled_garbage{};
        int garbage_received{};
        int lines_cleared{};
        int t_spins{};
        int perfect_clears{};
        int max_combo{};
        bool defeated{};
    };

    /*
    {
      "責務": { "MatchStatus": "対戦の結果を勝者・引き分け・未決定の3状態で表す" },
      "列挙子": {
        "undecided": "まだ勝敗も引き分けも決まっていない",
        "winner": "片方だけが game over で、もう一方が勝者",
        "draw": "同時敗北、または両者が配置上限に達した（引き分け）"
      },
      "補足": ["Python の _winner_player が None を返す場合のうち、上限到達と同時敗北を draw とする"]
    }
    */
    enum class MatchStatus { undecided, winner, draw };

    /*
    {
      "責務": { "MatchResult": "対戦の結果の状態と、勝者がいる場合の勝者番号を保持する" },
      "フィールド": {
        "status": "勝者・引き分け・未決定のいずれか",
        "winner": "status が winner の時だけ勝者のプレイヤー番号（0 または 1）を持つ。それ以外は std::nullopt"
      },
      "補足": ["winner() の戻り値とは別の型で、既存の winner() の意味は変えない"]
    }
    */
    struct MatchResult {
        MatchStatus status{MatchStatus::undecided};
        std::optional<int> winner{};
    };

    /*
    {
      "責務": { "VersusSession::VersusSession": "2つの GameState と garbage_seed から対戦セッションを作る" },
      "処理": [
        "プレイヤー0と1の GameState を move で受け取る",
        "各プレイヤーの処理済み lock_id を現在の pieces_locked へ合わせる",
        "garbage_seed を穴列用の乱数状態へ設定する"
      ],
      "引数": {
        "first": "プレイヤー0の GameState",
        "second": "プレイヤー1の GameState",
        "garbage_seed": "おじゃまの穴列を決める初期乱数状態"
      },
      "戻り値": { "なし": "コンストラクタのため戻り値はない" },
      "副作用": { "first と second": "引数から移動して所有する" },
      "補足": ["既存のロック履歴は処理済みとして扱い、新しいロックだけを攻撃に変換する"]
    }
    */
    VersusSession(GameState first, GameState second, std::uint64_t garbage_seed = 0);

    /*
    {
      "責務": { "game": "指定プレイヤーの GameState を返す（盤面の操作に使う）" },
      "処理": ["player の範囲を検証する", "該当する GameState の参照を返す"],
      "引数": { "player": "プレイヤー番号（0 または 1）" },
      "戻り値": { "game": "指定プレイヤーの GameState への参照" },
      "エラー": { "std::invalid_argument": "player が 0 か 1 以外" },
      "補足": ["盤面の操作は GameState 側で行い、本クラスはロック結果だけを読む"]
    }
    */
    [[nodiscard]] GameState& game(int player);

    /*
    {
      "責務": { "game": "指定プレイヤーの GameState を読み取り専用で返す" },
      "処理": ["player の範囲を検証する", "該当する GameState の const 参照を返す"],
      "引数": { "player": "プレイヤー番号（0 または 1）" },
      "戻り値": { "game": "指定プレイヤーの GameState への const 参照" },
      "エラー": { "std::invalid_argument": "player が 0 か 1 以外" }
    }
    */
    [[nodiscard]] const GameState& game(int player) const;

    /*
    {
      "責務": { "result": "指定プレイヤーの集計を読み取り専用で返す" },
      "処理": ["player の範囲を検証する", "該当する PlayerResult の const 参照を返す"],
      "引数": { "player": "プレイヤー番号（0 または 1）" },
      "戻り値": { "result": "指定プレイヤーの PlayerResult への const 参照" },
      "エラー": { "std::invalid_argument": "player が 0 か 1 以外" }
    }
    */
    [[nodiscard]] const PlayerResult& result(int player) const;

    /*
    {
      "責務": { "record_lock": "1回のロックイベントを集計し、そこから生じる攻撃を相手の保留へ積む" },
      "処理": [
        "player の範囲を検証する",
        "lock_id を処理済みとして記録する",
        "消去数・T-Spin・PC・コンボを集計する",
        "attack_for_clear で攻撃量を求め、0より大きければ queue_attack で積む"
      ],
      "引数": {
        "player": "ロックしたプレイヤー番号（0 または 1）",
        "event": "GameState::lock が返したロックイベント"
      },
      "戻り値": { "なし": "状態の更新のみを行う" },
      "副作用": { "results_": "集計と相手の incoming_garbage を更新する", "seen_lock_ids_": "処理済み lock_id を更新する" },
      "エラー": { "std::invalid_argument": "player が 0 か 1 以外" },
      "補足": ["advance からも同じ処理を呼ぶ", "攻撃量の計算は attack_for_clear に委ね、ここでは式を持たない"]
    }
    */
    void record_lock(int player, const LockEvent& event);

    /*
    {
      "責務": { "queue_attack": "送信側の攻撃を相手の保留おじゃまとして積む" },
      "処理": [
        "player と amount を検証する",
        "相手プレイヤーを求める",
        "送信側の outgoing_attack と相手の incoming_garbage へ amount を加える"
      ],
      "引数": {
        "player": "攻撃を送るプレイヤー番号（0 または 1）",
        "amount": "攻撃量（0以上）"
      },
      "戻り値": { "なし": "状態の更新のみを行う" },
      "副作用": { "results_": "送信側と相手の集計を更新する" },
      "エラー": {
        "std::invalid_argument": "player が 0 か 1 以外、または amount が負の値"
      },
      "補足": ["相殺は advance まで行わない"]
    }
    */
    void queue_attack(int player, int amount);

    /*
    {
      "責務": { "advance": "新しいロックを集計し、保留おじゃまを相殺して防御側へ適用する" },
      "処理": [
        "両プレイヤーの last_lock_event のうち未処理のものを record_lock へ渡す",
        "両者の保留おじゃまを cancel_attack で相殺し、相殺量を記録する",
        "今回ロックしたプレイヤーの保留おじゃまを適用する",
        "両プレイヤーの game_over を defeated へ反映する"
      ],
      "引数": { "なし": "引数はない" },
      "戻り値": { "なし": "状態の更新のみを行う" },
      "副作用": { "games_": "保留おじゃま適用時に盤面を変える", "results_": "集計を更新する" },
      "補足": ["盤面の操作は呼び出し側が GameState へ行う", "未ロックのプレイヤーには保留おじゃまを適用しない"]
    }
    */
    void advance();

    /*
    {
      "責務": { "winner": "GameState の game over の組み合わせから勝者を求める" },
      "処理": [
        "両プレイヤーの game_over を読む",
        "片方だけが game over なら、もう一方のプレイヤー番号を返す",
        "両方 game over（同時敗北）、または両方生存なら勝者を決めない"
      ],
      "引数": { "なし": "引数はない" },
      "戻り値": { "winner": "勝者のプレイヤー番号（0 または 1）。勝者が決まらない場合は std::nullopt" },
      "副作用": { "なし": "状態を変更しない" },
      "補足": [
        "Python の VersusSession 側の _winner_player と同じ規則（同時敗北は引き分け）",
        "std::nullopt は同時敗北と未決定の両方を表し、時間切れ・ピース上限による引き分けは判定しない",
        "game_over は GameState の状態を直接読むため、advance を呼ばなくても最新の状態を返す"
      ]
    }
    */
    [[nodiscard]] std::optional<int> winner() const;

    /*
    {
      "責務": { "outcome": "game over と配置上限から、勝者・引き分け・未決定を判定する" },
      "処理": [
        "max_pieces_per_player が1未満なら例外を投げる",
        "片方だけが game over なら、もう一方を勝者とする",
        "両方 game over（同時敗北）なら引き分けとする",
        "両方の pieces_locked が上限以上なら引き分けとする",
        "それ以外は未決定とする"
      ],
      "引数": { "max_pieces_per_player": "各プレイヤーの配置上限（1以上）" },
      "戻り値": { "result": "勝者・引き分け・未決定を表す MatchResult" },
      "エラー": { "std::invalid_argument": "max_pieces_per_player が1未満" },
      "副作用": { "なし": "状態を変更しない" },
      "補足": [
        "Python の _stop_reason と _winner_player の順序（KO、上限、未決定）に合わせる",
        "時間切れ（tick 上限）はセッションが tick を数えないため、判定しない（呼び出し側の責務）",
        "winner() は変えない。nullopt の意味（同時敗北と未決定）を区別したい時に使う"
      ]
    }
    */
    [[nodiscard]] MatchResult outcome(int max_pieces_per_player) const;

  private:
    /*
    {
      "責務": { "apply_pending_garbage": "指定プレイヤーの保留おじゃまを穴列つきで盤面へ適用する" },
      "処理": [
        "保留量が0以下なら何もしない",
        "行ごとに draw_hole_column で穴の列を1つ選ぶ",
        "add_garbage で盤面へ適用し、保留量を0に戻す",
        "適用した量を garbage_received へ加える"
      ],
      "引数": { "player": "おじゃまを受けるプレイヤー番号（0 または 1）" },
      "戻り値": { "なし": "状態の更新のみを行う" },
      "副作用": { "games_": "盤面におじゃま行を追加する", "results_": "保留量と受領量を更新する" },
      "エラー": { "std::invalid_argument": "player が 0 か 1 以外" },
      "補足": ["溢れは GameState::game_over() で判定される"]
    }
    */
    void apply_pending_garbage(int player);

    /*
    {
      "責務": { "draw_hole_column": "おじゃま1行分の穴の列を決定的に選ぶ" },
      "処理": ["next_random で乱数を進める", "棄却サンプリングで 0 以上 width 未満の列を返す"],
      "引数": { "width": "穴を選ぶ盤面の幅（1以上）" },
      "戻り値": { "column": "0 以上 width 未満の穴の列" },
      "副作用": { "garbage_state_": "乱数状態を進める" },
      "エラー": { "std::invalid_argument": "width が 1 未満" }
    }
    */
    [[nodiscard]] int draw_hole_column(int width);

    /*
    {
      "責務": { "next_random": "内部状態を進めて64bit乱数値を生成する" },
      "処理": ["状態へ黄金比定数を加える", "シフト・排他的論理和・乗算で混合した値を返す"],
      "引数": { "なし": "引数はない" },
      "戻り値": { "value": "混合後の64bit乱数値" },
      "副作用": { "garbage_state_": "状態を進める" },
      "補足": ["SevenBag::next_random と同じ混合式を使う"]
    }
    */
    [[nodiscard]] std::uint64_t next_random() noexcept;

    /*
    {
      "責務": { "checked_player": "プレイヤー番号を検証して配列の添字へ変換する" },
      "処理": ["0 以上 2 未満なら添字として返す", "範囲外なら例外を投げる"],
      "引数": { "player": "検証するプレイヤー番号" },
      "戻り値": { "index": "games_ と results_ の添字" },
      "エラー": { "std::invalid_argument": "player が 0 か 1 以外" }
    }
    */
    [[nodiscard]] static std::size_t checked_player(int player);

    std::array<GameState, 2> games_;
    std::array<PlayerResult, 2> results_{};
    std::array<std::uint64_t, 2> seen_lock_ids_{};
    std::uint64_t garbage_state_{};
};

} // namespace kadoka::tetris
