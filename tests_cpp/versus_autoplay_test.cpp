#include "kadoka/tetris/runtime/versus_autoplay.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <stdexcept>

using namespace kadoka::tetris;
using namespace kadoka::tetris::runtime;

namespace {

// {
//   責務: [check: 条件が偽なら失敗として数え、標準エラーへ場所を出す]
//   処理: [条件を評価し、偽なら失敗数を1増やして表示する]
//   引数: [condition: 確認する条件, label: 失敗時に表示する名前, failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やし、失敗時に標準エラーへ出力する]
//   エラー: [例外を送出しない]
//   補足: [assert と違い NDEBUG の影響を受けない]
// }
void check(bool condition, const char* label, int& failures) {
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAILED: %s\n", label);
    }
}

// {
//   責務: [same_result: 2つの対戦結果が勝者・総ピース数・攻撃量の全項目で一致するかを返す]
//   処理: [勝者・総ピース数・両プレイヤーの攻撃量を順に比べる]
//   引数: [a: 比較する結果1, b: 比較する結果2]
//   戻り値: [全項目が一致すれば true]
//   副作用: [なし]
//   エラー: [例外を送出しない]
//   補足: [勝者は std::optional の比較で、引き分け同士も一致とみなす]
// }
bool same_result(const VersusAutoplayResult& a, const VersusAutoplayResult& b) {
    return a.winner == b.winner && a.total_pieces == b.total_pieces && a.outgoing_attack == b.outgoing_attack;
}

// {
//   責務: [test_winner_rule: 敗北の組み合わせから勝者を決める規則を確認する]
//   処理: [両者生存と両者敗北は引き分け、片方だけの敗北はもう片方の勝ちになることを確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [盤面を使わず、decide_versus_winner の純粋な判定だけを見る]
// }
void test_winner_rule(int& failures) {
    check(!decide_versus_winner(false, false).has_value(), "both alive is a draw", failures);
    check(!decide_versus_winner(true, true).has_value(), "both lost at once is a draw", failures);
    check(decide_versus_winner(true, false) == std::optional<int>(1), "player 0 lost so player 1 wins", failures);
    check(decide_versus_winner(false, true) == std::optional<int>(0), "player 1 lost so player 0 wins", failures);
}

// {
//   責務: [test_rule_matches_core: runtime の decide_versus_winner が core の共通判定と同じ勝者を返すことを確認する]
//   処理: [4通りの敗北の組み合わせで、decide_versus_winner と decide_winner_by_defeat の結果と期待値を比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [判定の統一後も、旧の二重判定と同じ期待値になることを確かめる]
// }
void test_rule_matches_core(int& failures) {
    const std::array<bool, 2> states{false, true};
    for (const bool lost0 : states) {
        for (const bool lost1 : states) {
            const std::optional<int> runtime_winner = decide_versus_winner(lost0, lost1);
            const std::optional<int> core_winner = kadoka::tetris::decide_winner_by_defeat(lost0, lost1);
            check(runtime_winner == core_winner, "runtime and core winner rules agree", failures);
        }
    }
    check(decide_versus_winner(false, false) == std::nullopt, "rule: both alive has no winner", failures);
    check(decide_versus_winner(true, true) == std::nullopt, "rule: both lost has no winner", failures);
    check(decide_versus_winner(true, false) == std::optional<int>(1), "rule: player 0 lost gives player 1", failures);
    check(decide_versus_winner(false, true) == std::optional<int>(0), "rule: player 1 lost gives player 0", failures);
}

// {
//   責務: [test_determinism: 同じ引数の2回の対戦が一致することを確認する]
//   処理: [同じ seed・強さ・上限で2回実行し、結果を比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [決定性の確認に使う]
// }
void test_determinism(int& failures) {
    const VersusAutoplayResult first = run_versus_autoplay(42, CpuStrength::Easy, 120);
    const VersusAutoplayResult second = run_versus_autoplay(42, CpuStrength::Easy, 120);
    check(same_result(first, second), "same arguments give the same result", failures);
}

// {
//   責務: [test_piece_limit_draw: 上限に達して両者生存なら引き分けになり、総ピース数が上限を超えないことを確認する]
//   処理: [上限1と2で実行し、引き分け・総ピース数・攻撃量0を確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [少ないミノでは1行も消えず、攻撃も発生しないため攻撃量は0になる]
// }
void test_piece_limit_draw(int& failures) {
    const VersusAutoplayResult one = run_versus_autoplay(3, CpuStrength::Easy, 1);
    check(!one.winner.has_value(), "limit 1 is a draw", failures);
    check(one.total_pieces == 1, "limit 1 places exactly one piece", failures);
    check(one.outgoing_attack == std::array<int, 2>{0, 0}, "limit 1 has no attack", failures);

    const VersusAutoplayResult two = run_versus_autoplay(3, CpuStrength::Easy, 2);
    check(!two.winner.has_value(), "limit 2 is a draw", failures);
    check(two.total_pieces == 2, "limit 2 places exactly two pieces", failures);
    check(two.outgoing_attack == std::array<int, 2>{0, 0}, "limit 2 has no attack", failures);
}

