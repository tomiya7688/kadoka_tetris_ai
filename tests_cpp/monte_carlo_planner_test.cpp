#include "kadoka/tetris/cpu_monte_carlo.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/placement_clear.hpp"
#include "kadoka/tetris/placement_search.hpp"

#include <cassert>
#include <cmath>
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
//   責務: [main: best_placement_monte_carloの決定性、設定の拒否、候補が空の扱い、既知の盤面での選択を検証する]
//   処理: [1: 同じ seed と入力で同じ結果になることを確認する 2: rollouts が 0 の設定を invalid_argument で拒否することを確認する 3: rollout_width、max_visible_future、discount の範囲違反も拒否することを確認する 4: 置けない盤面では nullopt を返し、盤面を変えないことを確認する 5: 1列だけ空いた盤面で、行を消せる配置を選ぶことを確認する]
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

    return 0;
}
