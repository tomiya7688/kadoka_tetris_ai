#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris {

/*
{
  "責務": { "AttackedPlacement": "配置候補1件と、その配置で消える行数および攻撃量を保持する" },
  "フィールド": {
    "placement": "ハードドロップで到達する配置候補（回転数・基準列・基準行）",
    "lines_cleared": "その配置で消える行数（0以上）",
    "attack": "その配置で相手へ送る攻撃量（0以上）"
  },
  "処理": ["enumerate_hard_drop_placements の結果を候補ごとに保持する", "消去行数と攻撃量を候補と対で持つ"],
  "補足": ["攻撃量は attack_for_clear で求め、T-Spin・コンボ・B2B・パーフェクトクリアは扱わない"]
}
*/
struct AttackedPlacement {
    PlacementCandidate placement{};
    int lines_cleared{};
    int attack{};

    friend constexpr bool operator==(const AttackedPlacement&, const AttackedPlacement&) = default;
};

/*
{
  "責務": { "attack_placements": "操作中ミノの各配置候補について、消去行数と攻撃量を求める純関数" },
  "処理": [
    "enumerate_hard_drop_placements で配置候補を列挙する",
    "各候補を ActivePiece{kind, x, y, rotation} として lines_cleared_if_placed に渡し、消去行数を求める",
    "消去行数を attack_for_clear に渡す。T-Spin・コンボ・B2B は扱わず false と 0 を渡す",
    "候補の順序は enumerate_hard_drop_placements の順を保って返す"
  ],
  "引数": {
    "board": "配置先の盤面。変更しない",
    "kind": "操作中ミノの種類"
  },
  "戻り値": { "placements": "配置候補ごとの {候補, 消去行数, 攻撃量} の一覧。置ける位置がなければ空" },
  "副作用": "なし。board は変更しない",
  "エラー": { "std::invalid_argument": "kind が未知の値の場合、下位関数から伝播する" },
  "補足": [
    "T-Spin 判定はせず、t_spin は false を渡す",
    "コンボ数は 0 を渡し、コンボ加算は含めない",
    "B2B は false を渡し、B2B 加算は含めない",
    "パーフェクトクリア加算も行わず、perfect_clear は false を渡す",
    "将来これらを扱う場合は、呼び出し元から状態を受け取る形へ拡張する"
  ]
}
*/
[[nodiscard]] std::vector<AttackedPlacement> attack_placements(const Board& board, PieceType kind);

}  // namespace kadoka::tetris
