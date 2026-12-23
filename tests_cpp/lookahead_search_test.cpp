#include "kadoka/tetris/lookahead_search.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board_scoring.hpp"
#include "kadoka/tetris/cpu_reachable_search.hpp"
#include "kadoka/tetris/cpu_search.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/reachable_placement.hpp"

#include <cassert>
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [place_on_copy: 候補を盤面のコピーへ固定して行を消去した後の盤面を、テスト側で独立に作る]
//   処理: [盤面のコピーにミノを固定し、clear_full_rowsを行う]
//   引数: [board: 元の盤面 kind: ミノの種類 candidate: 配置候補]
//   戻り値: [消去後の盤面のコピー]
// }
Board place_on_copy(const Board& board, PieceType kind, const PlacementCandidate& candidate) {
    const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
    const Tetromino tetromino{kind, piece.cells()};
    Board copy = board;
    copy.lock(tetromino, Position{candidate.x, candidate.y});
    static_cast<void>(copy.clear_full_rows());
    return copy;
}

// {
//   責務: [lock_piece: テスト用の盤面へミノを直接固定する]
//   処理: [ActivePieceの相対座標を使い、基準座標 (x, y) へ固定する]
//   引数: [board: 固定先の盤面（変更される） kind: ミノの種類 x: 基準列 y: 基準行 rotation: 回転数]
//   戻り値: [なし]
//   副作用: [boardの占有セルを更新する]
//   エラー: [配置できない位置ならBoard::lockからstd::invalid_argumentが伝播する]
// }
void lock_piece(Board& board, PieceType kind, int x, int y, int rotation) {
    const ActivePiece piece{kind, x, y, rotation};
    board.lock(Tetromino{kind, piece.cells()}, Position{x, y});
}

// {
//   責務: [expect_same_as_best_placement: 先読みの結果が best_placement と同じ候補と評価点であることを確かめる]
//   処理: [両方の有無・候補・評価点を比較する]
//   引数: [expected: best_placementの結果 actual: best_placement_lookaheadの結果]
//   戻り値: [なし]
// }
void expect_same_as_best_placement(const std::optional<ScoredPlacement>& expected,
                                   const std::optional<ScoredPlacement>& actual) {
    assert(expected.has_value() == actual.has_value());
    if (expected.has_value()) {
        assert(expected->placement == actual->placement);
        assert(expected->score == actual->score);
    }
}

