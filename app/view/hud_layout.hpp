#pragma once

#include "board_layout.hpp"

#include <optional>
#include <string>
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

// {
//   責務: [score_field_rect: 得点を数字で描く欄（digit_count 桁ぶん）の外枠の矩形を求める純関数]
//   処理: [1: digit_size と digit_count を検査する 2: 1桁の幅を 2 * digit_size、桁の間隔を digit_size、高さを 4 * digit_size とする 3: 欄の幅を digit_count 桁ぶんの並びとして求める]
//   引数: [origin_x・origin_y: 欄の左上（ピクセル） / digit_size: 数字の基準の大きさ（ピクセル、1以上） / digit_count: 表示できる桁数（1〜9）]
//   戻り値: [欄の外枠の矩形。score_digit_rects の描く図形はすべてこの矩形の内側に収まる]
//   副作用: [なし]
//   エラー: [digit_size が1未満、または digit_count が1〜9の範囲外のとき std::invalid_argument]
//   補足: [SDL に依存しない。盤面との重なりを座標だけで検査できるように、描画とは別に用意する]
// }
[[nodiscard]] PixelRect score_field_rect(int origin_x, int origin_y, int digit_size, int digit_count);

// {
//   責務: [level_field_rect: レベルを数字で描く欄（digit_count 桁ぶん）の外枠の矩形を求める純関数]
//   処理: [1: score_field_rect と同じ検査と寸法で矩形を求める 2: 欄の位置は呼び出し側が渡す値をそのまま使う]
//   引数: [origin_x・origin_y: 欄の左上（ピクセル。得点欄の下に置く場合は呼び出し側が得点欄の高さと間隔から求める） / digit_size: 数字の基準の大きさ（ピクセル、1以上） / digit_count: 表示できる桁数（1〜9）]
//   戻り値: [欄の外枠の矩形。得点欄と同じ幅と高さを、桁数ぶんで持つ]
//   副作用: [なし]
//   エラー: [digit_size が1未満、または digit_count が1〜9の範囲外のとき std::invalid_argument]
//   補足: [レベル値の数字への変換は行わない（呼び出し側が値を扱う）。SDL に依存しない]
// }
[[nodiscard]] PixelRect level_field_rect(int origin_x, int origin_y, int digit_size, int digit_count);

// {
//   責務: [score_digit_rects: 得点を7セグメント風の矩形の一覧へ変換する純関数]
//   処理: [1: 引数を検査する 2: 得点が表示できる最大値（10^digit_count - 1）を超える時は最大値に丸める 3: 下の桁から順に、点灯すべきセグメントの矩形を左の桁の位置へ並べる 4: 最上位の桁より左の空き桁は描かない]
//   引数: [score: 得点（0以上） / digit_count: 表示できる桁数（1〜9） / digit_size: 数字の基準の大きさ（ピクセル、1以上） / origin_x・origin_y: 欄の左上（ピクセル）]
//   戻り値: [点灯するセグメントの矩形の一覧。得点が0のときは0の図形を1桁ぶん返す]
//   副作用: [なし]
//   エラー: [score が負、digit_size が1未満、または digit_count が1〜9の範囲外のとき std::invalid_argument]
//   補足: [セグメントの太さは digit_size / 4（1以上）。描く図形は score_field_rect の矩形の内側に収まる。SDL に依存しない]
// }
[[nodiscard]] std::vector<PixelRect> score_digit_rects(int score, int digit_count, int digit_size, int origin_x, int origin_y);

// {
//   責務: [versus_winner_label: 対戦の勝者を表示する文字列へ変換する純関数]
//   処理: [1: winner が無ければ空文字を返す 2: winner が 0 か 1 なら「P0 WIN」「P1 WIN」を返す 3: それ以外の値は例外にする]
//   引数: [winner: 勝者のプレイヤー番号（0 または 1）。勝者が決まらないときは std::nullopt]
//   戻り値: [「P0 WIN」または「P1 WIN」。勝者が決まらないとき（同時敗北と未決定の両方）は空文字]
//   副作用: [なし]
//   エラー: [winner が 0 か 1 以外の値のとき std::invalid_argument]
//   補足: [同時敗北を「DRAW」と出さないため、引き分けは空文字で表す。SDL に依存しない]
// }
[[nodiscard]] std::string versus_winner_label(std::optional<int> winner);

// {
//   責務: [versus_draw_label: 対戦が引き分け（上限到達）で決着したときの表示文字列を求める純関数]
//   処理: [1: status_is_draw が偽なら空文字を返す 2: simultaneous_loss が真（同時敗北）なら空文字を返す 3: 「DRAW」を返す]
//   引数: [status_is_draw: 対戦の結果が draw（MatchStatus::draw）かどうか / simultaneous_loss: 両者が game over（同時敗北）かどうか]
//   戻り値: [「DRAW」。表示しないとき（draw でない、または同時敗北のとき）は空文字]
//   副作用: [なし]
//   エラー: [なし]
//   補足: [同時敗北と未決定は表示しない（設計書の仕様）。時間切れ（tick 上限）はセッションが判定しないため、呼び出し側が別に扱う。SDL に依存しない]
// }
[[nodiscard]] std::string versus_draw_label(bool status_is_draw, bool simultaneous_loss);

// {
//   責務: [text_pixel_width: 文字列を5x7ビットマップで描いたときの幅（ピクセル）を求める純関数]
//   処理: [1: pixel_size を検査する 2: 文字数が0なら0を返す 3: 文字数ぶんの字形幅（5画素）と字間（1画素）を並べた幅を返す]
//   引数: [text: 文字列 / pixel_size: 1画素の一辺（ピクセル、1以上）]
//   戻り値: [描いたときの幅（ピクセル）。空文字なら0。幅は 文字数 * 6 * pixel_size - pixel_size]
//   副作用: [なし]
//   エラー: [pixel_size が1未満のとき std::invalid_argument]
//   補足: [未定義の文字も空白と同じ5画素の幅として数える。SDL に依存しない]
// }
[[nodiscard]] int text_pixel_width(const std::string& text, int pixel_size);

// {
//   責務: [bitmap_text_rects: 文字列を5x7ビットマップで描くときの点灯画素の矩形一覧を求める純関数]
//   処理: [1: pixel_size を検査する 2: 各文字を左から順に、字形の5列と字間1列ぶん送る 3: 字形の点灯画素ごとに pixel_size 四方の矩形を置く 4: 未定義の文字は消灯として幅だけ送る]
//   引数: [text: 描く文字列（大文字英字・数字・空白・一部の記号） / pixel_size: 1画素の一辺（ピクセル、1以上） / origin_x・origin_y: 文字列の左上（ピクセル）]
//   戻り値: [点灯画素の矩形の一覧。空文字なら空。文字列の高さは 7 * pixel_size で、すべての矩形はその領域の内側に収まる]
//   副作用: [なし]
//   エラー: [pixel_size が1未満のとき std::invalid_argument。引数の検査は text の内容に関係なく先に行う]
//   補足: [小文字は大文字として扱わず未定義の文字として消灯で描く。SDL に依存しない]
// }
[[nodiscard]] std::vector<PixelRect> bitmap_text_rects(const std::string& text, int pixel_size, int origin_x,
                                                       int origin_y);

} // namespace kadoka::tetris::view
