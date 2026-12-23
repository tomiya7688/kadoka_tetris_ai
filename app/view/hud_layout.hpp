#pragma once

#include "board_layout.hpp"

#include <vector>

namespace kadoka::tetris::view {

// {
//   責務: [lines_bar_rects: 残ライン数を、小さな正方形の並びとして描く矩形一覧へ変換する純関数]
//   処理: [1: cell_size と columns を検査する 2: lines が0以下なら空を返す 3: i 番目の正方形を左上から右へ columns 個ずつ折り返して配置する]
//   引数: [lines: 残ライン数 / cell_size: 1つの正方形の一辺（ピクセル、1以上） / origin_x・origin_y: 並びの左上の座標（ピクセル） / columns: 1行に並べる個数（1以上）]
//   戻り値: [残ライン数ぶんの矩形の一覧。lines が0以下なら空]
//   副作用: [なし]
//   エラー: [cell_size が1未満、または columns が1未満のとき std::invalid_argument。引数の検査は lines の値に関係なく先に行う]
//   補足: [正方形どうしに隙間は入れない。隣の正方形との間隔は cell_size で決まる。SDL に依存しない]
// }
[[nodiscard]] std::vector<CellRect> lines_bar_rects(int lines, int cell_size, int origin_x, int origin_y, int columns);

// {
//   責務: [PixelRect: 任意の幅と高さを持つ描画用の矩形を保持する]
//   フィールド: [x・y: 左上の座標（ピクセル） width・height: 幅と高さ（ピクセル）]
//   処理: [描画側がそのまま矩形として使える値を保持する]
//   補足: [SDL に依存しない。描画ライブラリの型へは描画側で変換する]
// }
struct PixelRect {
    int x{};
    int y{};
    int width{};
    int height{};
};

// {
//   責務: [game_over_banner_rect: ゲームオーバー時に盤面の上へ重ねる帯の矩形を求める純関数]
//   処理: [1: 領域の幅と高さを検査する 2: 帯の高さを領域の高さの5分の1（1以上）にする 3: 帯を領域の幅いっぱいに、縦の中央へ置く]
//   引数: [origin_x・origin_y: 盤面領域の左上（ピクセル） / area_width・area_height: 盤面領域の幅と高さ（ピクセル、1以上）]
//   戻り値: [帯の矩形。領域の内側に収まる]
//   副作用: [なし]
//   エラー: [area_width または area_height が1未満のとき std::invalid_argument]
//   補足: [GAME OVER の文字は描けないため、この帯を塗りつぶして代替する。SDL に依存しない]
// }
[[nodiscard]] PixelRect game_over_banner_rect(int origin_x, int origin_y, int area_width, int area_height);

} // namespace kadoka::tetris::view
