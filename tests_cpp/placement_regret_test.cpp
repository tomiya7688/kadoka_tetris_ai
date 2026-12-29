#include "kadoka/tetris/placement_regret.hpp"

#include <cassert>
#include <cmath>
#include <stdexcept>
#include <vector>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [near: 2つの浮動小数が許容誤差内で等しいかを判定する]
//   処理: [1: 差の絶対値を求める 2: 許容誤差以下かを返す]
//   引数: [lhs: 比較する値 rhs: 比較する値 tolerance: 許容誤差]
//   戻り値: [差の絶対値が許容誤差以下なら true]
//   副作用: [なし]
//   エラー: [例外を送出しない]
//   補足: [regret と合意度は小数の計算になるため、完全一致ではなく許容誤差で比べる]
// }
bool near(double lhs, double rhs, double tolerance = 1e-12) {
    return std::fabs(lhs - rhs) <= tolerance;
}

} // namespace

int main() {
    // 一意な最大値を持つ候補が最良になり、regret は最大値との差になる。
    {
        const std::vector<double> scores{3.0, 7.5, 5.0};
        const CandidateRegret result = candidate_regret(scores);
        assert(result.best_index == 1);
        assert(result.regret.size() == 3);
        assert(near(result.regret[0], 4.5));
        assert(near(result.regret[1], 0.0));
        assert(near(result.regret[2], 2.5));
        assert((result.rank == std::vector<std::size_t>{3, 1, 2}));
    }

    // 同点は列挙順で先の候補が最良になり、順位も列挙順で決まる。
    {
        const std::vector<double> scores{2.0, 5.0, 5.0, 1.0};
        const CandidateRegret result = candidate_regret(scores);
        assert(result.best_index == 1);
        assert(near(result.regret[1], 0.0));
        assert(near(result.regret[2], 0.0));
        assert(near(result.regret[0], 3.0));
        assert(near(result.regret[3], 4.0));
        assert((result.rank == std::vector<std::size_t>{3, 1, 2, 4}));
    }

    // 全候補が同点なら、先頭が最良で順位は列挙順の1, 2, 3になる。
    {
        const std::vector<double> scores{4.0, 4.0, 4.0};
        const CandidateRegret result = candidate_regret(scores);
        assert(result.best_index == 0);
        assert((result.regret == std::vector<double>{0.0, 0.0, 0.0}));
        assert((result.rank == std::vector<std::size_t>{1, 2, 3}));
    }

    // 候補が1つだけなら、その候補が最良で regret は0になる。
    {
        const CandidateRegret result = candidate_regret({-2.5});
        assert(result.best_index == 0);
        assert((result.regret == std::vector<double>{0.0}));
        assert((result.rank == std::vector<std::size_t>{1}));
    }

    // 負の評価値を含んでも、regret は常に0以上になる。
    {
        const CandidateRegret result = candidate_regret({-10.0, -1.0, -3.0});
        assert(result.best_index == 1);
        for (const double value : result.regret) {
            assert(value >= 0.0);
        }
        assert(near(result.regret[0], 9.0));
        assert(near(result.regret[2], 2.0));
    }

    // 空の候補は std::invalid_argument になる。
    {
        bool thrown = false;
        try {
            static_cast<void>(candidate_regret({}));
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        assert(thrown);
    }

    // NaN を含む評価値は std::invalid_argument になる。
    {
        bool thrown = false;
        try {
            static_cast<void>(candidate_regret({1.0, std::nan("")}));
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        assert(thrown);
    }

    // 全planner一致の合意度は1になる。
    {
        assert(near(planner_agreement({2, 2, 2}), 1.0));
    }

    // 全planner不一致の合意度は0になる。
    {
        assert(near(planner_agreement({0, 1, 2}), 0.0));
    }

    // n=3 で一致する組が1組の場合は 1/3、n=4 で一致する組が3組の場合は 3/6 になる。
    {
        assert(near(planner_agreement({4, 4, 1}), 1.0 / 3.0));
        assert(near(planner_agreement({4, 1, 4}), 1.0 / 3.0));
        assert(near(planner_agreement({4, 4, 4, 1}), 0.5));
    }

    // n=2 は一致なら1、不一致なら0になる。
    {
        assert(near(planner_agreement({5, 5}), 1.0));
        assert(near(planner_agreement({5, 6}), 0.0));
    }

    // planner が1つ以下の合意度は std::invalid_argument になる。
    {
        bool thrown_empty = false;
        try {
            static_cast<void>(planner_agreement({}));
        } catch (const std::invalid_argument&) {
            thrown_empty = true;
        }
        assert(thrown_empty);

        bool thrown_single = false;
        try {
            static_cast<void>(planner_agreement({3}));
        } catch (const std::invalid_argument&) {
            thrown_single = true;
        }
        assert(thrown_single);
    }

    return 0;
}
