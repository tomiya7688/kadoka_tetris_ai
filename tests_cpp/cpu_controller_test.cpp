#include "kadoka/tetris/cpu_controller.hpp"

#include "kadoka/tetris/cpu_reachable_search.hpp"
#include "kadoka/tetris/lookahead_search.hpp"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

using namespace kadoka::tetris;

namespace kadoka::tetris {} // namespace kadoka::tetris

namespace {

int failures = 0;

// {
//   責務: [expect_near: 実数値が期待値と許容誤差内で一致するか確認し、不一致を標準エラーへ出力する]
//   処理: [1: 差の絶対値を求める 2: 許容誤差を超えたら失敗数を増やす]
//   引数: [name: 検査名 actual: 実際の値 expected: 期待値]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_near(const char* name, double actual, double expected) {
    if (std::fabs(actual - expected) > 1e-12) {
        std::fprintf(stderr, "FAIL %s: actual=%.17g expected=%.17g\n", name, actual, expected);
        ++failures;
    }
}

// {
//   責務: [expect_true: 条件が真であることを確認し、偽なら名前を標準エラーへ出力する]
//   処理: [1: 条件を判定する 2: 偽なら失敗数を増やす]
//   引数: [name: 検査名 condition: 検査する条件]
//   戻り値: [なし]
//   副作用: [条件が偽の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_true(const char* name, bool condition) {
    if (!condition) {
        std::fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
}

// {
//   責務: [expect_mode: 攻守モードが期待値と一致するか確認する]
//   処理: [1: 実際のモードと期待値を比較する 2: 不一致なら失敗数を増やす]
//   引数: [name: 検査名 actual: 実際のモード expected: 期待するモード]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_mode(const char* name, VersusMode actual, VersusMode expected) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL %s: mode=%d expected=%d\n", name, static_cast<int>(actual),
                     static_cast<int>(expected));
        ++failures;
    }
}

// {
//   責務: [expect_weights_equal: 盤面評価の重みが期待値と全項目で一致するか確認する]
//   処理: [1: 各項目を許容誤差つきで比較する 2: 不一致の項目があれば失敗数を増やす]
//   引数: [name: 検査名 actual: 実際の重み expected: 期待する重み]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_weights_equal(const char* name, const BoardWeights& actual, const BoardWeights& expected) {
    expect_near((std::string(name) + ".cleared_lines").c_str(), actual.cleared_lines, expected.cleared_lines);
    expect_near((std::string(name) + ".aggregate_height").c_str(), actual.aggregate_height, expected.aggregate_height);
    expect_near((std::string(name) + ".max_height").c_str(), actual.max_height, expected.max_height);
    expect_near((std::string(name) + ".holes").c_str(), actual.holes, expected.holes);
    expect_near((std::string(name) + ".covered_hole_cells").c_str(), actual.covered_hole_cells,
                expected.covered_hole_cells);
    expect_near((std::string(name) + ".bumpiness").c_str(), actual.bumpiness, expected.bumpiness);
}

// {
//   責務: [same_cells: 2つの盤面の占有セル一覧が同じ順序・同じ内容か確認する]
//   処理: [1: 件数を比較する 2: 各座標を先頭から順に比較する]
//   引数: [a: 比較する占有セル一覧 b: 比較する占有セル一覧]
//   戻り値: [一致すれば true]
//   副作用: [なし]
// }
bool same_cells(const std::vector<Position>& a, const std::vector<Position>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (!(a[i] == b[i])) {
            return false;
        }
    }
    return true;
}

