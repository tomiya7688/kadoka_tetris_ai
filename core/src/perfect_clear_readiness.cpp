#include "kadoka/tetris/perfect_clear_readiness.hpp"

#include "kadoka/tetris/active_piece.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <set>
#include <stdexcept>
#include <utility>

namespace kadoka::tetris {

namespace {

// 盤面上の1セルを (x, y) で表す内部用の型。
using Cell = std::pair<int, int>;
// 集合として比較できるセルの集まり。
using CellSet = std::set<Cell>;
// 正規化済みの4セル形状。
using Shape = std::vector<Cell>;

/*
{
  "責務": { "tetromino_shapes": "全ミノの回転を正規化し、重複を除いた形状の一覧を返す" },
  "処理": ["PieceType の全種類と4回転の4セル座標を取得する", "最小 x と最小 y を0へ移して並べ替える", "同じ形状は1回だけ残す"],
  "引数": {},
  "戻り値": { "shapes": "正規化済みの形状の一覧" },
  "副作用": { "静的変数": "初回呼び出し時に一度だけ作って保持する" },
  "エラー": { "なし": "内部で例外を送出しない" },
  "補足": ["旧版 _tetromino_shapes と同じ正規化を行う", "形状の順序は判定結果に影響しない"]
}
*/
const std::vector<Shape>& tetromino_shapes() {
    static const std::vector<Shape> shapes = [] {
        const std::array<PieceType, 7> kinds{
            PieceType::I,
            PieceType::O,
            PieceType::T,
            PieceType::S,
            PieceType::Z,
            PieceType::J,
            PieceType::L,
        };
        std::vector<Shape> result;
        std::set<Shape> seen;
        for (const PieceType kind : kinds) {
            for (int rotation = 0; rotation < 4; ++rotation) {
                const auto raw = ActivePiece{kind, 0, 0, rotation}.cells();
                int min_x = raw[0].x;
                int min_y = raw[0].y;
                for (const Offset& offset : raw) {
                    min_x = std::min(min_x, offset.x);
                    min_y = std::min(min_y, offset.y);
                }
                Shape normalized;
                normalized.reserve(raw.size());
                for (const Offset& offset : raw) {
                    normalized.emplace_back(offset.x - min_x, offset.y - min_y);
                }
                std::sort(normalized.begin(), normalized.end());
                if (seen.insert(normalized).second) {
                    result.push_back(normalized);
                }
            }
        }
        return result;
    }();
    return shapes;
}

/*
{
  "責務": { "has_full_row": "対象行のどれかが列の端まで埋まっているかを調べる" },
  "処理": ["top から height - 1 までの各行について、0 から width - 1 までの全列が埋まっているか調べる", "埋まった行が一つでもあれば true を返す"],
  "引数": {
    "cells": "埋まっているセルの集合",
    "width": "盤面の列数",
    "top": "対象領域の最上行",
    "height": "盤面の表示行数"
  },
  "戻り値": { "full": "完成行が一つでもあるか" },
  "副作用": "なし",
  "エラー": { "なし": "内部で例外を送出しない" },
  "補足": ["旧版 _has_full_row と同じ判定"]
}
*/
bool has_full_row(const CellSet& cells, int width, int top, int height) {
    for (int y = top; y < height; ++y) {
        bool full = true;
        for (int x = 0; x < width && full; ++x) {
            full = cells.count({x, y}) > 0;
        }
        if (full) {
            return true;
        }
    }
    return false;
}

/*
{
  "責務": { "has_safe_placement_order": "配置の全順列のうち、最後の一つ手前まで完成行を作らない順序があるかを調べる" },
  "処理": ["placements を並べ替えて全順列を試す", "各順序で配置を順に加え、最後の一つ手前までに完成行が出たら不採用にする", "安全な順序が一つでもあれば true を返す"],
  "引数": {
    "initial_cells": "最初から埋まっているセル",
    "placements": "仮想ミノが埋める配置の一覧",
    "width": "盤面の列数",
    "top": "対象領域の最上行",
    "height": "盤面の表示行数"
  },
  "戻り値": { "safe": "安全な配置順序が存在するか" },
  "副作用": "なし",
  "エラー": { "なし": "内部で例外を送出しない" },
  "補足": ["旧版 _has_safe_placement_order と同じ判定。最後の配置で完成行が出ることは許す"]
}
*/
bool has_safe_placement_order(
    const CellSet& initial_cells,
    std::vector<CellSet> placements,
    int width,
    int top,
    int height) {
    std::sort(placements.begin(), placements.end());
    do {
        CellSet filled = initial_cells;
        bool safe = true;
        for (std::size_t index = 0; index < placements.size(); ++index) {
            filled.insert(placements[index].begin(), placements[index].end());
            const bool is_last = index + 1 == placements.size();
            if (!is_last && has_full_row(filled, width, top, height)) {
                safe = false;
                break;
            }
        }
        if (safe) {
            return true;
        }
    } while (std::next_permutation(placements.begin(), placements.end()));
    return false;
}

/*
{
  "責務": { "candidate_placements": "残りセルの最も上・左のセルを含む、残りに収まる配置の候補を求める" },
  "処理": ["残りセルの中から (y, x) の順で最小のセルを基準にする", "各形状の各セルを基準へ重ねて平行移動する", "残りに収まる配置を重複なしで集める"],
  "引数": {
    "remaining": "まだ埋めていない対象セル",
    "shapes": "正規化済みの形状の一覧"
  },
  "戻り値": { "placements": "候補となる配置の一覧" },
  "副作用": "なし",
  "エラー": { "なし": "remaining が空なら空の一覧を返す" },
  "補足": ["旧版 _candidate_placements と同じ基準セルの選び方を使う"]
}
*/
std::vector<CellSet> candidate_placements(
    const CellSet& remaining,
    const std::vector<Shape>& shapes) {
    if (remaining.empty()) {
        return {};
    }

    Cell anchor = *remaining.begin();
    for (const Cell& cell : remaining) {
        if (cell.second < anchor.second ||
            (cell.second == anchor.second && cell.first < anchor.first)) {
            anchor = cell;
        }
    }

    std::set<CellSet> placements;
    for (const Shape& shape : shapes) {
        for (const Cell& local : shape) {
            const int origin_x = anchor.first - local.first;
            const int origin_y = anchor.second - local.second;
            CellSet placement;
            for (const Cell& cell : shape) {
                placement.insert({origin_x + cell.first, origin_y + cell.second});
            }
            const bool fits = std::includes(
                remaining.begin(), remaining.end(),
                placement.begin(), placement.end());
            if (fits) {
                placements.insert(placement);
            }
        }
    }
    return std::vector<CellSet>(placements.begin(), placements.end());
}

/*
{
  "責務": { "can_complete": "残りセルを正確に pieces 個の仮想ミノで埋め、安全な順序を持つ組合せがあるかを探索する" },
  "処理": ["残りが空になったら、使ったミノ数が pieces と一致し安全な順序があるかを確かめる", "ミノ数が上限に達していれば探索を打ち切る", "候補配置を順に試し、再帰で残りを埋める"],
  "引数": {
    "initial_cells": "最初から埋まっているセル",
    "missing": "対象領域で埋まっていないセル",
    "pieces": "仮想ミノの数（1以上）",
    "width": "盤面の列数",
    "top": "対象領域の最上行",
    "height": "盤面の表示行数"
  },
  "戻り値": { "completable": "条件を満たす組合せが存在するか" },
  "副作用": "なし",
  "エラー": { "なし": "内部で例外を送出しない" },
  "補足": ["旧版 _can_complete と同じ探索。shapes は tetromino_shapes() の結果を使う"]
}
*/
bool can_complete(
    const CellSet& initial_cells,
    const CellSet& missing,
    int pieces,
    int width,
    int top,
    int height) {
    const std::vector<Shape>& shapes = tetromino_shapes();

    // 残りセルと選んだ配置から、組合せを深さ優先で探す。
    const auto search = [&](auto&& self, const CellSet& remaining,
                            std::vector<CellSet>& chosen) -> bool {
        if (remaining.empty()) {
            return static_cast<int>(chosen.size()) == pieces &&
                   has_safe_placement_order(initial_cells, chosen, width, top, height);
        }
        if (static_cast<int>(chosen.size()) >= pieces) {
            return false;
        }

        for (const CellSet& placement : candidate_placements(remaining, shapes)) {
            CellSet next = remaining;
            for (const Cell& cell : placement) {
                next.erase(cell);
            }
            chosen.push_back(placement);
            if (self(self, next, chosen)) {
                return true;
            }
            chosen.pop_back();
        }
        return false;
    };

    std::vector<CellSet> chosen;
    return search(search, missing, chosen);
}

}  // namespace

int perfect_clear_readiness_score(
    const std::vector<Position>& cells,
    int width,
    int height,
    int max_completion_pieces,
    int max_target_rows) {
    if (max_completion_pieces < 1) {
        throw std::invalid_argument("max_completion_pieces must be a positive integer");
    }
    if (max_target_rows < 1) {
        throw std::invalid_argument("max_target_rows must be a positive integer");
    }

    // 盤面寸法が不正、または固定セルが無い場合は準備度を持たない。
    if (width < 1 || height < 1 || cells.empty()) {
        return 0;
    }

    // 重複する座標は一つにまとめる。
    CellSet occupied;
    for (const Position& position : cells) {
        occupied.insert({position.x, position.y});
    }
    const int cell_count = static_cast<int>(occupied.size());
    const int row_limit = std::min(max_target_rows, height);

    for (int pieces = 1; pieces <= max_completion_pieces; ++pieces) {
        // 仮想ミノ4セルずつを足した合計が、列数の整数倍の行数に当たる時だけ対象にする。
        const int total_cells = cell_count + pieces * 4;
        if (total_cells % width != 0) {
            continue;
        }

        const int target_rows = total_cells / width;
        if (target_rows < 1 || target_rows > row_limit) {
            continue;
        }

        // 固定セルが下段の対象領域の外にある場合は、この行数では判定しない。
        const int top = height - target_rows;
        const bool outside = std::any_of(
            occupied.begin(), occupied.end(), [&](const Cell& cell) {
                return cell.first < 0 || cell.first >= width ||
                       cell.second < top || cell.second >= height;
            });
        if (outside) {
            continue;
        }

        // 対象領域のうち、まだ埋まっていないセルを求める。
        CellSet missing;
        for (int y = top; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (occupied.count({x, y}) == 0) {
                    missing.insert({x, y});
                }
            }
        }
        if (static_cast<int>(missing.size()) != pieces * 4) {
            continue;
        }

        if (can_complete(occupied, missing, pieces, width, top, height)) {
            return max_completion_pieces + 1 - pieces;
        }
    }

    return 0;
}

}  // namespace kadoka::tetris
