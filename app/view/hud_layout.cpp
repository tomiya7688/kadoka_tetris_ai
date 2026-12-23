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
std::vector<CellRect> lines_bar_rects(int lines, int cell_size, int origin_x, int origin_y, int columns) {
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

// {
//   責務: [game_over_banner_rect の実装。盤面領域の縦の中央に、幅いっぱいの帯を置く]
//   処理: [1: 幅と高さを検査する 2: 帯の高さを area_height / 5（1以上）とする 3: 縦の中央になるよう y を決める]
//   引数: [origin_x・origin_y・area_width・area_height は宣言側の説明と同じ]
//   戻り値: [帯の矩形]
//   エラー: [area_width または area_height が1未満なら std::invalid_argument]
// }
PixelRect game_over_banner_rect(int origin_x, int origin_y, int area_width, int area_height) {
    // 幅や高さが無い領域には帯を置けない
    if (area_width < 1) {
        throw std::invalid_argument("area_width は1以上である必要があります");
    }
    if (area_height < 1) {
        throw std::invalid_argument("area_height は1以上である必要があります");
    }

    // 帯の高さは領域の5分の1とし、小さすぎる場合も1ピクセルは確保する
    int band_height = area_height / 5;
    if (band_height < 1) {
        band_height = 1;
    }

    // 縦の中央に置く（余りは上側に寄せる）
    return PixelRect{
        origin_x,
        origin_y + (area_height - band_height) / 2,
        area_width,
        band_height,
    };
}

} // namespace kadoka::tetris::view
