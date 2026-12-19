#include "kadoka/tetris/versus_session.hpp"

#include <cassert>
#include <stdexcept>

using namespace kadoka::tetris;

namespace {

/*
{
  "責務": { "throws_invalid_argument": "与えた処理が std::invalid_argument を投げるかを返す" },
  "処理": ["action を実行する", "std::invalid_argument を捕まえたら true を返す"],
  "引数": { "action": "検査する処理" },
  "戻り値": { "thrown": "invalid_argument を投げたら true" }
}
*/
template <typename Action> bool throws_invalid_argument(Action action) {
    try {
        action();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

/*
{
  "責務": { "occupied_in_row": "盤面の1行で占有されているセルの数を数える" },
  "処理": ["x を 0 から幅未満まで走査する", "占有されたセルを数える"],
  "引数": {
    "board": "数える盤面",
    "y": "行番号"
  },
  "戻り値": { "count": "占有セルの数" }
}
*/
int occupied_in_row(const Board& board, int y) {
    int count = 0;
    for (int x = 0; x < board.width(); ++x) {
        if (board.occupied(x, y)) {
            ++count;
        }
    }
    return count;
}

/*
{
  "責務": { "same_occupancy": "2つの盤面の全セルの占有が一致するかを返す" },
  "処理": ["幅と高さが一致するか確認する", "全セルの占有を比較する"],
  "引数": {
    "left": "比較する1つ目の盤面",
    "right": "比較する2つ目の盤面"
  },
  "戻り値": { "same": "全セルが一致したら true" }
}
*/
bool same_occupancy(const Board& left, const Board& right) {
    if (left.width() != right.width() || left.height() != right.height()) {
        return false;
    }
    for (int y = 0; y < left.height(); ++y) {
        for (int x = 0; x < left.width(); ++x) {
            if (left.occupied(x, y) != right.occupied(x, y)) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

// {
//   責務: [main: Python の versus テストと同じ期待値を検証する]
//   処理: [1: ロックから攻撃が積まれることを確認する 2: 同時攻撃の相殺を確認する 3: 保留おじゃまが防御側のロックまで残ることを確認する 4: 同じseedで同じ穴列になることを確認する 5: 溢れで game over になることを確認する 6: 不正な入力の拒否を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // Python test_versus_session_queues_attack_from_lock_event の写し。
    // 4列盤面のT-Spin 1ラインに相当するロックイベントを直接与える。
    {
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        LockEvent event{};
        event.lock_id = 1;
        event.piece = PieceType::T;
        event.lines = 1;
        event.t_spin = true;
        session.record_lock(0, event);

        assert(session.result(0).t_spins == 1);
        assert(session.result(0).lines_cleared == 1);
        assert(session.result(0).outgoing_attack == 2);
        assert(session.result(1).incoming_garbage == 2);

        session.advance();
        assert(session.result(1).incoming_garbage == 2);
        assert(session.result(1).garbage_received == 0);
    }

    // Python test_simultaneous_attack_tracks_cancellation の写し。
    {
        VersusSession session(GameState(5), GameState(6));
        session.queue_attack(0, 4);
        session.queue_attack(1, 2);
        session.advance();

        assert(session.result(0).incoming_garbage == 0);
        assert(session.result(1).incoming_garbage == 2);
        assert(session.result(0).cancelled_garbage == 2);
        assert(session.result(1).cancelled_garbage == 2);
        assert(session.result(0).outgoing_attack == 4);
        assert(session.result(1).outgoing_attack == 2);
    }

    // Python test_pending_garbage_waits_until_defender_locks の写し。
    // 防御側がハードドロップでロックするまで、保留おじゃまは盤面へ入らない。
    {
        VersusSession session(GameState(2), GameState(3), 99);
        session.queue_attack(0, 2);
        session.advance();

        assert(session.result(1).incoming_garbage == 2);
        assert(session.result(1).garbage_received == 0);

        (void)session.game(1).hard_drop();
        session.advance();

        assert(session.result(1).incoming_garbage == 0);
        assert(session.result(1).garbage_received == 2);
        const Board& board = session.game(1).board();
        assert(occupied_in_row(board, board.height() - 2) == board.width() - 1);
        assert(occupied_in_row(board, board.height() - 1) == board.width() - 1);
    }

    // 同じ garbage_seed なら同じ穴列になる。Python の値とは一致させない。
    {
        VersusSession first(GameState(9), GameState(10), 77);
        VersusSession second(GameState(9), GameState(10), 77);
        first.queue_attack(0, 3);
        second.queue_attack(0, 3);
        (void)first.game(1).hard_drop();
        (void)second.game(1).hard_drop();
        first.advance();
        second.advance();

        assert(first.result(1).garbage_received == 3);
        assert(second.result(1).garbage_received == 3);
        assert(same_occupancy(first.game(1).board(), second.game(1).board()));
    }

    // Python test_game_state_tops_out_when_garbage_overflows の写し。
    // 盤面の高さ4を超える5行のおじゃまは溢れとして game over になる。
    {
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        session.queue_attack(0, 5);
        (void)session.game(1).hard_drop();
        session.advance();

        assert(session.game(1).game_over());
        assert(session.result(1).defeated);
    }

    // 不正な入力は std::invalid_argument で拒否する。
    {
        VersusSession session(GameState(1), GameState(2));
        assert(throws_invalid_argument([&] { session.queue_attack(2, 1); }));
        assert(throws_invalid_argument([&] { session.queue_attack(0, -1); }));
        assert(throws_invalid_argument([&] { (void)session.result(-1); }));
        assert(throws_invalid_argument([&] { (void)session.game(2); }));
    }

    return 0;
}
