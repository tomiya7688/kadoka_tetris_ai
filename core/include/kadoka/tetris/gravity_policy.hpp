#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/lock_event.hpp"

#include <cstdint>
#include <optional>

namespace kadoka::tetris {

/*
{
  "責務": { "GravityPolicy": "固定tickごとの自然落下と、接地後のロック待ちを管理する" },
  "フィールド": {
    "gravity_interval_ticks_": "何tickで1行落下するか（1以上）",
    "lock_delay_ticks_": "接地してから自動ロックするまでのtick数（1以上）",
    "max_lock_resets_": "接地中の操作でロック待ちをリセットできる最大回数（0以上）",
    "gravity_counter_": "落下までの経過tick数",
    "lock_counter_": "接地中のロック待ちの経過tick数",
    "lock_resets_": "現在のミノで使ったロック待ちリセット回数",
    "last_pieces_locked_": "前回確認したロック済みミノ数。増えたら新しいミノとみなす",
    "snapshot_": "前tickの終了時点の操作中ミノ。位置と向きの変化を検出する"
  },
  "処理": [
    "新しいミノなら、カウンタとリセット回数を0に戻す",
    "入力による位置・向きの変化を、落下前の値で判定する",
    "接地していなければ1行落下の重力カウンタを進め、到達時に1行落下させる",
    "接地しているかを判定する",
    "接地中はロック待ちを進め、到達したらGameState::lockを呼ぶ",
    "ロックしなかった場合、接地中の移動でロック待ちをリセットする（上限まで）",
    "終了時の操作中ミノをスナップショットとして保存する"
  ],
  "副作用": { "GameState": "落下・ロックにより盤面と操作中ミノを変更する場合がある" },
  "補足": [
    "乱数は使わない。同じ入力列と同じ設定なら同じ結果になる",
    "接地判定は、GameStateを複製して1行下への移動を試すことで行う。元のGameStateは変更しない"
  ]
}
*/
class GravityPolicy {
  public:
    /*
    {
      "責務": { "GravityPolicy::GravityPolicy": "重力とロック待ちの設定を検証して保持する" },
      "処理": ["各設定値の範囲を検証する", "カウンタとスナップショットを初期状態にする"],
      "引数": {
        "gravity_interval_ticks": "何tickで1行落下するか（既定30）",
        "lock_delay_ticks": "接地してからロックまでのtick数（既定30）",
        "max_lock_resets": "ロック待ちリセットの上限回数（既定15）"
      },
      "戻り値": [],
      "エラー": {
        "std::invalid_argument": "gravity_interval_ticksまたはlock_delay_ticksが1未満、max_lock_resetsが負の場合"
      },
      "補足": ["例外は盤面を進める前に送出する"]
    }
    */
    explicit GravityPolicy(int gravity_interval_ticks = 30, int lock_delay_ticks = 30, int max_lock_resets = 15);

    /*
    {
      "責務": { "GravityPolicy::gravity_counter": "現在の重力カウンタを返す" },
      "処理": ["保持している重力カウンタを読み出す"],
      "引数": [],
      "戻り値": { "gravity_counter": "1行落下までの経過tick数" }
    }
    */
    [[nodiscard]] int gravity_counter() const noexcept {
        return gravity_counter_;
    }

    /*
    {
      "責務": { "GravityPolicy::lock_counter": "現在のロック待ちカウンタを返す" },
      "処理": ["保持しているロック待ちカウンタを読み出す"],
      "引数": [],
      "戻り値": { "lock_counter": "接地中のロック待ち経過tick数" }
    }
    */
    [[nodiscard]] int lock_counter() const noexcept {
        return lock_counter_;
    }

    /*
    {
      "責務": { "GravityPolicy::lock_resets": "現在のミノで使ったロック待ちリセット回数を返す" },
      "処理": ["保持しているリセット回数を読み出す"],
      "引数": [],
      "戻り値": { "lock_resets": "現在のミノで使ったリセット回数" }
    }
    */
    [[nodiscard]] int lock_resets() const noexcept {
        return lock_resets_;
    }

    /*
    {
      "責務": { "GravityPolicy::step": "1tick分の自然落下とロック待ちを処理する" },
      "処理": [
        "新しいミノなら、カウンタとリセット回数を0に戻す",
        "入力による位置・向きの変化を判定する",
        "接地していなければ重力カウンタを進め、到達時に1行落下させる",
        "接地判定の結果に応じてロック待ちを進め、到達時にロックする",
        "ロックしなければ、接地中の移動でロック待ちをリセットする（上限まで）",
        "操作中のミノをスナップショットとして保存する"
      ],
      "引数": { "game": "1tick進める対象のGameState。落下・ロックで変更される" },
      "戻り値": { "event": "ロックした場合はそのLockEvent。ロックしなければstd::nullopt" },
      "副作用": { "game": "接地していなければ1行落下し、ロック条件に達すればロックして次のミノを出現させる" },
      "補足": ["乱数は使わない", "ホールドなど落下・ロック以外の操作も位置の変化として扱う"]
    }
    */
    [[nodiscard]] std::optional<LockEvent> step(GameState& game);

