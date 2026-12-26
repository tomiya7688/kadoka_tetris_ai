#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/gravity_policy.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <tuple>
#include <vector>

using namespace kadoka::tetris;

namespace {

// 操作中ミノを、これ以上下へ動けなくなるまで落とす（ロックはしない）。
void drop_to_floor(GameState& game) {
    while (game.move(0, 1)) {
    }
}

// 1tickごとの観測値。同じ入力なら、この列が完全に一致する必要がある。
using Trace = std::vector<std::tuple<int, int, int, std::uint64_t, bool, int>>;

// 固定の入力列を与えながら、設定と乱数seedが同じ2回の実行で同じ観測列を返す。
Trace run_fixed_inputs(std::uint64_t seed) {
    GameState game(seed);
    GravityPolicy policy(4, 6, 3);
    Trace trace;
    for (int tick = 0; tick < 300 && !game.game_over(); ++tick) {
        if (tick % 5 == 0) {
            game.move(tick % 2 == 0 ? -1 : 1, 0);
        }
        if (tick % 7 == 0) {
            game.rotate(1);
        }
        const std::optional<LockEvent> event = policy.step(game);
        trace.emplace_back(game.active().x, game.active().y, game.active().rotation, game.pieces_locked(),
                           event.has_value(), event.has_value() ? event->lines : -1);
    }
    return trace;
}

/*
{
  "責務": { "first_lock_tick": "接地したミノを1tickずつ進め、最初にロックが返ったtick番号を返す" },
  "処理": [
    "1tick目から max_ticks まで policy.step を1回ずつ呼ぶ",
    "step が LockEvent を返した tick 番号を返す",
    "max_ticks まで返らなければ0を返す"
  ],
  "引数": {
    "policy": "step を呼ぶ GravityPolicy。ロック待ちカウンタが進む",
    "game": "接地済みの GameState。step で変更される",
    "max_ticks": "調べる最大tick数"
  },
  "戻り値": { "tick": "最初にロックが返ったtick番号（1始まり）。返らなければ0" },
  "副作用": { "policy": "step を呼んだ回数分、内部状態が進む", "game": "ロックされた場合は盤面が固定され、次のミノが出現する" }
}
*/
int first_lock_tick(GravityPolicy& policy, GameState& game, int max_ticks) {
    // 1tick目から順に、最初に LockEvent が返った tick を探す
    for (int tick = 1; tick <= max_ticks; ++tick) {
        if (policy.step(game).has_value()) {
            return tick;
        }
    }
    // 上限まで返らなければ 0 を返し、テスト側の比較で失敗させる
    return 0;
}

} // namespace

