#include "kadoka/tetris/cpu_monte_carlo.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board_scoring.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/random_stream.hpp"
#include "kadoka/tetris/reachable_placement.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace kadoka::tetris {

namespace {

// 行を消せなかった段の罰点。旧版の _rollout と同じ値を使う。
constexpr double kDeadEndPenalty = -1000000.0;

// {
//   責務: [AppliedPlacement: 配置候補を置いて消去した後の盤面と、その即時点の組を保持する]
//   フィールド: [board: 置いて消去した後の盤面 score: score_boardの評価点に消去行数の加点を足した即時点]
//   処理: [apply_placementの戻り値として、次の段の盤面と評価点を同時に渡す]
// }
struct AppliedPlacement {
    Board board;
    double score{};
};

// {
//   責務: [validate_settings: モンテカルロ探索の設定の範囲を検証する]
//   処理: [1: rolloutsが1から10000の外なら拒否する 2: rollout_widthが1未満なら拒否する 3: max_visible_futureが負なら拒否する 4: discountが有限でなく0から1の外なら拒否する]
//   引数: [settings: 検証する設定]
//   戻り値: [なし。範囲内なら何もしない]
//   副作用: [なし]
//   エラー: [範囲違反なら、違反した項目名を含むstd::invalid_argumentを送出する]
// }
void validate_settings(const MonteCarloSettings& settings) {
    if (settings.rollouts < 1 || settings.rollouts > 10000) {
        throw std::invalid_argument("MonteCarloSettings.rollouts must be in 1..10000");
    }
    if (settings.rollout_width < 1) {
        throw std::invalid_argument("MonteCarloSettings.rollout_width must be 1 or more");
    }
    if (settings.max_visible_future < 0) {
        throw std::invalid_argument("MonteCarloSettings.max_visible_future must be 0 or more");
    }
    if (!std::isfinite(settings.discount) || settings.discount < 0.0 || settings.discount > 1.0) {
        throw std::invalid_argument("MonteCarloSettings.discount must be finite and in 0..1");
    }
}

// {
//   責務: [apply_placement: 配置候補をボードのコピーに固定し、行を消去した後の盤面と即時点を求める]
//   処理: [1: 候補の位置からミノのセルを得る 2: 盤面のコピーにミノを固定する 3: 行を消去し、消去行数を得る 4: score_boardの評価点に消去行数 × cleared_linesを足す]
//   引数: [board: 配置先の盤面（変更しない） kind: ミノの種類 candidate: 配置候補 weights: 盤面評価の重み]
//   戻り値: [消去後の盤面と即時点の組]
//   副作用: [なし。boardは変更せず、コピーで処理する]
//   エラー: [kindが未知の値なら、ActivePiece::cellsからstd::invalid_argumentが伝播する]
// }
AppliedPlacement apply_placement(const Board& board, PieceType kind, const PlacementCandidate& candidate,
                                 const BoardWeights& weights) {
    const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
    const Tetromino tetromino{kind, piece.cells()};

    Board after = board;
    after.lock(tetromino, Position{candidate.x, candidate.y});
    const int cleared = after.clear_full_rows();

    const double score = score_board(after, weights) + static_cast<double>(cleared) * weights.cleared_lines;
    return AppliedPlacement{std::move(after), score};
}

// {
//   責務: [rollout_value: 1回のロールアウトで、先読みの次のミノを段ごとに選んで盤面を進め、割引済みの報酬の合計を求める]
//   処理: [1: 段ごとに、そのミノのハードドロップ候補を列挙して即時点を求める 2: 候補が無ければ罰点を discount^段 で割り引いて加え、打ち切る 3: 即時点の降順に安定ソートし、先頭 min(rollout_width, 件数) 個から derive_bounded_value で1個選ぶ 4: 選んだ報酬に discount^段 を掛けて加え、その盤面を次の段へ渡す]
//   引数: [start: ロールアウトを始める盤面（変更しない） future: 先読みする次のミノの列 weights: 盤面評価の重み settings: 探索の設定（rollout_widthと割引率を使う） item_seed: このロールアウトの項目seed]
//   戻り値: [割引済みの報酬の合計。先読みが0段なら0]
//   副作用: [なし。startは変更せず、段ごとの盤面はコピーで作る]
//   エラー: [future に未知のミノ種別があれば、列挙関数からstd::invalid_argumentが伝播する]
// }
double rollout_value(const Board& start, const std::vector<PieceType>& future, const BoardWeights& weights,
                     const MonteCarloSettings& settings, std::uint64_t item_seed) {
    Board board = start;
    double total = 0.0;
    double factor = 1.0;

    for (std::size_t stage = 0; stage < future.size(); ++stage) {
        const PieceType kind = future[stage];
        const std::vector<PlacementCandidate> candidates = enumerate_hard_drop_placements(board, kind);
        if (candidates.empty()) {
            // 置ける候補が無い段は罰点で打ち切る。
            total += kDeadEndPenalty * factor;
            break;
        }

        std::vector<AppliedPlacement> applied;
        applied.reserve(candidates.size());
        for (const PlacementCandidate& candidate : candidates) {
            applied.push_back(apply_placement(board, kind, candidate, weights));
        }

        // 即時点の降順に並べる。同点は列挙順を保つため安定ソートを使う。
        std::vector<std::size_t> order(applied.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::stable_sort(order.begin(), order.end(), [&applied](std::size_t lhs, std::size_t rhs) {
            return applied[lhs].score > applied[rhs].score;
        });

        // 上位 rollout_width 個から、用途別seedの項目内の段番号で1個選ぶ。
        const std::uint64_t pool = std::min<std::uint64_t>(static_cast<std::uint64_t>(settings.rollout_width),
                                                           static_cast<std::uint64_t>(order.size()));
        const std::uint64_t pick = derive_bounded_value(item_seed, static_cast<std::uint64_t>(stage), pool);
        AppliedPlacement& chosen = applied[order[static_cast<std::size_t>(pick)]];

        total += chosen.score * factor;
        factor *= settings.discount;
        board = std::move(chosen.board);
    }

    return total;
}

}  // namespace

// {
//   責務: [best_placement_monte_carlo: 操作中ミノの配置候補ごとに、即時点と乱択のロールアウトの平均で評価し、最良の配置を選ぶ純関数]
//   処理: [1: settingsを検証する 2: 出発点から到達可能な根の候補を得る 3: 候補ごとに即時点を求め、rollouts回のロールアウトの平均を加えた評価点とする 4: 評価点が厳密に高い候補だけで最良を更新する]
//   引数: [board: 配置先の盤面（変更しない） current: 操作中ミノの種類 next: 先頭から順に並べた次のミノの列 weights: 盤面評価の重み settings: モンテカルロ探索の設定]
//   戻り値: [評価点が最も高い候補と評価点の組。置ける候補が無ければstd::nullopt]
//   副作用: [なし。boardは変更しない。乱数はsettings.seedから導出するため、同じ引数には同じ結果を返す]
//   エラー: [settingsの範囲違反、またはcurrentが未知の値ならstd::invalid_argumentを送出する]
// }
std::optional<ScoredPlacement> best_placement_monte_carlo(const Board& board, PieceType current,
                                                          const std::vector<PieceType>& next,
                                                          const BoardWeights& weights,
                                                          const MonteCarloSettings& settings) {
    validate_settings(settings);

    // 先読みは可視のNEXTの先頭から、上限まで。
    const std::size_t future_count =
        std::min(next.size(), static_cast<std::size_t>(settings.max_visible_future));
    const std::vector<PieceType> future(next.begin(), next.begin() + static_cast<std::ptrdiff_t>(future_count));

    // 出発点は best_placement_lookahead と同じ ((幅 - 4) / 2, 0)。
    const int spawn_x = (board.width() - 4) / 2;
    const std::vector<PlacementCandidate> candidates = enumerate_reachable_placements(board, current, spawn_x, 0);

    std::optional<ScoredPlacement> best;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const PlacementCandidate& candidate = candidates[i];
        const AppliedPlacement root = apply_placement(board, current, candidate, weights);

        // 候補ごとに、項目番号 i × rollouts + r でロールアウトのseedを分ける。
        double rollout_sum = 0.0;
        for (int r = 0; r < settings.rollouts; ++r) {
            const std::uint64_t item_index =
                static_cast<std::uint64_t>(i) * static_cast<std::uint64_t>(settings.rollouts) +
                static_cast<std::uint64_t>(r);
            const std::uint64_t item_seed =
                derive_item_seed(settings.seed, RandomPurpose::Planner, item_index);
            rollout_sum += rollout_value(root.board, future, weights, settings, item_seed);
        }

        const double rollout_mean = rollout_sum / static_cast<double>(settings.rollouts);
        const double score = root.score + settings.discount * rollout_mean;

        // 同点では先に列挙された候補を残すため、厳密に高い場合だけ更新する。
        if (!best.has_value() || score > best->score) {
            best = ScoredPlacement{candidate, score};
        }
    }

    return best;
}

}  // namespace kadoka::tetris
