#include "kadoka/tetris/placement_regret.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace kadoka::tetris {

// {
//   責務: [candidate_regret: 候補の評価値から最良候補との差と順位を求める]
//   処理: [1: 評価値の最大値に最初に達した添字を最良とする 2: 各候補の regret を最大値との差として求める 3: 評価値の降順・同点は列挙順で並べ、その位置から1始まりの順位を求める]
//   引数: [scores: 候補ごとの評価値（大きいほど良い）。候補の列挙順に並べる]
//   戻り値: [最良候補の添字、regret、rankを持つCandidateRegret。regretは0以上で最良候補は0]
//   副作用: [入力を変更しない]
//   エラー: [scoresが空の場合、または有限値でない要素を含む場合は std::invalid_argument を送出する]
//   補足: [同点の扱いは設計書どおり列挙順とする。計算量は候補数nに対して O(n log n)]
// }
CandidateRegret candidate_regret(const std::vector<double>& scores) {
    if (scores.empty()) {
        throw std::invalid_argument("candidate_regret: 候補が空です");
    }
    for (const double score : scores) {
        // NaN や無限大は最大値と差の計算を壊すため、入口で拒否する。
        if (!std::isfinite(score)) {
            throw std::invalid_argument("candidate_regret: 評価値が有限ではありません");
        }
    }

    // 添字の列を列挙順のまま用意する。stable_sort は同点の相対順を保つ。
    std::vector<std::size_t> order(scores.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(),
                     [&scores](std::size_t lhs, std::size_t rhs) { return scores[lhs] > scores[rhs]; });

    CandidateRegret result;
    // 降順に並んだ先頭が最良候補。同点なら列挙順で先の添字になる。
    result.best_index = order.front();
    const double best_score = scores[result.best_index];

    result.regret.reserve(scores.size());
    for (const double score : scores) {
        result.regret.push_back(best_score - score);
    }

    // 並べ替えの位置を1始まりの順位として各候補へ戻す。
    result.rank.assign(scores.size(), std::size_t{0});
    for (std::size_t position = 0; position < order.size(); ++position) {
        result.rank[order[position]] = position + 1;
    }

    return result;
}

// {
//   責務: [planner_agreement: 同じ観測を見たplannerの選択がどれだけ一致するかを求める]
//   処理: [1: planner の組 i<j を全て列挙する 2: 選んだ候補が同じ組の数を数える 3: 一致した組数を組の総数 n(n-1)/2 で割る（2/(n(n-1)) を掛けることと同じ）]
//   引数: [choices: planner ごとに選んだ候補の添字。要素数は planner の数 n（2以上）]
//   戻り値: [合意度A(o)。0以上1以下で、全planner一致のとき1]
//   副作用: [入力を変更しない]
//   エラー: [choicesの要素数が2未満の場合は std::invalid_argument を送出する]
//   補足: [A(o) = 2 / (n(n-1)) × Σ_{i<j}[c_i = c_j] として計算する。n=1 の合意度は定義しない]
// }
double planner_agreement(const std::vector<std::size_t>& choices) {
    const std::size_t planner_count = choices.size();
    if (planner_count < 2) {
        throw std::invalid_argument("planner_agreement: planner は2つ以上必要です");
    }

    // 選択が一致した組の数。
    std::size_t matched_pairs = 0;
    for (std::size_t i = 0; i < planner_count; ++i) {
        for (std::size_t j = i + 1; j < planner_count; ++j) {
            if (choices[i] == choices[j]) {
                ++matched_pairs;
            }
        }
    }

    // 組の総数 n(n-1)/2 で割ると、2/(n(n-1)) を掛けたのと同じ合意度 A(o) になる。
    const double n = static_cast<double>(planner_count);
    const double total_pairs = n * (n - 1.0) / 2.0;
    return static_cast<double>(matched_pairs) / total_pairs;
}

} // namespace kadoka::tetris