int main() {
    {
        // 落下: 重力カウンタが gravity_interval_ticks に達した tick に、ミノが1行落下する。
        // 不正な設定値は std::invalid_argument で拒否する。
        bool rejected = false;
        try {
            GravityPolicy bad(0, 30, 15);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);

        rejected = false;
        try {
            GravityPolicy bad(30, 0, 15);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);

        rejected = false;
        try {
            GravityPolicy bad(30, 30, -1);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);

        GravityPolicy policy(3, 30, 15);
        GameState game(1);
        const int start_y = game.active().y;

        // 3tick目まではカウンタが進むだけで、落下しない。
        assert(!policy.step(game).has_value());
        assert(policy.gravity_counter() == 1);
        assert(game.active().y == start_y);
        assert(!policy.step(game).has_value());
        assert(policy.gravity_counter() == 2);
        assert(game.active().y == start_y);

        // 3tick目で1行落下し、カウンタは0に戻る。
        assert(!policy.step(game).has_value());
        assert(game.active().y == start_y + 1);
        assert(policy.gravity_counter() == 0);
    }

    {
        // ロック: 接地後、lock_delay_ticks の tick が経過した時点でロックされ LockEvent が返る。
        GravityPolicy policy(1000, 3, 15);
        GameState game(1);
        drop_to_floor(game);
        const std::uint64_t locked_before = game.pieces_locked();

        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 1);
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 2);

        // 3tick目でロックし、LockEvent が返る。
        const std::optional<LockEvent> event = policy.step(game);
        assert(event.has_value());
        assert(event->lock_id == locked_before + 1);
        assert(game.pieces_locked() == locked_before + 1);
        assert(policy.lock_counter() == 0);
    }

    {
        // リセットと上限: 接地中の移動でロック待ちが0に戻るが、max_lock_resets 回を超えると戻らない。
        GravityPolicy policy(1000, 5, 2);
        GameState game(1);
        drop_to_floor(game);

        // 出現直後の tick。ロック待ちは1になる。
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 1);

        // 1回目のリセット。
        assert(game.move(-1, 0));
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 0);
        assert(policy.lock_resets() == 1);

        // 2回目のリセット。上限(2回)に達する。
        assert(game.move(1, 0));
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 0);
        assert(policy.lock_resets() == 2);

        // 上限到達後の移動では、ロック待ちが0に戻らない。
        assert(game.move(-1, 0));
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 1);
        assert(policy.lock_resets() == 2);

        // 残りの tick でロックされる（5tick目に到達）。
        assert(!policy.step(game).has_value());
        assert(!policy.step(game).has_value());
        assert(!policy.step(game).has_value());
        assert(policy.step(game).has_value());
    }

    {
        // 上限15回の境界: 15回目のリセットまでは許可され、16回目の接地中の移動ではロック待ちが0に戻らない。
        GravityPolicy policy(1000, 5, 15);
        GameState game(1);
        drop_to_floor(game);

        // 出現直後の tick。ロック待ちは1になる。
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 1);

        // 1回目から15回目まで、左右に1マスずつ動いてリセットする（どの回も上限内）。
        for (int reset = 1; reset <= 15; ++reset) {
            assert(game.move(reset % 2 == 1 ? -1 : 1, 0));
            assert(!policy.step(game).has_value());
            assert(policy.lock_counter() == 0);
            assert(policy.lock_resets() == reset);
        }

        // 16回目の移動。上限15回に達しているので、ロック待ちは0に戻らず1のまま進む。
        assert(game.move(1, 0));
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 1);
        assert(policy.lock_resets() == 15);

        // 残りの tick で5tick目にロックされる（4tick後）。
        assert(first_lock_tick(policy, game, 10) == 4);
    }

    {
        // 決定性: 同じ入力列と同じ設定なら、2回の実行で観測結果が一致する。
        const Trace first = run_fixed_inputs(11);
        const Trace second = run_fixed_inputs(11);
        assert(!first.empty());
        assert(first == second);

        // ロックが実際に起きていることも確認し、比較を空振りにしない。
        bool any_lock = false;
        for (const auto& entry : first) {
            any_lock = any_lock || std::get<4>(entry);
        }
        assert(any_lock);
    }

    {
        // ロック時刻: lock_delay_ticks = 3 なら、接地した tick から数えて3 tick 目にだけロックが返る。
        // 根拠: step は「落下（接地中は動かない）→ 接地判定 → 接地中のみロック待ちを+1 → 3に達したtickで lock」の順なので、1・2 tick目は nullopt、3 tick目に値が返る。
        GravityPolicy policy(1000, 3, 15);
        GameState game(1);
        drop_to_floor(game);
        const std::uint64_t locked_before = game.pieces_locked();

        // 1 tick早くも遅くもなく、3 tick目でロックが返ることを確認する。
        assert(first_lock_tick(policy, game, 10) == 3);
        assert(game.pieces_locked() == locked_before + 1);
        assert(policy.lock_counter() == 0);
    }

    {
        // 既定値: 引数なしの GravityPolicy は、間隔30 tick で1行落下する。
        // 根拠: 仕様（機能説明/重力とロック待ち.md の設定値の既定値）と GravityPolicy の既定引数に従う。
        GravityPolicy policy;
        GameState game(1);
        const int start_y = game.active().y;

        // 29 tick までは落下しない（接地していないので重力カウンタだけが進む）。
        for (int tick = 1; tick <= 29; ++tick) {
            assert(!policy.step(game).has_value());
            assert(game.active().y == start_y);
        }
        assert(policy.gravity_counter() == 29);

        // 30 tick 目に1行落下し、カウンタは0に戻る。
        assert(!policy.step(game).has_value());
        assert(game.active().y == start_y + 1);
        assert(policy.gravity_counter() == 0);
    }

    {
        // 既定値: 引数なしの GravityPolicy は、接地してから30 tick 目にロックする。
        // 根拠: 仕様の既定値 lock_delay_ticks = 30 に従う。
        GravityPolicy policy;
        GameState game(1);
        drop_to_floor(game);

        assert(first_lock_tick(policy, game, 100) == 30);
    }

    {
        // 既定値: 引数なしの GravityPolicy は、リセットを15回まで許し、16回目の移動ではロック待ちが0に戻らない。
        // 根拠: 仕様の既定値 max_lock_resets = 15 に従う。
        GravityPolicy policy;
        GameState game(1);
        drop_to_floor(game);

        // 出現直後の tick。ロック待ちは1になる。
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 1);

        // 1回目から15回目まで、左右に1マスずつ動いてリセットする。
        for (int reset = 1; reset <= 15; ++reset) {
            assert(game.move(reset % 2 == 1 ? -1 : 1, 0));
            assert(!policy.step(game).has_value());
            assert(policy.lock_counter() == 0);
            assert(policy.lock_resets() == reset);
        }

        // 16回目の移動は上限を超えるので、ロック待ちは0に戻らず1のまま進む。
        assert(game.move(1, 0));
        assert(!policy.step(game).has_value());
        assert(policy.lock_counter() == 1);
        assert(policy.lock_resets() == 15);

        // 既定のロック遅延30 tick に達するまで（1 tick 分は済んでいるので残り29 tick）ロックしない。
        assert(first_lock_tick(policy, game, 100) == 29);
    }

    {
        // 接地中は重力カウンタが進まない: 接地後は何 tick 進めても落下せず、カウンタも0のままである。
        GravityPolicy policy(3, 1000, 15);
        GameState game(1);
        drop_to_floor(game);
        const int floor_y = game.active().y;

        for (int tick = 1; tick <= 5; ++tick) {
            assert(!policy.step(game).has_value());
            assert(game.active().y == floor_y);
            assert(policy.gravity_counter() == 0);
        }
    }

    {
        // 接地していない時の移動はロック待ちをリセットしない: 空中で動いてもリセット回数は増えない。
        GravityPolicy policy(1000, 3, 15);
        GameState game(1);

        assert(!policy.step(game).has_value());
        assert(game.move(-1, 0));
        assert(!policy.step(game).has_value());
        assert(policy.lock_resets() == 0);
        assert(policy.lock_counter() == 0);
    }

    {
        // 新しいミノでの初期化: ロック後に出現したミノは、前のミノのリセット回数とロック待ちを持ち越さない。
        GravityPolicy policy(1000, 3, 15);
        GameState game(1);
        drop_to_floor(game);

        // 前のミノで1回リセットしてからロックさせる。
        assert(!policy.step(game).has_value());
        assert(game.move(-1, 0));
        assert(!policy.step(game).has_value());
        assert(policy.lock_resets() == 1);
        assert(first_lock_tick(policy, game, 10) == 3);

        // 新しいミノの最初の tick で、リセット回数・ロック待ちは0に戻り、落下カウンタだけが1になる。
        assert(!policy.step(game).has_value());
        assert(policy.lock_resets() == 0);
        assert(policy.lock_counter() == 0);
        assert(policy.gravity_counter() == 1);
    }

    {
        // リセット上限の固定: 上限15回に達した後は、接地中に移動しても回数は15のまま増えず、ロック待ちは0に戻らない。
        // 根拠: apply_lock_reset は lock_resets_ >= max_lock_resets_ の時に何もしないため、上限後は最後の移動から lock_delay_ticks 経過でロックする。
        GravityPolicy policy(1000, 10, 15);
        GameState game(1);
        drop_to_floor(game);

        // 出現直後の tick。
        assert(!policy.step(game).has_value());

        // 1回目から15回目まで、左右に1マスずつ動いてリセットする（どの回も上限内）。
        for (int reset = 1; reset <= 15; ++reset) {
            assert(game.move(reset % 2 == 1 ? -1 : 1, 0));
            assert(!policy.step(game).has_value());
        }
        assert(policy.lock_resets() == 15);
        assert(policy.lock_counter() == 0);

        // 上限後の移動を5回続ける。回数は15のまま、ロック待ちは0に戻らず1ずつ進む。
        for (int move_index = 16; move_index <= 20; ++move_index) {
            assert(game.move(move_index % 2 == 1 ? -1 : 1, 0));
            assert(!policy.step(game).has_value());
            assert(policy.lock_resets() == 15);
            assert(policy.lock_counter() == move_index - 15);
        }

        // ロック待ちが10に達する5 tick 後にロックされる。
        assert(first_lock_tick(policy, game, 10) == 5);
    }

    return 0;
}