// {
//   責務: [test_defense_scales_weights: 防御の状況で重みが防御の倍率になり、モードの重みも防御のものになることを確認する]
//   処理: [1: 妨害3行の状況で決定を得る 2: モードが Defense であることを確認する 3: 基礎の重みに防御の倍率を掛けた値と比較する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void test_defense_scales_weights() {
    const Board board;
    const BoardWeights base{};
    VersusModeInput situation{};
    situation.incoming_garbage = 3;

    const CpuDecision decision = decide_cpu(board, PieceType::T, {PieceType::I}, base, CpuStrength::Hard, situation);
    expect_mode("defense.mode", decision.mode, VersusMode::Defense);

    BoardWeights expected = base;
    expected.cleared_lines *= 1.25;
    expected.aggregate_height *= 1.35;
    expected.max_height *= 1.50;
    expected.holes *= 1.40;
    expected.covered_hole_cells *= 1.50;
    expected.bumpiness *= 1.10;
    // 防御の倍率を掛けた期待値と一致すること
    expect_weights_equal("defense.weights", scale_board_weights(base, decision.mode), expected);

    expect_near("defense.attack_weight", decision.mode_weights.attack_weight, 1.0);
    expect_near("defense.tspin_weight", decision.mode_weights.tspin_readiness_weight, 0.25);
    expect_near("defense.pc_weight", decision.mode_weights.perfect_clear_readiness_weight, 0.0);
}

// {
//   責務: [test_neutral_equals_base: 中立の状況では重みが基礎の重みと同じになることを確認する]
//   処理: [1: 妨害も高さも無い状況で決定を得る 2: モードが Neutral であることを確認する 3: 重みが base と一致することを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void test_neutral_equals_base() {
    const Board board;
    BoardWeights base{};
    base.holes = -5.5;
    const VersusModeInput situation{};

    const CpuDecision decision = decide_cpu(board, PieceType::O, {}, base, CpuStrength::Normal, situation);
    expect_mode("neutral.mode", decision.mode, VersusMode::Neutral);
    expect_weights_equal("neutral.weights", scale_board_weights(base, decision.mode), base);
}

// {
//   責務: [test_easy_profile: 弱い段階で深さ1・行動間隔6となり、現在のミノだけで配置を選ぶことを確認する]
//   処理: [1: Easy で決定を得る 2: 行動間隔が6であることを確認する 3: 配置が出発点から到達可能な配置のうち最良のものと一致することを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
//   補足: [深さ1の根の候補は、ハードドロップ候補ではなく到達可能配置へ切り替えたため、期待値も best_placement_reachable で求める。出発点は ((盤面の幅 - 4) / 2, 0) で、GameState::spawn と同じ位置]
// }
void test_easy_profile() {
    const Board board;
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::I, PieceType::O};

    const CpuDecision decision = decide_cpu(board, PieceType::T, next, base, CpuStrength::Easy, situation);
    expect_true("easy.interval", decision.action_interval_ticks == 6);
    expect_true("easy.has_placement", decision.placement.has_value());
    if (decision.placement) {
        const int spawn_x = (board.width() - 4) / 2;
        const auto expected =
            best_placement_reachable(board, PieceType::T, spawn_x, 0, scale_board_weights(base, decision.mode));
        expect_true("easy.placement_has_expected", expected.has_value());
        if (expected) {
            expect_true("easy.placement_candidate", decision.placement->placement == expected->placement);
            expect_near("easy.placement_score", decision.placement->score, expected->score);
        }
    }
}

// {
//   責務: [test_hard_profile: 強い段階で深さ3・行動間隔1となり、先読みで配置を選ぶことを確認する]
//   処理: [1: Hard で決定を得る 2: 行動間隔が1であることを確認する 3: 配置が深さ3の先読み結果と一致することを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void test_hard_profile() {
    const Board board;
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::I, PieceType::O};

    const CpuDecision decision = decide_cpu(board, PieceType::T, next, base, CpuStrength::Hard, situation);
    expect_true("hard.interval", decision.action_interval_ticks == 1);
    expect_true("hard.has_placement", decision.placement.has_value());

    const auto expected =
        best_placement_lookahead(board, PieceType::T, next, scale_board_weights(base, decision.mode), 3, 0.35);
    expect_true("hard.expected_has_placement", expected.has_value());
    if (decision.placement && expected) {
        expect_true("hard.placement_candidate", decision.placement->placement == expected->placement);
        expect_near("hard.placement_score", decision.placement->score, expected->score);
    }
}

