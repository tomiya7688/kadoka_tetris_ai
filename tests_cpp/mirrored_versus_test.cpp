#include "kadoka/tetris/runtime/mirrored_versus.hpp"
#include "kadoka/tetris/runtime/versus_autoplay.hpp"

#include <cstdint>
#include <cstdio>
#include <limits>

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
//   責務: [same_result: 2つの対戦結果が勝者・総ピース数・攻撃量・経過 tick の全項目で一致するかを返す]
//   処理: [各項目を順に比べる]
//   引数: [a: 比較する結果1, b: 比較する結果2]
//   戻り値: [全項目が一致すれば true]
//   副作用: [なし]
//   エラー: [例外を送出しない]
//   補足: [勝者は std::optional の比較で、引き分け同士も一致とみなす]
// }
bool same_result(const VersusAutoplayResult& a, const VersusAutoplayResult& b) {
    return a.winner == b.winner && a.total_pieces == b.total_pieces && a.outgoing_attack == b.outgoing_attack &&
           a.ticks_used == b.ticks_used;
}

// {
//   責務: [test_mirrored_pair: 左右を入れ替えた対戦を同じ seed で行い、先後の集計が対称になることを確認する]
//   処理: [1: 座席を指定した版が既存の run_versus_autoplay と同じ結果になることを確かめる 2: 同じ seed の再実行が同じ結果になることを確かめる 3: 2局の集計が両局の数（2）になり、局の並び順を入れ替えても同じになることを確かめる]
//   引数: [failures: 失敗数の集計先]
//   戻り値: [なし]
//   副作用: [failures を増やすことがある]
//   エラー: [例外を送出しない]
//   補足: [対戦の先後の優劣は盤面の手順で変わりうるため、結果そのものの一致ではなく、集計の構造の対称性を確かめる]
// }
void test_mirrored_pair(int& failures) {
    constexpr std::uint64_t kSeed = 42;
    constexpr int kMaxPieces = 40;
    constexpr std::uint64_t kMaxTicks = std::numeric_limits<std::uint64_t>::max();

    // 座席を指定した版は、座席の並びが既存と同じならば既存の対戦と同じ結果になる
    const VersusAutoplayResult baseline = run_versus_autoplay(kSeed, CpuStrength::Easy, kMaxPieces, kMaxTicks);
    const VersusAutoplayResult seated = run_seated_versus(GameState(kSeed), GameState(kSeed + 1000), kSeed,
                                                          CpuStrength::Easy, kMaxPieces, kMaxTicks);
    check(same_result(seated, baseline), "seated versus matches run_versus_autoplay", failures);

    // 左右を入れ替えた対戦を同じ seed で行い、同じ seed の再実行は同じ結果になる
    const MirroredVersusResult mirrored = run_mirrored_versus(kSeed, CpuStrength::Easy, kMaxPieces, kMaxTicks);
    const MirroredVersusResult again = run_mirrored_versus(kSeed, CpuStrength::Easy, kMaxPieces, kMaxTicks);
    check(same_result(mirrored.normal, again.normal) && same_result(mirrored.mirrored, again.mirrored),
          "same seed gives the same mirrored pair", failures);
    check(same_result(mirrored.normal, baseline), "normal leg matches the baseline", failures);

    // 先後の集計は2局分になり、局の並び順を入れ替えても同じになる
    const SeatTally tally = tally_seats(mirrored);
    const SeatTally swapped_tally = tally_seats(swap_legs(mirrored));
    check(tally.first_wins + tally.second_wins + tally.draws == 2, "seat tally counts both legs", failures);
    check(tally.first_wins == swapped_tally.first_wins && tally.second_wins == swapped_tally.second_wins &&
              tally.draws == swapped_tally.draws,
          "seat tally is symmetric under leg order", failures);
}

} // namespace

int main() {
    int failures = 0;
    test_mirrored_pair(failures);
    if (failures != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("mirrored versus tests passed");
    return 0;
}
