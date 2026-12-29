/* {
  "責務": "旧Python の _rotate_state（dx の順 0,-1,1,-2,2）と C++ GameState::rotate のキック結果が一致することを、7種・4回転・両方向・全x位置で検証する",
  "処理": [
    "1: 各ミノについて、生成条件を満たすseedでGameStateを作り、spawn 位置を確認する",
    "2: 目的の回転数まで rotate(+1) で回し、目的の x まで move で移動する。移動できなければ UNREACH とする",
    "3: rotate(direction) の成否と x の差 dx を求め、期待表（旧Python の値）と比較する",
    "4: 食い違いを1件ずつ表示し、1件でもあれば終了コード1を返す"
  ],
  "補足": [
    "期待表は scratchpad の gen_table.py で旧Python の _rotate_state を空盤面で実行して得た値。Python は変更しない",
    "空盤面ではキックの候補のうち +1 や +2 が選ばれる状態は現れない。-1 と +1 が同時に有効になる状況の順序は、この表では検証しない",
    "dx=99 は回転失敗、dx=98 は移動で到達できない x を表す"
  ]
} */

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/game_state.hpp"

#include <array>
#include <cstdint>
#include <cstdio>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [期待表の1行。ミノ・開始回転・方向と、x=0..9 ごとの期待 dx を保持する]
//   フィールド: [kind: ミノの種類 from_rotation: 移動前の回転数 direction: rotate の方向 expected_dx: x ごとの期待 dx（99は回転失敗、98は到達不可）]
// }
struct KickExpectation {
    PieceType kind;
    int from_rotation;
    int direction;
    std::array<int, 10> expected_dx;
};

constexpr int kRotateFailed = 99;
constexpr int kUnreachable = 98;

// 旧Python（_rotate_state）の出力を転記した期待表。順序は ミノ・回転・方向・x。
const std::array<KickExpectation, 56> kExpectations{{
    {PieceType::I, 0, 1, {0, 0, 0, 0, 0, 0, 0, 98, 98, 98}}, {PieceType::I, 0, -1, {0, 0, 0, 0, 0, 0, 0, 98, 98, 98}},
    {PieceType::I, 1, 1, {0, 0, 0, 0, 0, 0, 0, -1, -2, 99}}, {PieceType::I, 1, -1, {0, 0, 0, 0, 0, 0, 0, -1, -2, 99}},
    {PieceType::I, 2, 1, {0, 0, 0, 0, 0, 0, 0, 98, 98, 98}}, {PieceType::I, 2, -1, {0, 0, 0, 0, 0, 0, 0, 98, 98, 98}},
    {PieceType::I, 3, 1, {0, 0, 0, 0, 0, 0, 0, -1, -2, 99}}, {PieceType::I, 3, -1, {0, 0, 0, 0, 0, 0, 0, -1, -2, 99}},
    {PieceType::O, 0, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::O, 0, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::O, 1, 1, {0, 0, 0, 0, 0, 0, 0, 0, 0, 98}},   {PieceType::O, 1, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::O, 2, 1, {0, 0, 0, 0, 0, 0, 0, 0, 0, 98}},   {PieceType::O, 2, -1, {0, 0, 0, 0, 0, 0, 0, 0, 0, 98}},
    {PieceType::O, 3, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::O, 3, -1, {0, 0, 0, 0, 0, 0, 0, 0, 0, 98}},
    {PieceType::T, 0, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::T, 0, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::T, 1, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::T, 1, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::T, 2, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::T, 2, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::T, 3, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::T, 3, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::S, 0, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::S, 0, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::S, 1, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::S, 1, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::S, 2, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::S, 2, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::S, 3, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::S, 3, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::Z, 0, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::Z, 0, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::Z, 1, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::Z, 1, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::Z, 2, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::Z, 2, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::Z, 3, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::Z, 3, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::J, 0, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::J, 0, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::J, 1, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::J, 1, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::J, 2, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::J, 2, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::J, 3, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::J, 3, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::L, 0, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::L, 0, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::L, 1, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::L, 1, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
    {PieceType::L, 2, 1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},  {PieceType::L, 2, -1, {0, 0, 0, 0, 0, 0, 0, 0, 98, 98}},
    {PieceType::L, 3, 1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},  {PieceType::L, 3, -1, {0, 0, 0, 0, 0, 0, 0, 0, -1, 98}},
}};

// {
//   責務: [ミノ種類を生成するseedを探す]
//   処理: [1: seed を 0 から順に試す 2: 最初の操作中ミノが目的の種類になる seed を返す]
//   引数: [kind: 目的のミノ種類]
//   戻り値: [見つかった seed。見つからなければ 0 を返す]
//   補足: [7-bag の先頭ミノは seed で決まるため、探索範囲内で必ず見つかることを検査側で確認する]
// }
std::uint64_t seed_for_kind(PieceType kind) {
    for (std::uint64_t seed = 0; seed < 1000; ++seed) {
        GameState game(seed);
        if (game.active().kind == kind) {
            return seed;
        }
    }
    return 0;
}

// {
//   責務: [1件の期待表行について、GameState の rotate 結果を求めて期待 dx と比較する]
//   処理: [1: 種類に合う seed で GameState を作る 2: rotate(+1) を from_rotation 回行う 3: x まで move で移動する 4: rotate(direction) の結果を dx に変換する]
//   引数: [expectation: 比較する期待表の行 x: 移動先の列]
//   戻り値: [期待 dx と一致すれば true]
//   エラー: [到達できない場合は unreachable として表示し、期待値と一致するかだけを判定する]
//   補足: [食い違いは標準出力へ、ミノ・回転・方向・x・C++ の値・Python の値を書く]
// }
bool check_case(const KickExpectation& expectation, int x) {
    const std::uint64_t seed = seed_for_kind(expectation.kind);
    GameState game(seed);
    bool reached = game.active().kind == expectation.kind;
    for (int i = 0; reached && i < expectation.from_rotation; ++i) {
        reached = game.rotate(1) && game.active().x == (10 - 4) / 2;
    }
    while (reached && game.active().x < x) {
        reached = game.move(1);
    }
    while (reached && game.active().x > x) {
        reached = game.move(-1);
    }

    int actual = kUnreachable;
    if (reached) {
        const int before_x = game.active().x;
        const bool ok = game.rotate(expectation.direction);
        actual = ok ? game.active().x - before_x : kRotateFailed;
    }

    const int expected = expectation.expected_dx[static_cast<std::size_t>(x)];
    if (actual != expected) {
        std::printf("mismatch: kind=%d from_rotation=%d direction=%d x=%d cpp_dx=%d python_dx=%d\n",
                    static_cast<int>(expectation.kind), expectation.from_rotation, expectation.direction, x, actual,
                    expected);
        return false;
    }
    return true;
}

} // namespace

int main() {
    int failures = 0;
    for (const KickExpectation& expectation : kExpectations) {
        for (int x = 0; x < 10; ++x) {
            if (!check_case(expectation, x)) {
                ++failures;
            }
        }
    }
    if (failures != 0) {
        std::printf("rotation kick parity: %d mismatch(es)\n", failures);
        return 1;
    }
    std::printf("rotation kick parity: all cases match\n");
    return 0;
}
