#include "hud_layout.hpp"

#include <cstddef>
#include <stdexcept>

namespace kadoka::tetris::view {

// {
//   責務: [lines_bar_rects の実装。残ライン数ぶんの正方形を、列数で折り返す位置へ並べる]
//   処理: [1: cell_size と columns を検査する 2: lines が0以下なら空を返す 3: 各 i について行 i / columns、列 i % columns の位置へ矩形を置く]
//   引数: [lines・cell_size・origin_x・origin_y・columns は宣言側の説明と同じ]
//   戻り値: [残ライン数ぶんの矩形の一覧]
//   エラー: [cell_size または columns が1未満なら std::invalid_argument]
// }
std::vector<CellRect> lines_bar_rects(
    int lines,
    int cell_size,
    int origin_x,
    int origin_y,
    int columns) {
    // 1つの正方形は1ピクセル以上でなければ描けない
    if (cell_size < 1) {
        throw std::invalid_argument("cell_size は1以上である必要があります");
    }
    // 1行に0個以下しか置けない配置は定義できない
    if (columns < 1) {
        throw std::invalid_argument("columns は1以上である必要があります");
    }

    // 残ライン数が無ければ描く矩形も無い
    if (lines <= 0) {
        return {};
    }

    std::vector<CellRect> rects;
    rects.reserve(static_cast<std::size_t>(lines));
    for (int index = 0; index < lines; ++index) {
        // 左上から右へ並べ、列数に達したら次の行へ折り返す
        const int row = index / columns;
        const int column = index % columns;
        rects.push_back(CellRect{
            origin_x + column * cell_size,
            origin_y + row * cell_size,
            cell_size,
        });
    }
    return rects;
}

}  // namespace kadoka::tetris::view
