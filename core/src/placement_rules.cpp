#include "kadoka/tetris/placement_rules.hpp"

#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace kadoka::tetris {

namespace {

// {
//   責務: [validate_dimensions: 盤面寸法が配置判定と行消去に使える正の値か検証する]
//   処理: [widthとheightがともに1以上か調べ、1つでも下回れば拒否する]
//   引数: [width: 盤面の列数 height: 盤面の総行数]
//   戻り値: [なし]
//   エラー: [std::invalid_argument: widthまたはheightが1未満]
// }
void validate_dimensions(int width, int height) {
    // 盤面寸法が0以下だと以降の添字計算が意味を持たないため先に拒否する。
    if (width < 1 || height < 1) {
        throw std::invalid_argument("width and height must be at least 1");
    }
}

// {
//   責務: [in_board: 座標が盤面内か判定する]
//   処理: [xが0以上width未満、yが0以上height未満かを調べる]
//   引数: [position: 判定する座標 width: 盤面の列数 height: 盤面の総行数]
//   戻り値: [盤面内ならtrue、盤面外ならfalse]
// }
bool in_board(Position position, int width, int height) {
    return position.x >= 0 && position.x < width && position.y >= 0 && position.y < height;
}

// {
//   責務: [build_grid: 占有セル一覧を盤面と同じ形のグリッドへ写す]
//   処理: [1: 占有セルの範囲を検証する 2: 行優先のグリッドを空で作る 3: 各占有セルの位置を1にする]
//   引数: [occupied: 占有セルの座標一覧 width: 盤面の列数 height: 盤面の総行数]
//   戻り値: [占有セルなら1、空なら0を行優先で並べたグリッド]
//   エラー: [std::invalid_argument: occupiedのセルが盤面外]
//   補足: [グリッドは呼び出し元の入力を変更しない。重複したセルは1つとして扱う]
// }
std::vector<std::uint8_t> build_grid(const std::vector<Position>& occupied, int width, int height) {
    // 盤面外のセルは入力の誤りとして拒否する。
    for (const Position& cell : occupied) {
        if (!in_board(cell, width, height)) {
            throw std::invalid_argument("occupied cell is outside the board");
        }
    }

    // 行優先で全セルを空にしたグリッドを作る。
    std::vector<std::uint8_t> grid(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0U);
    for (const Position& cell : occupied) {
        const std::size_t index =
            static_cast<std::size_t>(cell.y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(cell.x);
        grid[index] = 1U;
    }
    return grid;
}

} // namespace

/*
{
  "責務": { "can_place_piece": "ミノを指定位置に置けるかを、占有セル集合と盤面寸法から判定する純関数" },
  "処理": ["盤面寸法を検証する", "占有セルを盤面グリッドへ写す", "ミノの各セルをoriginへ加えて壁・床・天井・既存セルとの衝突を調べる"],
  "引数": {
    "piece": "配置するミノのセル定義",
    "origin": "相対座標の基準となる盤面座標",
    "occupied": "占有セルの座標一覧",
    "width": "盤面の列数（1以上）",
    "height": "隠し行を含む盤面の総行数（1以上）"
  },
  "戻り値": { "placeable": "すべてのセルが盤面内かつ非占有ならtrue、盤面外または衝突があればfalse" },
  "エラー": { "std::invalid_argument": "widthまたはheightが1未満、またはoccupiedのセルが盤面外" },
  "補足": ["y原点は盤面の上端で、Board::height と同じく隠し行を含む", "ミノのセルが盤面外に出る場合は衝突として扱う", "入力は変更しない"]
}
*/
bool can_place_piece(const Tetromino& piece, Position origin, const std::vector<Position>& occupied, int width,
                     int height) {
    // 盤面寸法と占有セルの範囲を先に検証する。
    validate_dimensions(width, height);
    const std::vector<std::uint8_t> grid = build_grid(occupied, width, height);

    // ミノの各セルを盤面座標へ移して衝突を調べる。
    for (const Offset& offset : piece.cells) {
        const Position cell{origin.x + offset.x, origin.y + offset.y};
        // 壁・床・天井の外に出るセルは置けない。
        if (!in_board(cell, width, height)) {
            return false;
        }
        const std::size_t index =
            static_cast<std::size_t>(cell.y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(cell.x);
        // 既存の占有セルとの重なりは置けない。
        if (grid[index] != 0U) {
            return false;
        }
    }
    return true;
}

/*
{
  "責務": { "clear_filled_visible_rows": "埋まった可視行を消去し、残るセルを下へ詰める純関数" },
  "処理": ["盤面寸法・隠し行数・占有セルの範囲を検証する", "占有セルを盤面グリッドへ写す", "隠し行より下の行のうち全列が埋まった行を集める", "消去行より上のセルを消去行数分だけ下へずらす"],
  "引数": {
    "occupied": "占有セルの座標一覧",
    "width": "盤面の列数（1以上）",
    "height": "隠し行を含む盤面の総行数（1以上）",
    "hidden_rows": "上端から可視扱いしない隠し行数（0以上height以下）"
  },
  "戻り値": { "result": "消去後のセル一覧と消去した可視行数を含むClearResult" },
  "エラー": { "std::invalid_argument": "widthまたはheightが1未満、hidden_rowsが範囲外、またはoccupiedのセルが盤面外" },
  "補足": ["隠し行は消去対象にしない", "occupiedは変更せず、結果は新しい値として返す", "重複したセルは1セルとして扱う", "埋まった可視行がなければ入力と同じセル集合と0を返す"]
}
*/
ClearResult clear_filled_visible_rows(const std::vector<Position>& occupied, int width, int height, int hidden_rows) {
    // 盤面寸法・隠し行数・占有セルの範囲を先に検証する。
    validate_dimensions(width, height);
    if (hidden_rows < 0 || hidden_rows > height) {
        throw std::invalid_argument("hidden_rows must be between 0 and height");
    }
    const std::vector<std::uint8_t> grid = build_grid(occupied, width, height);

    // 隠し行より下で全列が埋まった行を消去対象として記録する。
    std::vector<bool> full_row(static_cast<std::size_t>(height), false);
    int cleared_lines = 0;
    for (int y = hidden_rows; y < height; ++y) {
        bool full = true;
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
            if (grid[index] == 0U) {
                full = false;
                break;
            }
        }
        if (full) {
            full_row[static_cast<std::size_t>(y)] = true;
            ++cleared_lines;
        }
    }

    ClearResult result;
    result.cleared_lines = cleared_lines;
    // 消去行は捨て、残るセルは消去行より下にある行数分だけ下へ移す。
    for (int y = 0; y < height; ++y) {
        if (full_row[static_cast<std::size_t>(y)]) {
            continue;
        }
        int drop = 0;
        for (int full_y = y + 1; full_y < height; ++full_y) {
            if (full_row[static_cast<std::size_t>(full_y)]) {
                ++drop;
            }
        }
        for (int x = 0; x < width; ++x) {
            const std::size_t index =
                static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
            if (grid[index] != 0U) {
                result.cells.push_back(Position{x, y + drop});
            }
        }
    }
    return result;
}

} // namespace kadoka::tetris
