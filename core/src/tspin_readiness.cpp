#include "kadoka/tetris/tspin_readiness.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/attack_rules.hpp"
#include "kadoka/tetris/combat_rules.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <set>
#include <utility>

namespace kadoka::tetris::tspin_readiness {
namespace {

using CellSet = std::set<std::pair<int, int>>;
using MissingByRow = std::map<int, std::set<int>>;

// {
//   責務: [candidate_clear_rows: 空きが1〜3セルの行を消去候補として、行ごとの空き列を集める]
//   処理: [1: 各行の占有列を数える（盤面外の行は無視する） 2: 空き数が1〜3の行の空き列を集める]
//   引数: [occupied: ロック済みセルの集合 width: 盤面の幅 height: 盤面の高さ（1以上）]
//   戻り値: [行のy座標から空き列の集合への対応。候補が無ければ空]
//   副作用: [なし]
//   補足: [空の行も候補になりうるため、0からheight-1の全行を調べる]
// }
MissingByRow candidate_clear_rows(const CellSet& occupied, int width, int height) {
    // 行ごとの占有列を集める。y が盤面の外のセルは数えない。
    std::vector<std::set<int>> occupied_by_row(static_cast<std::size_t>(height));
    for (const auto& [x, y] : occupied) {
        if (y >= 0 && y < height) {
            occupied_by_row[static_cast<std::size_t>(y)].insert(x);
        }
    }

    MissingByRow candidates;
    for (int y = 0; y < height; ++y) {
        const auto& row_occupied = occupied_by_row[static_cast<std::size_t>(y)];
        const int missing_count = width - static_cast<int>(row_occupied.size());
        if (missing_count < 1 || missing_count > 3) {
            continue;
        }

        // 空いている列を盤面の幅の範囲から集める。
        std::set<int> missing;
        for (int x = 0; x < width; ++x) {
            if (!row_occupied.contains(x)) {
                missing.insert(x);
            }
        }
        candidates.emplace(y, std::move(missing));
    }
    return candidates;
}

// {
//   責務: [completed_candidate_rows: 配置したセルで埋まる消去候補行の集合を求める]
//   処理: [1: 配置セルを行ごとの列集合にまとめる 2: 各候補行の空き列が全て配置セルで覆われるか確かめる]
//   引数: [piece: 配置する T のセル集合 missing_by_row: candidate_clear_rows の結果]
//   戻り値: [埋まる行のy座標の集合。無ければ空]
//   副作用: [なし]
//   補足: [空き列が空の行は、旧版の issubset と同じく埋まったものとして扱う]
// }
std::set<int> completed_candidate_rows(const CellSet& piece, const MissingByRow& missing_by_row) {
    // 配置セルの列を行ごとに集める。
    std::map<int, std::set<int>> piece_x_by_row;
    for (const auto& [x, y] : piece) {
        piece_x_by_row[y].insert(x);
    }

    std::set<int> full_rows;
    for (const auto& [y, missing] : missing_by_row) {
        const auto found = piece_x_by_row.find(y);
        const bool covered = std::all_of(missing.begin(), missing.end(), [&found, &piece_x_by_row](int x) {
            return found != piece_x_by_row.end() && found->second.contains(x);
        });
        if (covered) {
            full_rows.insert(y);
        }
    }
    return full_rows;
}

// {
//   責務: [can_move_down: 配置したセルが1行下へ動けるかを確かめる]
//   処理: [1: 各セルの1行下が盤面の外か、ロック済みセルと重ならないか調べる 2: 1つでも塞がれていれば false を返す]
//   引数: [piece: 配置する T のセル集合 locked: ロック済みセルの集合 height: 盤面の高さ]
//   戻り値: [全セルが1行下へ動けるなら true。旧版の _can_move_down と同じ意味]
//   副作用: [なし]
//   補足: [配置セル同士の重なりは見ない。旧版と同じ条件である]
// }
bool can_move_down(const CellSet& piece, const CellSet& locked, int height) {
    for (const auto& [x, y] : piece) {
        const int next_y = y + 1;
        if (next_y >= height || locked.contains(std::make_pair(x, next_y))) {
            return false;
        }
    }
    return true;
}

} // namespace

// {
//   責務: [best_attack: 可視盤面の幾何形から、将来の T ミノが作れる T-Spin の最大基本攻撃量を求める]
//   処理: [1: 寸法が正常か確かめ、消去候補行を集める 2: T の4回転と全位置を走査する 3: 既存セルとの重なり・候補行の未充足・落下可能な配置を除外する 4: 3隅判定で T-Spin か確かめ、攻撃量の最大値を残す]
//   引数: [cells: ロック済みの可視セル座標 width: 盤面の幅 height: 盤面の高さ]
//   戻り値: [attack: 到達しうる T-Spin の最大の基本攻撃量。候補が無ければ0]
//   副作用: [なし。入力を変更せず、状態も持たない]
//   エラー: [なし。寸法が0以下なら例外にせず0を返す]
//   補足: [旧版 visible_t_spin_readiness.py と同じ条件・同じ値を返す。上端外は占有扱いにしない（top_out_of_bounds_occupied=false）]
// }
int best_attack(const std::vector<Position>& cells, int width, int height) {
    // 寸法が不正なら消去候補が作れないため、0を返す。
    if (width <= 0 || height <= 0) {
        return 0;
    }

    CellSet occupied;
    for (const Position cell : cells) {
        occupied.insert(std::make_pair(cell.x, cell.y));
    }

    const MissingByRow missing_by_row = candidate_clear_rows(occupied, width, height);
    if (missing_by_row.empty()) {
        return 0;
    }

    const std::function<bool(int, int)> is_occupied = [&occupied](int x, int y) {
        return occupied.contains(std::make_pair(x, y));
    };

    int best = 0;
    for (int rotation = 0; rotation < 4; ++rotation) {
        // T の回転形のセル座標（基準位置からの相対座標）を求める。
        const std::array<Offset, 4> shape = ActivePiece{PieceType::T, 0, 0, rotation}.cells();
        int min_x = shape.front().x;
        int max_x = shape.front().x;
        int min_y = shape.front().y;
        int max_y = shape.front().y;
        for (const Offset local : shape) {
            min_x = std::min(min_x, local.x);
            max_x = std::max(max_x, local.x);
            min_y = std::min(min_y, local.y);
            max_y = std::max(max_y, local.y);
        }

        // 盤面内に収まる全ての基準位置を走査する。
        for (int origin_x = -min_x; origin_x < width - max_x; ++origin_x) {
            for (int origin_y = -min_y; origin_y < height - max_y; ++origin_y) {
                CellSet piece;
                for (const Offset local : shape) {
                    piece.insert(std::make_pair(origin_x + local.x, origin_y + local.y));
                }

                // 既存セルと重なる配置は除外する。
                const bool overlaps =
                    std::any_of(piece.begin(), piece.end(),
                                [&occupied](const std::pair<int, int>& cell) { return occupied.contains(cell); });
                if (overlaps) {
                    continue;
                }

                // 消去候補行を1つも埋めない配置は除外する。
                const std::set<int> full_rows = completed_candidate_rows(piece, missing_by_row);
                if (full_rows.empty()) {
                    continue;
                }

                // まだ1行下へ落とせる配置は、着地した配置ではないため除外する。
                if (can_move_down(piece, occupied, height)) {
                    continue;
                }

                // 旧版と同じ条件（最後の操作が回転、上端外は占有扱いにしない）で T-Spin か確かめる。
                if (!is_t_spin_placement(PieceType::T, rotation, origin_x, origin_y, width, height, is_occupied, true,
                                         false)) {
                    continue;
                }

                // 既存セルと配置セルの全てが完成行に含まれるなら、パーフェクトクリアになる。
                const auto in_full_rows = [&full_rows](const std::pair<int, int>& cell) {
                    return full_rows.contains(cell.second);
                };
                const bool perfect_clear = std::all_of(occupied.begin(), occupied.end(), in_full_rows) &&
                                           std::all_of(piece.begin(), piece.end(), in_full_rows);

                const int lines = static_cast<int>(full_rows.size());
                best = std::max(best, attack_for_clear(lines, 0, false, true, perfect_clear));
            }
        }
    }
    return best;
}

} // namespace kadoka::tetris::tspin_readiness