// {
//   責務: [main: 先読み探索の純関数としての性質を検証する]
//   処理: [1: depth=1 と next が空の depth=2 が best_placement_reachable と一致することを確認する 2: depth=2 の評価点が、到達可能な根の基礎点と次のミノの到達可能配置の最良値の割引加算に一致することを独立計算で確認する 3: 置けない盤面でnulloptになることを確認する 4: 入力の盤面と不正な深さの扱いを確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    const BoardWeights weights{};
    const double discount = 0.35;

    // 空盤面と、下段に占有セルがある盤面を用意する。
    const Board empty(10, 20, 2);
    Board bumpy(10, 20, 2);
    lock_piece(bumpy, PieceType::O, 0, bumpy.height() - 2, 0);
    lock_piece(bumpy, PieceType::O, 2, bumpy.height() - 2, 0);
    lock_piece(bumpy, PieceType::T, 5, bumpy.height() - 3, 0);

    const std::vector<Board> boards{empty, bumpy};
    const std::vector<PieceType> kinds{PieceType::I, PieceType::O, PieceType::T, PieceType::S,
                                       PieceType::Z, PieceType::J, PieceType::L};
    const std::vector<PieceType> one_next{PieceType::O};
    const std::vector<PieceType> two_next{PieceType::T, PieceType::I};

    // 根の候補は到達可能配置に切り替えたため、期待値は best_placement（ハードドロップ）ではなく
    // best_placement_reachable で求める。出発点は GameState::spawn と同じ ((盤面の幅 - 4) / 2, 0)。
    for (const Board& board : boards) {
        const int spawn_x = (board.width() - 4) / 2;
        const int spawn_y = 0;
        for (const PieceType kind : kinds) {
            const std::optional<ScoredPlacement> base =
                best_placement_reachable(board, kind, spawn_x, spawn_y, weights);

            // depth=1 は次のミノがあっても best_placement_reachable と同じ結果になる。
            expect_same_as_best_placement(base, best_placement_lookahead(board, kind, {}, weights, 1, discount));
            expect_same_as_best_placement(base, best_placement_lookahead(board, kind, two_next, weights, 1, discount));

            // depth=2 で next が空なら先読みせず、depth=1 と同じ結果になる。
            expect_same_as_best_placement(base, best_placement_lookahead(board, kind, {}, weights, 2, discount));

            // 割引率が0なら、次のミノがあっても depth=1 と同じ結果になる。
            expect_same_as_best_placement(base, best_placement_lookahead(board, kind, one_next, weights, 3, 0.0));
        }
    }

    // depth=2 で next があるとき、各候補の評価点は「基礎点 + 割引率 × 次のミノの最良値」になる。
    // 根と次のミノは、どちらもテスト側で enumerate_reachable_placements から得る。
    // 次のミノの出発点は盤面の幅から求める GameState::spawn と同じ位置。
    // 期待値はテスト側で候補ごとに独立に求め、列挙順の先頭で最良を選ぶ。
    for (const Board& board : boards) {
        const int spawn_x = (board.width() - 4) / 2;
        const int spawn_y = 0;
        for (const PieceType kind : kinds) {
            bool has_expected = false;
            ScoredPlacement expected{};
            for (const PlacementCandidate& candidate : enumerate_reachable_placements(board, kind, spawn_x, spawn_y)) {
                const Board after = place_on_copy(board, kind, candidate);
                double future = 0.0;
                bool has_future = false;
                for (const PlacementCandidate& next_candidate :
                     enumerate_reachable_placements(after, PieceType::O, spawn_x, spawn_y)) {
                    const double value = score_board(place_on_copy(after, PieceType::O, next_candidate), weights);
                    if (!has_future || value > future) {
                        future = value;
                        has_future = true;
                    }
                }
                // 次のミノを置けない場合は旧版と同じ -1000000.0 を加点する。
                if (!has_future) {
                    future = -1000000.0;
                }
                const double score = score_board(after, weights) + discount * future;
                if (!has_expected || score > expected.score) {
                    expected = ScoredPlacement{candidate, score};
                    has_expected = true;
                }
            }

            const std::optional<ScoredPlacement> actual =
                best_placement_lookahead(board, kind, one_next, weights, 2, discount);
            assert(actual.has_value() == has_expected);
            if (has_expected) {
                assert(actual->placement == expected.placement);
                assert(std::abs(actual->score - expected.score) < 1e-9);
            }
        }
    }

    // 置けない盤面（全セル占有）では、どの深さでも nullopt になる。
    Board full(10, 20, 2);
    // Oミノのセルは基準座標から (1..2) の列にあるため、基準列は -1, 1, 3, 5, 7 とする。
    for (int y = 0; y < full.height(); y += 2) {
        for (int x = -1; x < full.width() - 2; x += 2) {
            lock_piece(full, PieceType::O, x, y, 0);
        }
    }
    assert(enumerate_hard_drop_placements(full, PieceType::T).empty());
    assert(!best_placement_lookahead(full, PieceType::T, {}, weights, 1, discount).has_value());
    assert(!best_placement_lookahead(full, PieceType::T, two_next, weights, 2, discount).has_value());

    // 入力の盤面は変更されない。
    const std::vector<Position> before = bumpy.occupied_cells();
    static_cast<void>(best_placement_lookahead(bumpy, PieceType::L, two_next, weights, 3, discount));
    assert(bumpy.occupied_cells() == before);

    // depth が0以下なら std::invalid_argument を送出する。
    bool thrown = false;
    try {
        static_cast<void>(best_placement_lookahead(empty, PieceType::T, one_next, weights, 0, discount));
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    assert(thrown);

    return 0;
}
