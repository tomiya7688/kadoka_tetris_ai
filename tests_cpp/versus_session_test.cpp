#include "kadoka/tetris/attack_rules.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace kadoka::tetris;

namespace {

/*
{
  "責務": { "GreedyPlan": "貪欲法が選んだ1ピース分の操作（回転数と横移動量）を保持する" },
  "フィールド": {
    "rotations": "ハードドロップ前に回転する回数（0から3）",
    "shift": "回転後の横移動量（負なら左、正なら右）"
  }
}
*/
struct GreedyPlan {
    int rotations{};
    int shift{};
};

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

/*
{
  "責務": { "stack_height_sum": "盤面の各列の積み上げ高さを合計する" },
  "処理": [
    "列ごとに最上の占有行を上から探す",
    "見つかった行から盤面の高さまでの長さを加える",
    "占有がない列は 0 として扱う"
  ],
  "引数": { "board": "積み上げ高さを数える盤面" },
  "戻り値": { "sum": "全列の積み上げ高さの合計" }
}
*/
int stack_height_sum(const Board& board) {
    int sum = 0;
    for (int x = 0; x < board.width(); ++x) {
        for (int y = 0; y < board.height(); ++y) {
            if (board.occupied(x, y)) {
                sum += board.height() - y;
                break;
            }
        }
    }
    return sum;
}

/*
{
  "責務": { "apply_plan": "GreedyPlan の操作を既存の GameState の公開操作だけで実行し、ハードドロップまで行う" },
  "処理": [
    "回転を plan.rotations 回行う",
    "横移動を plan.shift の絶対値回だけ行う（移動できなければそこで止まる）",
    "hard_drop でロックまで進める"
  ],
  "引数": {
    "game": "操作する GameState（参照で変更する）",
    "plan": "実行する操作"
  },
  "戻り値": { "なし": "GameState の状態を更新するのみ" },
  "副作用": { "game": "ピースを配置し、消去とスポーンを進める" },
  "補足": ["同じ plan と同じ状態からは同じ結果になるため、試行の盤面と実際の盤面が一致する"]
}
*/
void apply_plan(GameState& game, GreedyPlan plan) {
    for (int i = 0; i < plan.rotations; ++i) {
        (void)game.rotate(1);
    }
    const int step = plan.shift < 0 ? -1 : 1;
    for (int i = 0; i < std::abs(plan.shift); ++i) {
        (void)game.move(step);
    }
    (void)game.hard_drop();
}

/*
{
  "責務": { "choose_greedy_plan": "現在のピースについて回転と横移動の全候補を試し、最良の配置を選ぶ" },
  "処理": [
    "回転0から3と、横移動-幅から幅までの組を順に試す",
    "候補ごとに GameState を値コピーし、apply_plan でハードドロップまで行う",
    "game_over になる候補は除外する",
    "消去行数×100から積み上げ高さの合計を引いた点数が最大の候補を選ぶ（同点は先に見つけた候補）"
  ],
  "引数": { "base": "現在の GameState（変更しない）" },
  "戻り値": { "plan": "最良の配置。有効な候補が無ければ std::nullopt" },
  "補足": ["消去行数を高さより優先する単純な貪欲法で、テストの盤面設定には使わない"]
}
*/
std::optional<GreedyPlan> choose_greedy_plan(const GameState& base) {
    std::optional<GreedyPlan> best;
    int best_score = 0;
    const int width = base.board().width();
    for (int rotations = 0; rotations < 4; ++rotations) {
        for (int shift = -width; shift <= width; ++shift) {
            const GreedyPlan plan{rotations, shift};
            GameState trial = base;
            apply_plan(trial, plan);
            if (trial.game_over()) {
                continue;
            }
            const int cleared = trial.lines() - base.lines();
            const int score = cleared * 100 - stack_height_sum(trial.board());
            if (!best.has_value() || score > best_score) {
                best = plan;
                best_score = score;
            }
        }
    }
    return best;
}

} // namespace

