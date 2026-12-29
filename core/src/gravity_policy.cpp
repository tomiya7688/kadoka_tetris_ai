#include "kadoka/tetris/gravity_policy.hpp"

#include <stdexcept>

namespace kadoka::tetris {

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
GravityPolicy::GravityPolicy(int gravity_interval_ticks, int lock_delay_ticks, int max_lock_resets)
    : gravity_interval_ticks_(gravity_interval_ticks), lock_delay_ticks_(lock_delay_ticks),
      max_lock_resets_(max_lock_resets) {
    // 範囲外の設定は、盤面を進める前に拒否する
    if (gravity_interval_ticks_ < 1) {
        throw std::invalid_argument("gravity_interval_ticks must be 1 or more");
    }
    if (lock_delay_ticks_ < 1) {
        throw std::invalid_argument("lock_delay_ticks must be 1 or more");
    }
    if (max_lock_resets_ < 0) {
        throw std::invalid_argument("max_lock_resets must be 0 or more");
    }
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
std::optional<LockEvent> GravityPolicy::step(GameState& game) {
    // 新しいミノなら、前のミノの待ち状態を持ち越さない
    if (is_new_piece(game)) {
        start_new_piece(game);
    }

    // 入力による移動・回転は、このtickの落下より前の値で判定する
    const bool moved = piece_moved(game);

    apply_gravity(game);
    const bool grounded = is_grounded(game);
    std::optional<LockEvent> event = advance_lock_wait(game, grounded);

    // ロックした場合はリセットせず、次のtickで新しいミノとして扱う
    if (!event.has_value()) {
        apply_lock_reset(grounded, moved);
    }

    snapshot_ = game.active();
    return event;
}

/*
{
  "責務": { "GravityPolicy::is_new_piece": "操作中ミノがロック後に出現した新しいミノか判定する" },
  "処理": ["スナップショットがまだ無ければ新しいミノとみなす", "ロック済みミノ数が増えていれば新しいミノとみなす"],
  "引数": { "game": "判定対象のGameState" },
  "戻り値": { "is_new_piece": "新しいミノならtrue" }
}
*/
bool GravityPolicy::is_new_piece(const GameState& game) const noexcept {
    // 初回のtickは、まだ比較対象のミノが無いので新しいミノとみなす
    if (!snapshot_.has_value()) {
        return true;
    }
    // ロックが1回以上起きていれば、操作中ミノは新しく出現したものになる
    return game.pieces_locked() != last_pieces_locked_;
}

/*
{
  "責務": { "GravityPolicy::start_new_piece": "新しいミノの開始時に待ち状態を初期化する" },
  "処理": ["重力カウンタ・ロック待ちカウンタ・リセット回数を0に戻す", "ロック済みミノ数を記録する", "操作中ミノをスナップショットにする"],
  "引数": { "game": "新しく出現したミノを持つGameState" },
  "戻り値": []
}
*/
void GravityPolicy::start_new_piece(const GameState& game) {
    gravity_counter_ = 0;
    lock_counter_ = 0;
    lock_resets_ = 0;
    last_pieces_locked_ = game.pieces_locked();
    // 出現直後の位置を基準にして、以後の移動だけをリセット対象にする
    snapshot_ = game.active();
}

/*
{
  "責務": { "GravityPolicy::piece_moved": "前tickから操作中ミノの位置または向きが変わったか判定する" },
  "処理": ["スナップショットが無ければ変化なしとする", "x・y・回転数のいずれかが違えば変化ありとする"],
  "引数": { "game": "現在のGameState" },
  "戻り値": { "moved": "位置または向きが変わっていればtrue" }
}
*/
bool GravityPolicy::piece_moved(const GameState& game) const noexcept {
    if (!snapshot_.has_value()) {
        return false;
    }
    const ActivePiece& previous = *snapshot_;
    const ActivePiece& current = game.active();
    return previous.x != current.x || previous.y != current.y || previous.rotation != current.rotation;
}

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
bool GravityPolicy::is_grounded(const GameState& game) {
    // 元の状態を壊さないよう、複製した盤面で1行下への移動を試す
    GameState probe = game;
    return !probe.move(0, 1);
}

/*
{
  "責務": { "GravityPolicy::apply_gravity": "接地していない時だけ重力カウンタを進め、到達時に1行落下させる" },
  "処理": ["接地中なら何もしない", "重力カウンタを1増やす", "カウンタがgravity_interval_ticks_に達したら1行落下させ、カウンタを0に戻す"],
  "引数": { "game": "落下させる対象のGameState" },
  "戻り値": [],
  "副作用": { "game": "到達時に操作中ミノを1行下へ移動する" }
}
*/
void GravityPolicy::apply_gravity(GameState& game) {
    // 接地中は重力による落下を数えない
    if (is_grounded(game)) {
        return;
    }

    ++gravity_counter_;
    if (gravity_counter_ < gravity_interval_ticks_) {
        return;
    }

    // 接地していないので、この移動は必ず成功する
    game.move(0, 1);
    gravity_counter_ = 0;
}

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
std::optional<LockEvent> GravityPolicy::advance_lock_wait(GameState& game, bool grounded) {
    // 接地していない時はロック待ちを数えず、0に戻す
    if (!grounded) {
        lock_counter_ = 0;
        return std::nullopt;
    }

    ++lock_counter_;
    if (lock_counter_ < lock_delay_ticks_) {
        return std::nullopt;
    }

    lock_counter_ = 0;
    return game.lock();
}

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
void GravityPolicy::apply_lock_reset(bool grounded, bool moved) noexcept {
    // 接地中に動いた場合だけ、上限までリセットを許す
    if (!grounded || !moved || lock_resets_ >= max_lock_resets_) {
        return;
    }
    lock_counter_ = 0;
    ++lock_resets_;
}

} // namespace kadoka::tetris
