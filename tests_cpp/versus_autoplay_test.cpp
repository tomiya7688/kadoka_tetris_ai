#include "kadoka/tetris/runtime/versus_autoplay.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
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
    test_determinism(failures);
    test_piece_limit_draw(failures);
    test_piece_limit_bound(failures);
    test_invalid_limit(failures);
    test_decisive_game(failures);
    if (failures != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    return 0;
}