// {
//   責務: [test_unplaceable_board: 置けない盤面では配置が空になり、例外を送出しないことを確認する]
//   処理: [1: 1x1 の盤面（どのミノも置けない）で各強さの決定を得る 2: 配置が空であることを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void test_unplaceable_board() {
    const Board tiny(1, 1, 0);
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::I};

    const CpuDecision easy = decide_cpu(tiny, PieceType::T, next, base, CpuStrength::Easy, situation);
    expect_true("unplaceable.easy_empty", !easy.placement.has_value());

    const CpuDecision hard = decide_cpu(tiny, PieceType::T, next, base, CpuStrength::Hard, situation);
    expect_true("unplaceable.hard_empty", !hard.placement.has_value());
}

// {
//   責務: [test_board_unchanged: 決定の過程で盤面の占有セルが変わらないことを確認する]
//   処理: [1: 穴のある garbage 行を含む盤面の占有セルを控える 2: 各強さで決定を得る 3: 占有セルが控えと一致することを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void test_board_unchanged() {
    Board board;
    static_cast<void>(board.add_garbage({3}));
    const std::vector<Position> before = board.occupied_cells();
    const BoardWeights base{};
    VersusModeInput situation{};
    situation.incoming_garbage = 3;
    const std::vector<PieceType> next{PieceType::I, PieceType::O};

    static_cast<void>(decide_cpu(board, PieceType::T, next, base, CpuStrength::Easy, situation));
    static_cast<void>(decide_cpu(board, PieceType::T, next, base, CpuStrength::Hard, situation));
    expect_true("board_unchanged", same_cells(before, board.occupied_cells()));
}

// {
//   責務: [make_well_board: 最下段から3行の、0列だけ空いた盤面を作る（縦のIが入る井戸）]
//   処理: [1: 穴が0列のgarbage行を3行追加する]
//   引数: []
//   戻り値: [作成した盤面]
//   副作用: [なし]
// }
Board make_well_board() {
    Board board;
    for (int i = 0; i < 3; ++i) {
        static_cast<void>(board.add_garbage({0}));
    }
    return board;
}

// {
//   責務: [test_hold_chosen_when_held_is_better: ホールドが可能で保有ミノの評価が高い時だけ hold が真になることを確認する]
//   処理: [1: 井戸の盤面で、現在のOに対して保有のIで決定を得る 2: hold が真で、配置が保有のIの先読み結果と一致することを確認する 3: ホール不可なら hold が偽で、従来の決定と一致することを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
//   補足: [仮定: 閾値は0（差が正なら切替）。Hard の深さ3・割引0.35 を使う]
// }
void test_hold_chosen_when_held_is_better() {
    const Board board = make_well_board();
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::O, PieceType::T};

    const CpuDecision held = decide_cpu_with_hold(board, PieceType::O, next, base, CpuStrength::Hard, situation,
                                                  HoldContext{PieceType::I, true});
    expect_true("hold.chosen", held.hold);
    expect_true("hold.chosen_has_placement", held.placement.has_value());
    const auto expected_i =
        best_placement_lookahead(board, PieceType::I, next, scale_board_weights(base, held.mode), 3, 0.35);
    expect_true("hold.chosen_expected", expected_i.has_value());
    if (held.placement && expected_i) {
        expect_true("hold.chosen_candidate", held.placement->placement == expected_i->placement);
        expect_near("hold.chosen_score", held.placement->score, expected_i->score);
    }

    // ホール不可なら、保有があっても hold は偽のまま、現在のミノの決定と一致する
    const CpuDecision blocked = decide_cpu_with_hold(board, PieceType::O, next, base, CpuStrength::Hard, situation,
                                                     HoldContext{PieceType::I, false});
    const CpuDecision plain = decide_cpu(board, PieceType::O, next, base, CpuStrength::Hard, situation);
    expect_true("hold.blocked_false", !blocked.hold);
    expect_true("hold.blocked_same_placement", blocked.placement.has_value() == plain.placement.has_value());
    if (blocked.placement && plain.placement) {
        expect_true("hold.blocked_candidate", blocked.placement->placement == plain.placement->placement);
        expect_near("hold.blocked_score", blocked.placement->score, plain.placement->score);
    }
}

