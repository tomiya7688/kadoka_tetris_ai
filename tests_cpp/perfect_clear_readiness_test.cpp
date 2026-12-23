#include "kadoka/tetris/perfect_clear_readiness.hpp"

#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [check: 条件が偽なら失敗を表示して失敗数を増やす]
//   処理: [条件が偽なら名前付きで標準エラーへ出力し、failures を1増やす]
//   引数: {
//     "condition": "検証する条件",
//     "name": "失敗時に表示する検証名",
//     "failures": "失敗数の累計への参照"
//   }
//   戻り値: [なし]
//   副作用: [失敗時に標準エラーへ出力し、failures を書き換える]
//   エラー: [なし]
//   補足: [NDEBUG の影響を受けないよう assert を使わない]
// }
void check(bool condition, const char* name, int& failures) {
    if (!condition) {
        std::fprintf(stderr, "FAILED: %s\n", name);
        ++failures;
    }
}

// {
//   責務: [full_rows: 幅と高さの盤面で、下端から行を埋めた固定セルを作る]
//   処理: [y が height - rows から height - 1 までの各行で、列を指定された範囲だけ埋める]
//   引数: {
//     "width": "盤面の列数",
//     "height": "盤面の表示行数",
//     "rows": "埋める下端の行数",
//     "hole_columns": "各行で埋めない列"
//   }
//   戻り値: [作成した固定セルの一覧]
//   副作用: [なし]
//   エラー: [なし]
//   補足: [テスト専用の盤面作成]
// }
std::vector<Position> bottom_rows(int width, int height, int rows, const std::vector<int>& hole_columns) {
    std::vector<Position> cells;
    for (int y = height - rows; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            bool hole = false;
            for (const int column : hole_columns) {
                hole = hole || column == x;
            }
            if (!hole) {
                cells.push_back({x, y});
            }
        }
    }
    return cells;
}

// {
//   責務: [main: パーフェクトクリア準備度の点数と探索範囲の境界を検証する]
//   処理: [1: 旧版テストと同じ盤面の点数を確認する 2: 空盤面と満杯近い盤面を確認する 3: 仮想ミノ数の上限の境界を確認する 4: 対象行数の上限の境界を確認する 5: 重複座標と不正引数を確認する]
//   引数: [なし]
//   戻り値: [全検証が成立すれば0、失敗があれば1]
//   副作用: [失敗時に標準エラーへ出力する]
//   エラー: [なし。想定外の例外は捕まえず失敗として扱う]
//   補足: [旧版 test_perfect_clear_readiness_detects_bounded_geometric_completions の期待値を写した]
// }
int main() {
    int failures = 0;

    // 旧版テストの写し。10列20行の盤面で、下の2行を埋める。
    const auto one_piece = bottom_rows(10, 20, 2, {4, 5});
    const auto two_pieces = bottom_rows(10, 20, 2, {2, 3, 6, 7});
    std::vector<Position> impossible_one_piece;
    for (const Position& cell : bottom_rows(10, 20, 2, {})) {
        const bool keep = (cell.x == 0 && cell.y == 18) || (cell.x == 2 && cell.y == 18) ||
                          (cell.x == 4 && cell.y == 19) || (cell.x == 6 && cell.y == 19);
        if (!keep) {
            impossible_one_piece.push_back(cell);
        }
    }
    check(perfect_clear_readiness_score(one_piece, 10, 20) == 3, "one piece gives max score 3", failures);
    check(perfect_clear_readiness_score(two_pieces, 10, 20) == 2, "two pieces give score 2", failures);
    check(perfect_clear_readiness_score(impossible_one_piece, 10, 20) == 0, "impossible board gives 0", failures);

    // 空の盤面は旧版と同じく0を返す。
    check(perfect_clear_readiness_score({}, 10, 20) == 0, "empty board gives 0", failures);

    // 満杯近い盤面は、どの仮想ミノ数でも対象行数に合わない。
    std::vector<Position> nearly_full;
    for (int y = 0; y < 20; ++y) {
        for (int x = 0; x < 10; ++x) {
            if (!(x == 0 && y == 19)) {
                nearly_full.push_back({x, y});
            }
        }
    }
    check(perfect_clear_readiness_score(nearly_full, 10, 20) == 0, "nearly full board gives 0", failures);

    // 仮想ミノ数の上限の境界。two_pieces は2個必要なので、上限1では0、上限2では1になる。
    check(perfect_clear_readiness_score(one_piece, 10, 20, 1) == 1, "one piece with limit 1 gives 1", failures);
    check(perfect_clear_readiness_score(two_pieces, 10, 20, 1) == 0, "two pieces with limit 1 gives 0", failures);
    check(perfect_clear_readiness_score(two_pieces, 10, 20, 2) == 1, "two pieces with limit 2 gives 1", failures);

    // 対象行数の上限の境界。one_piece は2行が対象なので、上限1では0、上限2では3になる。
    check(perfect_clear_readiness_score(one_piece, 10, 20, 3, 1) == 0, "target rows limit 1 gives 0", failures);
    check(perfect_clear_readiness_score(one_piece, 10, 20, 3, 2) == 3, "target rows limit 2 gives 3", failures);

    // 重複する座標は一つとして扱う。
    std::vector<Position> duplicated = one_piece;
    duplicated.insert(duplicated.end(), one_piece.begin(), one_piece.end());
    check(perfect_clear_readiness_score(duplicated, 10, 20) == 3, "duplicated cells are ignored", failures);

    // 不正な探索範囲は例外で拒否する。
    bool threw_pieces = false;
    try {
        (void)perfect_clear_readiness_score(one_piece, 10, 20, 0);
    } catch (const std::invalid_argument&) {
        threw_pieces = true;
    }
    check(threw_pieces, "zero max_completion_pieces throws", failures);

    bool threw_rows = false;
    try {
        (void)perfect_clear_readiness_score(one_piece, 10, 20, 3, 0);
    } catch (const std::invalid_argument&) {
        threw_rows = true;
    }
    check(threw_rows, "zero max_target_rows throws", failures);

    if (failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
