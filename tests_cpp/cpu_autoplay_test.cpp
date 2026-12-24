#include "view/cpu_autoplay.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cassert>
#include <vector>

using namespace kadoka::tetris;
using runtime::SemanticAction;

namespace {

/*
{
  "責務": { "make_next": "テスト用のネクストのミノ列（T、I、O の順）を作る" },
  "処理": ["固定の3件を並べたベクタを返す"],
  "戻り値": { "next": "ネクストのミノ列" },
  "副作用": { "なし": "外部状態を変更しない" },
  "補足": ["入力を決まった値にして、テストの結果が毎回同じになるようにする"]
}
*/
std::vector<PieceType> make_next() {
    return {PieceType::T, PieceType::I, PieceType::O};
}

} // namespace

int main() {
    // 空の盤面で、操作列が1つ以上返り、最後が HardDrop になる
    {
        const Board board{};
        const ActivePiece active{PieceType::T, 3, 0, 0};
        const std::vector<SemanticAction> actions = view::cpu_autoplay_actions(board, active, make_next());
        assert(!actions.empty());
        assert(actions.back() == SemanticAction::HardDrop);
    }

    // 同じ入力には同じ操作列を返す（決定的であること）
    {
        const Board board{};
        const ActivePiece active{PieceType::L, 3, 0, 0};
        const std::vector<PieceType> next = make_next();
        const std::vector<SemanticAction> first = view::cpu_autoplay_actions(board, active, next);
        const std::vector<SemanticAction> second = view::cpu_autoplay_actions(board, active, next);
        assert(first == second);
    }

    // 強さを Easy にしても、空の盤面では操作列が1つ以上返る
    {
        const Board board{};
        const ActivePiece active{PieceType::S, 3, 0, 0};
        const std::vector<SemanticAction> actions =
            view::cpu_autoplay_actions(board, active, make_next(), CpuStrength::Easy);
        assert(!actions.empty());
        assert(actions.back() == SemanticAction::HardDrop);
    }

    return 0;
}