// {
//   責務: [test_hold_disabled_for_easy: 弱い段階（Easy）では保有が良くてもホールドしないことを確認する]
//   処理: [1: 井戸の盤面で Easy・ホール可能・保有のIで決定を得る 2: hold が偽のままで、配置が現在のミノの決定と一致することを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
//   補足: [仮定: Easy ではホールドを使わない（設計の未決の点5を保守的な既定で決める）]
// }
void test_hold_disabled_for_easy() {
    const Board board = make_well_board();
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::O, PieceType::T};

    const CpuDecision decision = decide_cpu_with_hold(board, PieceType::O, next, base, CpuStrength::Easy, situation,
                                                      HoldContext{PieceType::I, true});
    const CpuDecision plain = decide_cpu(board, PieceType::O, next, base, CpuStrength::Easy, situation);
    expect_true("easy_hold.false", !decision.hold);
    expect_true("easy_hold.same_placement", decision.placement.has_value() == plain.placement.has_value());
    if (decision.placement && plain.placement) {
        expect_true("easy_hold.candidate", decision.placement->placement == plain.placement->placement);
    }
}

// {
//   責務: [test_hold_tie_keeps_current: 保有のミノが現在のミノと同じで評価も同点なら、ホールドせず現在のミノを置くことを確認する]
//   処理: [1: 現在のTと保有のTで決定を得る 2: hold が偽であることを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void test_hold_tie_keeps_current() {
    const Board board = make_well_board();
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::O, PieceType::T};

    const CpuDecision decision = decide_cpu_with_hold(board, PieceType::T, next, base, CpuStrength::Hard, situation,
                                                      HoldContext{PieceType::T, true});
    expect_true("tie_hold.false", !decision.hold);
    expect_true("tie_hold.has_placement", decision.placement.has_value());
}

// {
//   責務: [test_hold_empty_uses_next_front: 保有が空の時、入れ替え後のミノは next[0] として判断されることを確認する]
//   処理: [1: 保有が空・ホール可能で決定を得る 2: next[0] の先読み（next[1..]）の評価と現在のミノの評価を比べた結果と hold が一致することを確認する 3: hold が真なら配置が next[0] の結果と一致することを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
//   補足: [仮定: 同点は現在のミノを置く。閾値は0]
// }
void test_hold_empty_uses_next_front() {
    const Board board = make_well_board();
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::I, PieceType::O, PieceType::T};

    const CpuDecision decision = decide_cpu_with_hold(board, PieceType::O, next, base, CpuStrength::Hard, situation,
                                                      HoldContext{std::nullopt, true});
    const BoardWeights scaled = scale_board_weights(base, decision.mode);
    const auto current_best = best_placement_lookahead(board, PieceType::O, next, scaled, 3, 0.35);
    const auto swapped_best =
        best_placement_lookahead(board, PieceType::I, {PieceType::O, PieceType::T}, scaled, 3, 0.35);
    expect_true("empty_hold.has_current", current_best.has_value());
    expect_true("empty_hold.has_swapped", swapped_best.has_value());
    if (current_best && swapped_best) {
        const bool expected_hold = swapped_best->score > current_best->score;
        expect_true("empty_hold.matches_rule", decision.hold == expected_hold);
        const auto& expected = expected_hold ? swapped_best : current_best;
        expect_true("empty_hold.candidate", decision.placement && decision.placement->placement == expected->placement);
    }
}