// {
//   責務: [main: Python の versus テストと同じ期待値を検証する]
//   処理: [1: ロックから攻撃が積まれることを確認する 2: 同時攻撃の相殺を確認する 3: 保留おじゃまが防御側のロックまで残ることを確認する 4: 同じseedで同じ穴列になることを確認する 5: 溢れで game over になることを確認する 6: 敗北後の攻撃が敗北側の盤面へ入らず保留のまま残ることを確認する 7: 不正な入力の拒否を確認する 8: 貪欲法の実ロックから advance が攻撃を積むことを確認する]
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
        // 消去を伴うロックの combo は消去後の連続数で、1 連目は 1 になる（GameState::lock と同じ）。
        // 0 のままだと x = combo - 1 = -1 となり仕様の倍率条件に当たらないため 1 にする。
        // x = 0 なので攻撃量は基本表の 2 のまま変わらない。
        event.combo = 1;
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

    // 片方が game over になった後、もう一方の攻撃は敗北側の盤面へ入らず保留のまま残る。
    // 敗北側はロックしていないため、advance は apply_pending_garbage の対象にしない（実装どおりの扱い）。
    {
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        session.queue_attack(1, 5);
        (void)session.game(0).hard_drop();
        session.advance();
        assert(session.game(0).game_over());
        assert(session.result(0).defeated);

        const int received_before = session.result(0).garbage_received;
        const Board before = session.game(0).board();
        session.queue_attack(1, 2);
        (void)session.game(1).hard_drop();
        session.advance();

        assert(session.result(0).defeated);
        assert(session.result(0).incoming_garbage == 2);
        assert(session.result(0).garbage_received == received_before);
        assert(same_occupancy(before, session.game(0).board()));
    }

    // 片方だけが game over なら、生存側を勝者とする（Python の _winner_player と同じ）。
    {
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        session.queue_attack(1, 5);
        (void)session.game(0).hard_drop();
        session.advance();

        assert(session.game(0).game_over());
        assert(!session.game(1).game_over());
        assert(session.winner().has_value());
        assert(*session.winner() == 1);
        assert(session.result(0).defeated);
        assert(!session.result(1).defeated);
    }

    // 同時敗北（両方の game over）は勝者を決めない（引き分け）。
    {
        VersusSession session(GameState(3, 4, 4, 0), GameState(4, 4, 4, 0));
        (void)session.game(0).add_garbage(std::vector<int>(5, 0));
        (void)session.game(1).add_garbage(std::vector<int>(5, 0));
        session.advance();

        assert(session.game(0).game_over());
        assert(session.game(1).game_over());
        assert(session.result(0).defeated);
        assert(session.result(1).defeated);
        assert(!session.winner().has_value());
    }

    // 両方が生存している時は勝者が決まらない。おじゃまの保留だけでは勝敗は変わらない。
    {
        VersusSession session(GameState(5), GameState(6));
        assert(!session.winner().has_value());

        session.queue_attack(0, 2);
        session.advance();
        assert(!session.game(0).game_over());
        assert(!session.game(1).game_over());
        assert(!session.winner().has_value());
    }

    // 両者が配置上限に達すると、勝敗が決まらなくても引き分けになる（Python の上限到達と同じ）。
    {
        VersusSession session(GameState(7), GameState(8));
        (void)session.game(0).hard_drop();
        (void)session.game(0).hard_drop();
        (void)session.game(1).hard_drop();
        (void)session.game(1).hard_drop();
        assert(!session.game(0).game_over());
        assert(!session.game(1).game_over());
        assert(session.game(0).pieces_locked() == 2);
        assert(session.game(1).pieces_locked() == 2);

        // 上限2では両者到達で引き分け。上限3ではまだ未決定。
        const VersusSession::MatchResult at_limit = session.outcome(2);
        assert(at_limit.status == VersusSession::MatchStatus::draw);
        assert(!at_limit.winner.has_value());
        const VersusSession::MatchResult before_limit = session.outcome(3);
        assert(before_limit.status == VersusSession::MatchStatus::undecided);
        assert(!before_limit.winner.has_value());
        // 既存の winner() は変わらず、勝者なしを返す。
        assert(!session.winner().has_value());
    }

    // 片方だけが game over なら、MatchResult の勝者はもう一方になる。
    {
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        session.queue_attack(1, 5);
        (void)session.game(0).hard_drop();
        session.advance();

        const VersusSession::MatchResult result = session.outcome(100);
        assert(result.status == VersusSession::MatchStatus::winner);
        assert(result.winner.has_value());
        assert(*result.winner == 1);
        assert(*session.winner() == *result.winner);
    }

    // 同時敗北は勝者なしの引き分けになり、winner() の nullopt と区別できる。
    {
        VersusSession session(GameState(3, 4, 4, 0), GameState(4, 4, 4, 0));
        (void)session.game(0).add_garbage(std::vector<int>(5, 0));
        (void)session.game(1).add_garbage(std::vector<int>(5, 0));
        session.advance();

        const VersusSession::MatchResult result = session.outcome(100);
        assert(result.status == VersusSession::MatchStatus::draw);
        assert(!result.winner.has_value());
        assert(!session.winner().has_value());
    }

    // 同じ入力で、共通関数 decide_winner_by_defeat と winner() と outcome() が同じ勝者を返す（旧の二重判定と同じ結果）。
    // 旧の期待値は、両者生存なら勝者なし、片方だけの敗北ならもう片方が勝者、同時敗北なら勝者なし。
    {
        // 両者生存: 勝者なし、outcome は未決定。
        VersusSession session(GameState(21), GameState(22));
        assert(!decide_winner_by_defeat(false, false).has_value());
        assert(!session.winner().has_value());
        assert(session.outcome(100).status == VersusSession::MatchStatus::undecided);
    }
    {
        // プレイヤー0だけが敗北: 勝者は1、outcome も勝者1。
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        session.queue_attack(1, 5);
        (void)session.game(0).hard_drop();
        session.advance();
        assert(decide_winner_by_defeat(true, false) == std::optional<int>(1));
        assert(session.winner() == std::optional<int>(1));
        const VersusSession::MatchResult result = session.outcome(100);
        assert(result.status == VersusSession::MatchStatus::winner);
        assert(result.winner == std::optional<int>(1));
    }
    {
        // プレイヤー1だけが敗北: 勝者は0、outcome も勝者0。
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        session.queue_attack(0, 5);
        (void)session.game(1).hard_drop();
        session.advance();
        assert(decide_winner_by_defeat(false, true) == std::optional<int>(0));
        assert(session.winner() == std::optional<int>(0));
        const VersusSession::MatchResult result = session.outcome(100);
        assert(result.status == VersusSession::MatchStatus::winner);
        assert(result.winner == std::optional<int>(0));
    }
    {
        // 同時敗北: 勝者なし、outcome は引き分け。
        VersusSession session(GameState(3, 4, 4, 0), GameState(4, 4, 4, 0));
        (void)session.game(0).add_garbage(std::vector<int>(5, 0));
        (void)session.game(1).add_garbage(std::vector<int>(5, 0));
        session.advance();
        assert(!decide_winner_by_defeat(true, true).has_value());
        assert(!session.winner().has_value());
        assert(session.outcome(100).status == VersusSession::MatchStatus::draw);
    }

    // 上限が1未満の outcome は std::invalid_argument で拒否する。
    {
        VersusSession session(GameState(1), GameState(2));
        assert(throws_invalid_argument([&] { (void)session.outcome(0); }));
    }

    // 上限1（最小の有効値）: 未ロックなら未決定、両者が1ピースずつロックすると引き分けになる。
    {
        VersusSession session(GameState(31), GameState(32));
        assert(session.outcome(1).status == VersusSession::MatchStatus::undecided);
        (void)session.game(0).hard_drop();
        (void)session.game(1).hard_drop();
        session.advance();
        assert(!session.game(0).game_over());
        assert(!session.game(1).game_over());
        assert(session.game(0).pieces_locked() == 1);
        assert(session.game(1).pieces_locked() == 1);
        const VersusSession::MatchResult result = session.outcome(1);
        assert(result.status == VersusSession::MatchStatus::draw);
        assert(!result.winner.has_value());
    }

    // 片方だけが上限に達した時は引き分けにならず、未決定のままとする（引き分けは両者到達が条件）。
    {
        VersusSession session(GameState(33), GameState(34));
        (void)session.game(0).hard_drop();
        (void)session.game(0).hard_drop();
        (void)session.game(1).hard_drop();
        assert(session.game(0).pieces_locked() == 2);
        assert(session.game(1).pieces_locked() == 1);
        const VersusSession::MatchResult result = session.outcome(2);
        assert(result.status == VersusSession::MatchStatus::undecided);
        assert(!result.winner.has_value());
    }

    // 片方が game over で両者が上限に達していても、KO が先に判定され勝者になる（Python の順序: KO、上限）。
    {
        VersusSession session(GameState(1, 4, 4, 0), GameState(2, 4, 4, 0));
        session.queue_attack(1, 5);
        (void)session.game(0).hard_drop();
        session.advance();
        (void)session.game(1).hard_drop();
        assert(session.game(0).game_over());
        assert(!session.game(1).game_over());
        assert(session.game(0).pieces_locked() == 1);
        assert(session.game(1).pieces_locked() == 1);
        const VersusSession::MatchResult result = session.outcome(1);
        assert(result.status == VersusSession::MatchStatus::winner);
        assert(result.winner == std::optional<int>(1));
    }

    // 不正な入力は std::invalid_argument で拒否する。
    {
        VersusSession session(GameState(1), GameState(2));
        assert(throws_invalid_argument([&] { session.queue_attack(2, 1); }));
        assert(throws_invalid_argument([&] { session.queue_attack(0, -1); }));
        assert(throws_invalid_argument([&] { (void)session.result(-1); }));
        assert(throws_invalid_argument([&] { (void)session.game(2); }));
    }

    // 実ロック経路の確認。record_lock は直接呼ばず、貪欲法で GameState の公開操作だけを使う。
    // 2ライン同時消去のロックの直後に advance を呼び、攻撃量を attack_for_clear の期待値と比べる。
    // 攻撃量が0でないことも確認する（0 == 0 で通る経路を残さない）。
    // 上限内に2ライン消去できなければ失敗とし、ピース数と消去行数を標準エラーへ出す。
    {
        constexpr int kMaxPieces = 300;
        constexpr int kTargetLines = 2;
        VersusSession session(GameState(12345), GameState(54321), 7);
        bool double_clear = false;
        int pieces = 0;
        int total_cleared = 0;
        int double_clear_lines = 0;
        while (pieces < kMaxPieces && !double_clear && !session.game(0).game_over()) {
            const std::optional<GreedyPlan> plan = choose_greedy_plan(session.game(0));
            if (!plan.has_value()) {
                break;
            }
            const int lines_before = session.result(0).lines_cleared;
            const int outgoing_before = session.result(0).outgoing_attack;
            const int incoming_before = session.result(1).incoming_garbage;
            apply_plan(session.game(0), *plan);
            ++pieces;
            session.advance();

            const int cleared = session.result(0).lines_cleared - lines_before;
            total_cleared = session.result(0).lines_cleared;
            if (cleared < kTargetLines) {
                continue;
            }
            double_clear = true;
            double_clear_lines = cleared;
            const LockEvent event = *session.game(0).last_lock_event();
            assert(event.lines == cleared);
            const int expected = attack_for_clear(
                event.lines, event.combo, event.back_to_back, event.t_spin, event.perfect_clear);
            const int actual = session.result(0).outgoing_attack - outgoing_before;
            // 攻撃量が0のままでは検証にならないため、期待値と実測値の両方が0より大きいことを確認する。
            assert(expected > 0);
            assert(actual > 0);
            assert(actual == expected);
            assert(session.result(1).incoming_garbage - incoming_before == expected);
            assert(session.result(1).garbage_received == 0);
        }
        // 2ライン消去できなかった場合は理由を標準エラーへ出して失敗にする。
        if (!double_clear) {
            std::fprintf(stderr,
                         "実ロック経路の失敗: %d ピースで累計 %d 行消去、2ライン同時消去に到達せず（上限 %d）\n",
                         pieces, total_cleared, kMaxPieces);
        } else {
            std::fprintf(stderr, "実ロック経路: %d ピースで %d 行同時消去（上限 %d）\n",
                         pieces, double_clear_lines, kMaxPieces);
        }
        assert(double_clear);
    }

    return 0;
}
