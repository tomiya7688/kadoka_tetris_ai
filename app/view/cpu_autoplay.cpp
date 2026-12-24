#include "cpu_autoplay.hpp"

#include "kadoka/tetris/cpu_controller.hpp"
#include "kadoka/tetris/placement_actions.hpp"
#include "kadoka/tetris/versus_mode.hpp"

namespace kadoka::tetris::view {

namespace {

/*
{
  "責務": { "max_stack_height": "盤面の占有セルのうち最も高い位置を、盤面の底からの行数として返す" },
  "処理": [
    "隠し行を含む全行を上から順に走査する",
    "占有セルを含む最初の行を見つけたら、その行の底からの高さ（総行数 - 行番号）を返す",
    "占有セルが無ければ 0 を返す"
  ],
  "引数": { "board": "調べる盤面。変更しない" },
  "戻り値": { "height": "最も高い占有行の高さ（行数）。空の盤面なら 0" },
  "副作用": { "なし": "盤面を変更しない" },
  "エラー": { "なし": "Board::occupied の範囲外アクセスは起きない（走査は盤面の範囲内）" },
  "補足": ["攻守の切替判定の入力（VersusModeInput::own_height）に使う"]
}
*/
int max_stack_height(const Board& board) {
    // 上の行から見て、最初に占有セルがある行が最も高い
    for (int y = 0; y < board.height(); ++y) {
        for (int x = 0; x < board.width(); ++x) {
            if (board.occupied(x, y)) {
                return board.height() - y;
            }
        }
    }
    return 0;
}

} // namespace

/*
{
  "責務": { "cpu_autoplay_actions": "盤面と操作中のミノから、CPU が次に行う操作列（意味操作の列）を純関数として返す。SDL に依存しない" },
  "処理": [
    "盤面の最大列高を求め、単独対戦の攻守状況（相手と妨害は 0）を作る",
    "decide_cpu で強さに応じた最良の配置を選ぶ",
    "配置が無ければ空の列を返す",
    "配置があれば、操作中のミノから目標配置までの操作列を placement_to_actions で返す"
  ],
  "引数": {
    "board": "配置先の盤面。変更しない",
    "active": "操作中のミノ（種類と現在位置）。操作列の出発点になる",
    "next": "ネクストのミノ列。先頭から順に先読みに使う",
    "strength": "CPU の強さ。既定は Normal"
  },
  "戻り値": { "actions": "回転・左右移動・HardDrop の順に並ぶ操作列。置ける配置が無ければ空" },
  "副作用": { "なし": "入力を変更せず、外部状態も変更しない。同じ入力には同じ結果を返す" },
  "エラー": {
    "伝播": "decide_cpu または placement_to_actions から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "操作列の最後は必ず HardDrop になる",
    "保有（Hold）は使わないため、操作列に Hold は含まれない（decide_cpu は保有を見ない）"
  ]
}
*/
std::vector<runtime::SemanticAction> cpu_autoplay_actions(const Board& board, const ActivePiece& active,
                                                          const std::vector<PieceType>& next, CpuStrength strength) {
    // 単独対戦として、相手の盤面と妨害は 0 とする
    VersusModeInput situation{};
    situation.own_height = max_stack_height(board);

    // 基礎の重みは既定値を使う。保有は見ないので HoldContext は既定（保有なし）のまま
    const CpuDecision decision = decide_cpu(board, active.kind, next, BoardWeights{}, strength, situation);

    // 置ける配置が無ければ、何も操作しない
    if (!decision.placement.has_value()) {
        return {};
    }

    // 操作中のミノの現在位置から、決めた配置までの操作列を返す
    return placement_to_actions(active, decision.placement->placement);
}

} // namespace kadoka::tetris::view