  private:
    /*
    {
      "責務": { "GravityPolicy::is_new_piece": "操作中ミノがロック後に出現した新しいミノか判定する" },
      "処理": ["スナップショットがまだ無ければ新しいミノとみなす", "ロック済みミノ数が増えていれば新しいミノとみなす"],
      "引数": { "game": "判定対象のGameState" },
      "戻り値": { "is_new_piece": "新しいミノならtrue" }
    }
    */
    [[nodiscard]] bool is_new_piece(const GameState& game) const noexcept;

    /*
    {
      "責務": { "GravityPolicy::start_new_piece": "新しいミノの開始時に待ち状態を初期化する" },
      "処理": ["重力カウンタ・ロック待ちカウンタ・リセット回数を0に戻す", "ロック済みミノ数を記録する", "操作中ミノをスナップショットにする"],
      "引数": { "game": "新しく出現したミノを持つGameState" },
      "戻り値": []
    }
    */
    void start_new_piece(const GameState& game);

    /*
    {
      "責務": { "GravityPolicy::piece_moved": "前tickから操作中ミノの位置または向きが変わったか判定する" },
      "処理": ["スナップショットが無ければ変化なしとする", "x・y・回転数のいずれかが違えば変化ありとする"],
      "引数": { "game": "現在のGameState" },
      "戻り値": { "moved": "位置または向きが変わっていればtrue" }
    }
    */
    [[nodiscard]] bool piece_moved(const GameState& game) const noexcept;

    /*
    {
      "責務": { "GravityPolicy::is_grounded": "操作中ミノが1行下へ動けないか（接地しているか）を判定する" },
      "処理": ["GameStateを複製する", "複製に対して1行下への移動を試す", "移動できなければ接地とする"],
      "引数": { "game": "判定対象のGameState。変更しない" },
      "戻り値": { "grounded": "1行下へ動けなければtrue" },
      "副作用": [],
      "補足": ["元のGameStateは変更しない"]
    }
    */
    [[nodiscard]] static bool is_grounded(const GameState& game);

    /*
    {
      "責務": { "GravityPolicy::apply_gravity": "接地していない時だけ重力カウンタを進め、到達時に1行落下させる" },
      "処理": ["接地中なら何もしない", "重力カウンタを1増やす", "カウンタがgravity_interval_ticks_に達したら1行落下させ、カウンタを0に戻す"],
      "引数": { "game": "落下させる対象のGameState" },
      "戻り値": [],
      "副作用": { "game": "到達時に操作中ミノを1行下へ移動する" }
    }
    */
    void apply_gravity(GameState& game);

    /*
    {
      "責務": { "GravityPolicy::advance_lock_wait": "接地中のロック待ちを進め、到達したらロックする" },
      "処理": [
        "接地していなければロック待ちカウンタを0に戻し、ロックしない",
        "接地中はロック待ちカウンタを1増やす",
        "カウンタがlock_delay_ticks_に達したらカウンタを0に戻し、GameState::lockの結果を返す"
      ],
      "引数": {
        "game": "ロック対象のGameState",
        "grounded": "このtickの落下後に接地しているか"
      },
      "戻り値": { "event": "ロックした場合のLockEvent。ロックしなければstd::nullopt" },
      "副作用": { "game": "ロック条件に達した場合は盤面を固定し、次のミノを出現させる" }
    }
    */
    [[nodiscard]] std::optional<LockEvent> advance_lock_wait(GameState& game, bool grounded);

    /*
    {
      "責務": { "GravityPolicy::apply_lock_reset": "接地中に移動・回転したらロック待ちをリセットする（上限まで）" },
      "処理": [
        "接地していない、移動していない、または上限に達している場合は何もしない",
        "ロック待ちカウンタを0に戻す",
        "リセット回数を1増やす"
      ],
      "引数": {
        "grounded": "このtickの落下後に接地しているか",
        "moved": "前tickから位置または向きが変わったか"
      },
      "戻り値": []
    }
    */
    void apply_lock_reset(bool grounded, bool moved) noexcept;

    int gravity_interval_ticks_{};
    int lock_delay_ticks_{};
    int max_lock_resets_{};
    int gravity_counter_{};
    int lock_counter_{};
    int lock_resets_{};
    std::uint64_t last_pieces_locked_{};
    std::optional<ActivePiece> snapshot_;
};

} // namespace kadoka::tetris
