#include "kadoka/tetris/attack_planner.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/attack_rules.hpp"
#include "kadoka/tetris/placement_clear.hpp"
#include "kadoka/tetris/placement_search.hpp"

namespace kadoka::tetris {

// {
//   責務: [attack_placements: 操作中ミノの配置候補ごとに、消去行数と攻撃量を求める純関数]
//   処理: [1: enumerate_hard_drop_placements で候補を列挙する 2: 候補ごとに ActivePiece を作り消去行数を求める 3: 消去行数から攻撃量を求め、候補の順序を保って返す]
//   引数: [board: 配置先の盤面。変更しない kind: 操作中ミノの種類]
//   戻り値: [配置候補ごとの {候補, 消去行数, 攻撃量} の一覧。置ける位置がなければ空のベクタ]
//   副作用: [なし。board は変更しない]
//   エラー: [kind が未知の値なら、下位関数から std::invalid_argument が伝播する]
//   補足: [T-Spin・コンボ・B2B・パーフェクトクリアは扱わない。attack_for_clear には t_spin・perfect_clear・back_to_back を false、combo を 0 として渡す]
// }
std::vector<AttackedPlacement> attack_placements(const Board& board, PieceType kind) {
    // 配置候補は enumerate の順序のまま処理する。
    const std::vector<PlacementCandidate> candidates = enumerate_hard_drop_placements(board, kind);

    std::vector<AttackedPlacement> result;
    result.reserve(candidates.size());
    for (const PlacementCandidate& candidate : candidates) {
        // 候補の基準位置と回転から、判定対象のミノを作る。
        const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
        const int lines = lines_cleared_if_placed(board, piece);
        // T-Spin・コンボ・B2B は今回は扱わないため、既定値を渡す。
        const int attack = attack_for_clear(lines, 0, false, false, false);
        result.push_back(AttackedPlacement{candidate, lines, attack});
    }
    return result;
}

}  // namespace kadoka::tetris