// {
//   責務: [test_hold_without_swapped_placement: 入れ替え後のミノを置けない時はホールドしないことを確認する]
//   処理: [1: 幅3・高さ2の盤面で、現在のTは置けるが保有のIは置けない決定を得る 2: hold が偽で、現在のミノの配置が残ることを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void test_hold_without_swapped_placement() {
    const Board narrow(3, 2, 0);
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::O};

    const CpuDecision decision = decide_cpu_with_hold(narrow, PieceType::T, next, base, CpuStrength::Hard, situation,
                                                      HoldContext{PieceType::I, true});
    expect_true("no_swapped.false", !decision.hold);
    expect_true("no_swapped.current_kept", decision.placement.has_value());
}

// {
//   責務: [test_decide_cpu_hold_overload: 保有ミノを渡す decide_cpu がホールを選べ、保有を渡さない従来版は選ばないことを確認する]
//   処理: [1: 井戸の盤面で、保有のIを渡す decide_cpu の結果が decide_cpu_with_hold と一致することを確認する 2: hold が真であることを確認する 3: 従来の6引数 decide_cpu は hold が偽であることを確認する 4: ホール不可の時は従来版と同じ決定になることを確認する]
//   引数: []
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
//   補足: [6引数版は HoldContext{} で判断するため、ホールは選ばれない。Hard の深さ3を使う]
// }
void test_decide_cpu_hold_overload() {
    const Board board = make_well_board();
    const BoardWeights base{};
    const VersusModeInput situation{};
    const std::vector<PieceType> next{PieceType::O, PieceType::T};

    const CpuDecision via_overload =
        decide_cpu(board, PieceType::O, next, base, CpuStrength::Hard, situation, HoldContext{PieceType::I, true});
    const CpuDecision via_hold = decide_cpu_with_hold(board, PieceType::O, next, base, CpuStrength::Hard, situation,
                                                      HoldContext{PieceType::I, true});
    expect_true("overload.hold_chosen", via_overload.hold);
    expect_true("overload.same_hold", via_overload.hold == via_hold.hold);
    expect_true("overload.has_placement", via_overload.placement.has_value() && via_hold.placement.has_value());
    if (via_overload.placement && via_hold.placement) {
        expect_true("overload.same_candidate", via_overload.placement->placement == via_hold.placement->placement);
        expect_near("overload.same_score", via_overload.placement->score, via_hold.placement->score);
    }

    // 従来の6引数版は保有情報を持たないため、ホールを選ばない。
    const CpuDecision plain = decide_cpu(board, PieceType::O, next, base, CpuStrength::Hard, situation);
    expect_true("overload.plain_no_hold", !plain.hold);

    // ホール不可なら、7引数版も従来版と同じ決定になる。
    const CpuDecision blocked =
        decide_cpu(board, PieceType::O, next, base, CpuStrength::Hard, situation, HoldContext{PieceType::I, false});
    expect_true("overload.blocked_no_hold", !blocked.hold);
    expect_true("overload.blocked_same", blocked.placement.has_value() == plain.placement.has_value());
    if (blocked.placement && plain.placement) {
        expect_true("overload.blocked_candidate", blocked.placement->placement == plain.placement->placement);
        expect_near("overload.blocked_score", blocked.placement->score, plain.placement->score);
    }
}

} // namespace

// {
//   責務: [main: CPU 制御の入口の検査をすべて実行し、結果を終了コードで返す]
//   処理: [1: 各検査を順に実行する 2: 失敗数が0なら成功、1件以上なら失敗を返す]
//   引数: []
//   戻り値: [全て成功なら EXIT_SUCCESS、失敗があれば EXIT_FAILURE]
//   副作用: [失敗の内容を標準エラーへ出力する]
// }
int main() {
    test_defense_scales_weights();
    test_neutral_equals_base();
    test_easy_profile();
    test_hard_profile();
    test_unplaceable_board();
    test_board_unchanged();
    test_hold_chosen_when_held_is_better();
    test_hold_disabled_for_easy();
    test_hold_tie_keeps_current();
    test_hold_empty_uses_next_front();
    test_hold_without_swapped_placement();
    test_decide_cpu_hold_overload();

    if (failures != 0) {
        std::fprintf(stderr, "cpu_controller tests failed: %d\n", failures);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
