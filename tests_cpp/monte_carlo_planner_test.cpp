#include "kadoka/tetris/cpu_monte_carlo.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/placement_clear.hpp"
#include "kadoka/tetris/placement_search.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board_scoring.hpp"
#include "kadoka/tetris/reachable_placement.hpp"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [expect_invalid: 関数が std::invalid_argument を送出し、メッセージに項目名を含むことを確かめる]
//   処理: [1: 関数を呼ぶ 2: invalid_argumentを捕まえたらメッセージに項目名が含まれるか調べる 3: 例外が出なければ失敗させる]
//   引数: [expected_word: メッセージに含まれるべき項目名 action: 例外を送出するはずの処理]
//   戻り値: [なし。条件が成立しなければassertで止まる]
// }
template <typename Action>
void expect_invalid(const std::string& expected_word, Action action) {
    bool thrown = false;
    try {
        action();
    } catch (const std::invalid_argument& error) {
        thrown = true;
        assert(std::string(error.what()).find(expected_word) != std::string::npos);
    }
    assert(thrown);
}

// {
//   責務: [root_scores_after_placement: 出発点から到達可能な根の候補ごとに、消去後の即時点（score_board と消去行数の加点）を求める]
//   処理: [1: 出発点から enumerate_reachable_placements で候補を得る 2: 候補ごとに盤面のコピーへミノを固定し、行を消去する 3: score_board に消去行数 × cleared_lines を足した点を候補の順に並べる]
//   引数: [board: 配置先の盤面（変更しない） current: 操作中ミノの種類 weights: 盤面評価の重み]
//   戻り値: [候補の列挙順に並んだ即時点の一覧]
//   副作用: [なし。boardは変更しない]
//   エラー: [currentが未知の値なら、列挙関数からstd::invalid_argumentが伝播する]
//   補足: [テストの検査用で、cpu_monte_carlo.cpp の内部の apply_placement と同じ計算を再現する]
// }
std::vector<double> root_scores_after_placement(const Board& board, PieceType current, const BoardWeights& weights) {
    const int spawn_x = (board.width() - 4) / 2;
    const std::vector<PlacementCandidate> candidates = enumerate_reachable_placements(board, current, spawn_x, 0);

    std::vector<double> scores;
    scores.reserve(candidates.size());
    for (const PlacementCandidate& candidate : candidates) {
        const ActivePiece piece{current, candidate.x, candidate.y, candidate.rotation};
        Board after = board;
        after.lock(Tetromino{current, piece.cells()}, Position{candidate.x, candidate.y});
        const int cleared = after.clear_full_rows();
        scores.push_back(score_board(after, weights) + static_cast<double>(cleared) * weights.cleared_lines);
    }
    return scores;
}

