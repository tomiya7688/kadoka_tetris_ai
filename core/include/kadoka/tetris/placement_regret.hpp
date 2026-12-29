#pragma once

#include <cstddef>
#include <vector>

namespace kadoka::tetris {

// {
//   責務: [CandidateRegret: 候補ごとの順位と最良候補との差を保持する]
//   フィールド: [best_index: 最良候補の添字（同点は列挙順で先のもの） regret: 各候補の最良値との差（0以上） rank: 各候補の順位（1始まり、同点は列挙順）]
//   処理: [candidate_regretの計算結果を不変の値として呼び出し元へ渡す]
//   補足: [rankは列挙順に依存する。regretは評価値そのものを含まず、差だけを持つ]
// }
struct CandidateRegret {
    std::size_t best_index{};
    std::vector<double> regret;
    std::vector<std::size_t> rank;

    friend bool operator==(const CandidateRegret&, const CandidateRegret&) = default;
};

// {
//   責務: [candidate_regret: 候補の評価値から最良候補との差と順位を求める]
//   処理: [1: 評価値の最大値に最初に達した添字を最良とする 2: 各候補の regret を最大値との差として求める 3: 評価値の降順・同点は列挙順で並べ、その位置から1始まりの順位を求める]
//   引数: [scores: 候補ごとの評価値（大きいほど良い）。候補の列挙順に並べる]
//   戻り値: [最良候補の添字、regret、rankを持つCandidateRegret。regretは0以上で最良候補は0]
//   副作用: [入力を変更しない]
//   エラー: [scoresが空の場合、または有限値でない要素を含む場合は std::invalid_argument を送出する]
//   補足: [同点の扱いは設計書どおり列挙順とする。計算量は候補数nに対して O(n log n)]
// }
[[nodiscard]] CandidateRegret candidate_regret(const std::vector<double>& scores);

// {
//   責務: [planner_agreement: 同じ観測を見たplannerの選択がどれだけ一致するかを求める]
//   処理: [1: planner の組 i<j を全て列挙する 2: 選んだ候補が同じ組の数を数える 3: 一致した組数を組の総数 n(n-1)/2 で割る（2/(n(n-1)) を掛けることと同じ）]
//   引数: [choices: planner ごとに選んだ候補の添字。要素数は planner の数 n（2以上）]
//   戻り値: [合意度A(o)。0以上1以下で、全planner一致のとき1]
//   副作用: [入力を変更しない]
//   エラー: [choicesの要素数が2未満の場合は std::invalid_argument を送出する]
//   補足: [A(o) = 2 / (n(n-1)) × Σ_{i<j}[c_i = c_j] として計算する。n=1 の合意度は定義しない]
// }
[[nodiscard]] double planner_agreement(const std::vector<std::size_t>& choices);

} // namespace kadoka::tetris