// {
//   責務: [test_piece_limit_bound: 奇数の上限でも総ピース数が上限を超えず、勝者が正しい範囲になることを確認する]
//   処理: [上限7で複数シードを実行し、総ピース数が上限以下、勝者が0か1か空であることを確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [奇数上限では片方のプレイヤーが1手少なくなることがある]
// }
void test_piece_limit_bound(int& failures) {
    constexpr int kLimit = 7;
    for (std::uint64_t seed = 1; seed <= 5; ++seed) {
        const VersusAutoplayResult result = run_versus_autoplay(seed, CpuStrength::Normal, kLimit);
        check(result.total_pieces >= 1 && result.total_pieces <= kLimit, "total pieces stay within the limit",
              failures);
        check(!result.winner.has_value() || *result.winner == 0 || *result.winner == 1,
              "winner is player 0, player 1, or a draw", failures);
    }
}

// {
//   責務: [test_invalid_limit: 上限が0以下なら例外になることを確認する]
//   処理: [上限0で呼び、std::invalid_argument が送出されることを確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない（想定外の例外は捕まえて失敗として数える）]
//   補足: [上限0は benchmark_runner と同じく拒否する]
// }
void test_invalid_limit(int& failures) {
    bool thrown = false;
    try {
        (void)run_versus_autoplay(1, CpuStrength::Easy, 0);
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    check(thrown, "max_pieces 0 throws invalid_argument", failures);

    bool tick_thrown = false;
    try {
        (void)run_versus_autoplay(1, CpuStrength::Easy, 10, 0);
    } catch (const std::invalid_argument&) {
        tick_thrown = true;
    }
    check(tick_thrown, "max_ticks 0 throws invalid_argument", failures);
}

// {
//   責務: [test_tick_limit_draw: tick 上限に達して両者生存なら引き分けになり、総ピース数が上限を超えないことを確認する]
//   処理: [決着する seed 2 を tick 上限1と100で実行し、勝者が空で総ピース数が上限内に収まることを確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [上限1は行動の終わり時刻6が上限を超えるため1手も進まず総ピース数は0になる。上限100は tick 上限で止まり、上限なしの134より少ない]
// }
void test_tick_limit_draw(int& failures) {
    const VersusAutoplayResult one = run_versus_autoplay(2, CpuStrength::Easy, 1500, 1);
    check(!one.winner.has_value(), "tick limit 1 is a draw", failures);
    check(one.total_pieces == 0 && one.ticks_used == 0,
          "tick limit 1 places no piece because the first action would end at tick 6", failures);

    const VersusAutoplayResult hundred = run_versus_autoplay(2, CpuStrength::Easy, 1500, 100);
    check(!hundred.winner.has_value(), "tick limit 100 is a draw", failures);
    check(hundred.total_pieces >= 1 && hundred.total_pieces < 134, "tick limit 100 stops before the game ends",
          failures);
}

// {
//   責務: [test_loss_wins_under_tick_limit: tick 上限に達する前に片方が敗北すれば、その相手が勝者になることを確認する]
//   処理: [決着する seed 2 を十分大きい tick 上限で実行し、上限なしと同じ勝者・総ピース数・攻撃量になることを確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [上限なしの結果（勝者0、総ピース数134）は、対戦を実行して得た値を基準にしている]
// }
void test_loss_wins_under_tick_limit(int& failures) {
    const VersusAutoplayResult limited = run_versus_autoplay(2, CpuStrength::Easy, 1500, 100000);
    check(limited.winner == std::optional<int>(0), "loss under a large tick limit gives the winner", failures);
    check(limited.total_pieces == 134, "loss under a large tick limit keeps the piece count", failures);
    check(limited.outgoing_attack == std::array<int, 2>{13, 7}, "loss under a large tick limit keeps the attack",
          failures);
}

// {
//   責務: [test_default_matches_previous: tick 上限を省略した呼び出しが、上限の導入前と同じ結果になることを確認する]
//   処理: [導入前に得た3件の結果（勝者・総ピース数・攻撃量）を、省略時と無制限の明示指定の両方で比べる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [期待値は tick 上限の導入前の実装で実行して得た値。勝者1・総ピース数52、勝者0・134、引き分け・7]
// }
void test_default_matches_previous(int& failures) {
    constexpr std::uint64_t kUnlimited = std::numeric_limits<std::uint64_t>::max();

    const VersusAutoplayResult decided = run_versus_autoplay(1, CpuStrength::Easy, 120);
    check(decided.winner == std::optional<int>(1) && decided.total_pieces == 52 &&
              decided.outgoing_attack == std::array<int, 2>{2, 3},
          "default tick limit matches the previous result (seed 1)", failures);
    check(same_result(decided, run_versus_autoplay(1, CpuStrength::Easy, 120, kUnlimited)),
          "explicit unlimited tick limit matches the default (seed 1)", failures);

    const VersusAutoplayResult long_game = run_versus_autoplay(2, CpuStrength::Easy, 1500);
    check(long_game.winner == std::optional<int>(0) && long_game.total_pieces == 134 &&
              long_game.outgoing_attack == std::array<int, 2>{13, 7},
          "default tick limit matches the previous result (seed 2)", failures);
    check(same_result(long_game, run_versus_autoplay(2, CpuStrength::Easy, 1500, kUnlimited)),
          "explicit unlimited tick limit matches the default (seed 2)", failures);

    const VersusAutoplayResult draw = run_versus_autoplay(3, CpuStrength::Easy, 7);
    check(!draw.winner.has_value() && draw.total_pieces == 7 && draw.outgoing_attack == std::array<int, 2>{0, 0},
          "default tick limit matches the previous result (piece limit draw)", failures);
}

// {
//   責務: [test_ticks_used_within_limit: 経過 tick が上限を超えないことを確認する]
//   処理: [複数のシードと上限の組で対戦を実行し、ticks_used が上限以下になることを確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [上限7は行動間隔6の途中なので、上限を超える手を始めずに止まる。旧実装では12になっていた]
// }
void test_ticks_used_within_limit(int& failures) {
    constexpr std::array<std::uint64_t, 4> kLimits{7, 6, 13, 100};
    for (std::uint64_t seed = 1; seed <= 3; ++seed) {
        for (const std::uint64_t limit : kLimits) {
            const VersusAutoplayResult result = run_versus_autoplay(seed, CpuStrength::Easy, 1500, limit);
            check(result.ticks_used <= limit, "ticks_used stays within the tick limit", failures);
        }
    }
    const VersusAutoplayResult seven = run_versus_autoplay(1, CpuStrength::Easy, 1500, 7);
    check(seven.ticks_used == 6, "tick limit 7 stops at tick 6, before the next action would exceed it", failures);
}

// {
//   責務: [test_tick_limit_reached_is_draw: 上限の時点で両者が生存していれば、上限で止まって引き分けになることを確認する]
//   処理: [決着しない seed 2 を上限7で実行し、引き分け・総ピース数・経過 tick を確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [両者とも1手目（tick 0 から6へ）の後、次の行動の終わり時刻12が上限7を超えるので止まる]
// }
void test_tick_limit_reached_is_draw(int& failures) {
    const VersusAutoplayResult result = run_versus_autoplay(2, CpuStrength::Easy, 1500, 7);
    check(!result.winner.has_value(), "tick limit reached with both alive is a draw", failures);
    check(result.total_pieces == 2, "tick limit 7 places one action for each player", failures);
    check(result.ticks_used == 6, "tick limit 7 reports ticks_used 6", failures);
}

// {
//   責務: [test_limit_only_cuts_tail: 上限が行動の終わり時刻と一致する場合は、その手まで進むことを確認する]
//   処理: [上限12の結果を、上限12と同じ tick で止まった途中経過と比べ、上限を超える手が増えないことを確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [上限12なら両者が2手ずつ進めるので、総ピース数は4になる。上限を超える手は始めない]
// }
void test_limit_only_cuts_tail(int& failures) {
    const VersusAutoplayResult result = run_versus_autoplay(2, CpuStrength::Easy, 1500, 12);
    check(!result.winner.has_value(), "tick limit 12 with both alive is a draw", failures);
    check(result.total_pieces == 4, "tick limit 12 lets each player act twice", failures);
    check(result.ticks_used == 12, "tick limit 12 reports ticks_used 12", failures);
}

// {
//   責務: [test_decisive_game: 上限が大きい対戦で決着がつく局があり、その勝者が妥当な値になることを確認する]
//   処理: [複数シードを順に実行し、勝者が付いた最初の局で勝者と総ピース数を確認する]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [決着が1局も出なければ失敗とする]
// }
void test_decisive_game(int& failures) {
    bool decided = false;
    for (std::uint64_t seed = 1; seed <= 20 && !decided; ++seed) {
        const VersusAutoplayResult result = run_versus_autoplay(seed, CpuStrength::Easy, 1500);
        if (result.winner.has_value()) {
            decided = true;
            check(*result.winner == 0 || *result.winner == 1, "decisive winner is a player number", failures);
            check(result.total_pieces >= 2, "decisive game places pieces", failures);
            check(result.total_pieces <= 1500, "decisive game stays within the limit", failures);
        }
    }
    check(decided, "at least one game is decided within the limit", failures);
}

} // namespace

int main() {
    int failures = 0;
    test_winner_rule(failures);
    test_rule_matches_core(failures);
    test_determinism(failures);
    test_piece_limit_draw(failures);
    test_piece_limit_bound(failures);
    test_invalid_limit(failures);
    test_decisive_game(failures);
    test_tick_limit_draw(failures);
    test_loss_wins_under_tick_limit(failures);
    test_default_matches_previous(failures);
    test_ticks_used_within_limit(failures);
    test_tick_limit_reached_is_draw(failures);
    test_limit_only_cuts_tail(failures);
    if (failures != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    return 0;
}