// {
//   責務: [main: best_placement_monte_carloの決定性、設定の拒否、候補が空の扱い、既知の盤面での選択を検証する]
//   処理: [1: 同じ seed と入力で同じ結果になることを確認する 2: rollouts が 0 の設定を invalid_argument で拒否することを確認する 3: rollout_width、max_visible_future、discount の範囲違反も拒否することを確認する 4: 置けない盤面では nullopt を返し、盤面を変えないことを確認する 5: 1列だけ空いた盤面で、行を消せる配置を選ぶことを確認する 6: 同点の候補がある盤面で、先読みなしの結果が決定的で列挙順の先頭を残すことを固定する 7: 同点の候補がある盤面で、先読みありの結果が決定的であることを固定する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    const BoardWeights weights{};

    // 1. 決定性: 同じ seed と入力で、同じ配置と同じ評価点を返すこと。
    {
        Board stacked(10, 20, 2);
        static_cast<void>(stacked.add_garbage({4, 4}));
        const std::vector<PieceType> next{PieceType::O, PieceType::I, PieceType::S};
        MonteCarloSettings settings{};
        settings.seed = 12345;

        const std::optional<ScoredPlacement> first =
            best_placement_monte_carlo(stacked, PieceType::T, next, weights, settings);
        const std::optional<ScoredPlacement> second =
            best_placement_monte_carlo(stacked, PieceType::T, next, weights, settings);
        assert(first.has_value());
        assert(second.has_value());
        assert(first->placement == second->placement);
        assert(first->score == second->score);
    }

    // 2. rollouts が 0 のときは invalid_argument。メッセージに rollouts を含むこと。
    {
        const Board board(10, 20, 2);
        MonteCarloSettings settings{};
        settings.rollouts = 0;
        expect_invalid("rollouts", [&] {
            static_cast<void>(best_placement_monte_carlo(board, PieceType::T, {}, weights, settings));
        });
    }

    // 3. 他の設定の範囲違反も拒否すること（幅0、先読みの負値、割引率の範囲外と非有限値）。
    {
        const Board board(10, 20, 2);

        MonteCarloSettings width_zero{};
        width_zero.rollout_width = 0;
        expect_invalid("rollout_width", [&] {
            static_cast<void>(best_placement_monte_carlo(board, PieceType::T, {}, weights, width_zero));
        });

        MonteCarloSettings future_negative{};
        future_negative.max_visible_future = -1;
        expect_invalid("max_visible_future", [&] {
            static_cast<void>(best_placement_monte_carlo(board, PieceType::T, {}, weights, future_negative));
        });

        MonteCarloSettings discount_over{};
        discount_over.discount = 1.5;
        expect_invalid("discount", [&] {
            static_cast<void>(best_placement_monte_carlo(board, PieceType::T, {}, weights, discount_over));
        });

        MonteCarloSettings discount_nan{};
        discount_nan.discount = std::numeric_limits<double>::quiet_NaN();
        expect_invalid("discount", [&] {
            static_cast<void>(best_placement_monte_carlo(board, PieceType::T, {}, weights, discount_nan));
        });
    }

    // 4. 候補が空の盤面: 幅2・表示2・隠し行0の全面を埋めると、どのミノも出発点に置けず nullopt。
    //    盤面は変わらないこと。
    {
        Board full(2, 2, 0);
        full.lock(Tetromino{PieceType::O, {Offset{0, 0}, Offset{1, 0}, Offset{0, 1}, Offset{1, 1}}}, Position{0, 0});
        const std::vector<Position> before = full.occupied_cells();

        const MonteCarloSettings settings{};
        const std::optional<ScoredPlacement> none =
            best_placement_monte_carlo(full, PieceType::O, {PieceType::I}, weights, settings);
        assert(!none.has_value());
        assert(full.occupied_cells() == before);
    }

    // 5. 既知の盤面: 幅4・表示4・隠し行0。底の行は x=3 だけ空いている。
    //    縦のIミノを x=3 に立てると底の行が消えるため、それが選ばれること。
    //    次のミノは無し（先読みの加点を含めない）。
    {
        Board board(4, 4, 0);
        // 底の行（y=3）の x=0 から x=2 を占有し、x=3 だけを空ける。
        // 占有セルは (0,2)、(0,3)、(1,3)、(2,3) の4つ。
        board.lock(Tetromino{PieceType::J, {Offset{0, 0}, Offset{0, 1}, Offset{1, 1}, Offset{2, 1}}}, Position{0, 2});
        assert(board.occupied(0, 3) && board.occupied(1, 3) && board.occupied(2, 3));
        assert(!board.occupied(3, 3));

        const MonteCarloSettings settings{};
        const std::optional<ScoredPlacement> chosen =
            best_placement_monte_carlo(board, PieceType::I, {}, weights, settings);
        assert(chosen.has_value());
        const ActivePiece piece{PieceType::I, chosen->placement.x, chosen->placement.y, chosen->placement.rotation};
        assert(lines_cleared_if_placed(board, piece) >= 1);
    }

    // 6. 同点の候補（先読みなし）: 幅10・表示20・隠し行2の空盤面に O を置く。
    //    左右対称の位置は消去後の評価点が一致するため、同点の候補が2つ以上ある。
    //    先読みが無いので評価点は即時点だけで決まり、同点は列挙順の先頭を残す。
    //    旧版と不一致の既知点: 重複排除（最終セル集合ごとに代表を1つ残す）と列挙順（(rotation, x, y) の昇順）は、旧版と一致するか未確認。
    //    この期待値は現在の実装の結果をそのまま固定したもの。
    {
        const Board board(10, 20, 2);
        const std::vector<double> root = root_scores_after_placement(board, PieceType::O, weights);
        assert(root.size() == 9);
        std::size_t tied = 0;
        for (const double score : root) {
            if (score == root.front()) {
                ++tied;
            }
        }
        assert(tied >= 2);

        const MonteCarloSettings settings{};
        const std::optional<ScoredPlacement> first =
            best_placement_monte_carlo(board, PieceType::O, {}, weights, settings);
        const std::optional<ScoredPlacement> second =
            best_placement_monte_carlo(board, PieceType::O, {}, weights, settings);
        assert(first.has_value());
        assert(second.has_value());
        assert(first->placement == second->placement);
        assert(first->score == second->score);

        // 旧版と不一致の既知点を含む現在の結果: 同点の先頭 (rotation 0, x -1, y 20) を残す。
        assert(first->placement.rotation == 0);
        assert(first->placement.x == -1);
        assert(first->placement.y == 20);
        assert(std::abs(first->score - (-2.8)) < 1e-9);
    }

    // 7. 同点の候補（先読みあり）: 6と同じ盤面で、次のミノを3個見せる。
    //    同点の根の候補は、ロールアウトの乱数で順位が分かれても、同じ seed なら同じ結果になること。
    //    旧版と不一致の既知点: 同点の順序の一致は未確認。この期待値は現在の実装の結果をそのまま固定したもの。
    {
        const Board board(10, 20, 2);
        const std::vector<PieceType> next{PieceType::I, PieceType::T, PieceType::S};
        MonteCarloSettings settings{};
        settings.seed = 777;

        const std::optional<ScoredPlacement> first =
            best_placement_monte_carlo(board, PieceType::O, next, weights, settings);
        const std::optional<ScoredPlacement> second =
            best_placement_monte_carlo(board, PieceType::O, next, weights, settings);
        assert(first.has_value());
        assert(second.has_value());
        assert(first->placement == second->placement);
        assert(first->score == second->score);

        // 旧版と不一致の既知点を含む現在の結果: 右端寄りの (rotation 0, x 7, y 20) が選ばれる。
        assert(first->placement.rotation == 0);
        assert(first->placement.x == 7);
        assert(first->placement.y == 20);
        assert(std::abs(first->score - (-7.3875)) < 1e-9);
    }

    return 0;
}
