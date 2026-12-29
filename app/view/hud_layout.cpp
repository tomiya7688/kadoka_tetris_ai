#include "hud_layout.hpp"

#include "bitmap_font.hpp"

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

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

namespace {

// 7セグメントの点灯表。ビットは a（上）=0、b（右上）=1、c（右下）=2、d（下）=3、e（左下）=4、f（左上）=5、g（中央）=6
constexpr int kSegmentMasks[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
// 数字の幅・高さ・桁の間隔を、digit_size を単位とした係数で表す
constexpr int kDigitWidthUnits = 2;
constexpr int kDigitHeightUnits = 4;
constexpr int kDigitGapUnits = 1;
// 表示できる桁数の上限（int に収まる 10^9 未満を保つため）
constexpr int kMaxDigitCount = 9;

// {
//   責務: [check_digit_args: 数字の欄の引数が描画可能か検査する]
//   処理: [1: digit_size が1未満なら例外 2: digit_count が1〜9の範囲外なら例外]
//   引数: [digit_size: 数字の基準の大きさ / digit_count: 表示できる桁数]
//   戻り値: [なし]
//   副作用: [なし]
//   エラー: [std::invalid_argument。引数が範囲外のとき]
// }
void check_digit_args(int digit_size, int digit_count) {
    // 1ピクセル未満の数字は描けない
    if (digit_size < 1) {
        throw std::invalid_argument("digit_size は1以上である必要があります");
    }
    if (digit_count < 1 || digit_count > kMaxDigitCount) {
        throw std::invalid_argument("digit_count は1から9の範囲である必要があります");
    }
}

// {
//   責務: [append_digit_rects: 1桁の点灯しているセグメントの矩形を out へ追加する]
//   処理: [1: セグメントの太さを digit_size / 4（1以上）とする 2: 7つのセグメントの矩形を作る 3: 点灯表のビットが立つものだけ out へ追加する]
//   引数: [out: 追加先 / digit: 0〜9 の数字 / x・y: この桁の左上（ピクセル） / digit_size: 数字の基準の大きさ（1以上）]
//   戻り値: [なし]
//   副作用: [out へ矩形を追加する]
//   エラー: [なし。引数は呼び出し側で検査済みとする]
// }
void append_digit_rects(std::vector<PixelRect>& out, int digit, int x, int y, int digit_size) {
    // 太さは数字の大きさの4分の1とし、細すぎる場合も1ピクセルは確保する
    int thickness = digit_size / 4;
    if (thickness < 1) {
        thickness = 1;
    }
    const int width = kDigitWidthUnits * digit_size;
    const int height = kDigitHeightUnits * digit_size;
    const int half = height / 2;
    const int mask = kSegmentMasks[digit];

    // ビットの順（a〜g）に、セグメントの矩形を並べる
    const PixelRect segments[7] = {
        PixelRect{x, y, width, thickness},                                // a 上
        PixelRect{x + width - thickness, y, thickness, half},             // b 右上
        PixelRect{x + width - thickness, y + half, thickness, half},      // c 右下
        PixelRect{x, y + height - thickness, width, thickness},           // d 下
        PixelRect{x, y + half, thickness, half},                          // e 左下
        PixelRect{x, y, thickness, half},                                 // f 左上
        PixelRect{x, y + (height - thickness) / 2, width, thickness},     // g 中央
    };
    for (int bit = 0; bit < 7; ++bit) {
        if (((mask >> bit) & 1) != 0) {
            out.push_back(segments[bit]);
        }
    }
}

}  // namespace

// {
//   責務: [score_field_rect の実装。数字の欄の幅は桁数ぶんの並びとし、最後の桁の右端で止める]
//   処理: [1: 引数を検査する 2: 桁の並びの1つぶん（幅 + 間隔）を求める 3: 欄の幅を桁数ぶんの並びから求める]
//   引数: [origin_x・origin_y・digit_size・digit_count は宣言側の説明と同じ]
//   戻り値: [欄の外枠の矩形]
//   エラー: [digit_size が1未満、または digit_count が1〜9の範囲外なら std::invalid_argument]
// }
PixelRect score_field_rect(int origin_x, int origin_y, int digit_size, int digit_count) {
    check_digit_args(digit_size, digit_count);

    // 1桁ぶんは「幅 + 桁の間隔」。最後の桁の後ろの間隔は欄に含めない
    const int slot = (kDigitWidthUnits + kDigitGapUnits) * digit_size;
    return PixelRect{
        origin_x,
        origin_y,
        digit_count * slot - kDigitGapUnits * digit_size,
        kDigitHeightUnits * digit_size,
    };
}

// {
//   責務: [level_field_rect の実装。レベル欄の寸法は得点欄と同じ規則で、位置は呼び出し側の値をそのまま使う]
//   処理: [1: score_field_rect へ引数を渡す（検査もそこで行う） 2: 返された矩形をそのまま返す]
//   引数: [origin_x・origin_y・digit_size・digit_count は宣言側の説明と同じ]
//   戻り値: [欄の外枠の矩形]
//   エラー: [digit_size が1未満、または digit_count が1〜9の範囲外なら std::invalid_argument]
// }
PixelRect level_field_rect(int origin_x, int origin_y, int digit_size, int digit_count) {
    // 寸法の決め方は得点欄と同じにするため、同じ関数に任せる
    return score_field_rect(origin_x, origin_y, digit_size, digit_count);
}

// {
//   責務: [score_digit_rects の実装。得点を下の桁から取り出し、左の桁の位置から順に7セグメントの矩形を置く]
//   処理: [1: 引数を検査する 2: 表示上限を超える得点を上限へ丸める 3: 下の桁から数字を取り出す（0 のときも1桁） 4: 各桁を欄の右側から左側へ置く]
//   引数: [score・digit_count・digit_size・origin_x・origin_y は宣言側の説明と同じ]
//   戻り値: [点灯するセグメントの矩形の一覧]
//   エラー: [score が負、digit_size が1未満、または digit_count が1〜9の範囲外なら std::invalid_argument]
// }
std::vector<PixelRect> score_digit_rects(int score, int digit_count, int digit_size, int origin_x, int origin_y) {
    check_digit_args(digit_size, digit_count);
    if (score < 0) {
        throw std::invalid_argument("score は0以上である必要があります");
    }

    // 表示できる最大値（桁数ぶんの9）を超える得点は、その最大値として描く
    int capacity = 1;
    for (int i = 0; i < digit_count; ++i) {
        capacity *= 10;
    }
    int value = score < capacity ? score : capacity - 1;

    // 下の桁から取り出す。0 のときも1桁ぶんは取り出す
    std::vector<int> digits;
    do {
        digits.push_back(value % 10);
        value /= 10;
    } while (value > 0);

    // 最も下の桁は欄の右端、上位の桁ほど左へ置く。上位の空き桁は取り出さないので描かない
    const int slot = (kDigitWidthUnits + kDigitGapUnits) * digit_size;
    std::vector<PixelRect> rects;
    for (std::size_t place = 0; place < digits.size(); ++place) {
        const int slot_index = digit_count - 1 - static_cast<int>(place);
        append_digit_rects(rects, digits[place], origin_x + slot_index * slot, origin_y, digit_size);
    }
    return rects;
}

// {
//   責務: [versus_winner_label の実装。勝者の番号を「P0 WIN」「P1 WIN」へ、勝者なしを空文字へ写す]
//   処理: [1: 勝者が無ければ空文字を返す 2: 番号が0か1以外なら例外 3: 番号に応じた文字列を返す]
//   引数: [winner は宣言側の説明と同じ]
//   戻り値: [勝者の文字列。勝者なしは空文字]
//   エラー: [winner が0か1以外なら std::invalid_argument]
// }
std::string versus_winner_label(std::optional<int> winner) {
    // 勝者が決まらない（同時敗北を含む）ときは何も出さない
    if (!winner.has_value()) {
        return std::string();
    }
    // プレイヤー番号は 0 と 1 のみ
    if (*winner != 0 && *winner != 1) {
        throw std::invalid_argument("winner は0か1である必要があります");
    }
    return *winner == 0 ? std::string("P0 WIN") : std::string("P1 WIN");
}

// {
//   責務: [versus_draw_label の実装。引き分けで決着し、同時敗北でないときだけ「DRAW」を返す]
//   処理: [1: draw でなければ空文字を返す 2: 同時敗北なら空文字を返す 3: 「DRAW」を返す]
//   引数: [status_is_draw・simultaneous_loss は宣言側の説明と同じ]
//   戻り値: [「DRAW」または空文字]
//   エラー: [なし]
// }
std::string versus_draw_label(bool status_is_draw, bool simultaneous_loss) {
    // 引き分けで決着していないなら何も出さない
    if (!status_is_draw) {
        return std::string();
    }
    // 同時敗北は引き分けでも DRAW と出さない（設計書の仕様）
    if (simultaneous_loss) {
        return std::string();
    }
    return std::string("DRAW");
}

// {
//   責務: [text_pixel_width の実装。字形の幅と字間から文字列の幅を求める]
//   処理: [1: pixel_size を検査する 2: 文字数が0なら0を返す 3: 文字数 * 6 * pixel_size - pixel_size を返す]
//   引数: [text・pixel_size は宣言側の説明と同じ]
//   戻り値: [描いたときの幅（ピクセル）]
//   エラー: [pixel_size が1未満なら std::invalid_argument]
// }
int text_pixel_width(const std::string& text, int pixel_size) {
    // 1画素は1ピクセル以上でなければ描けない
    if (pixel_size < 1) {
        throw std::invalid_argument("pixel_size は1以上である必要があります");
    }
    // 空文字は幅を持たない
    if (text.empty()) {
        return 0;
    }
    // 字形の幅（5画素）と字間（1画素）を、文字ごとに6画素ぶん送る。最後の字間は含めない
    const int advance = static_cast<int>(kBitmapGlyphWidth + 1) * pixel_size;
    return static_cast<int>(text.size()) * advance - pixel_size;
}

// {
//   責務: [bitmap_text_rects の実装。文字ごとの字形の点灯画素を、文字の送り位置へ並べた矩形にする]
//   処理: [1: pixel_size を検査する 2: 各文字の送り位置 x を求める 3: 字形の行 r と列 c について、'1' の画素へ pixel_size 四方の矩形を置く 4: 未定義の文字は何も置かず送りだけ進める]
//   引数: [text・pixel_size・origin_x・origin_y は宣言側の説明と同じ]
//   戻り値: [点灯画素の矩形の一覧]
//   エラー: [pixel_size が1未満なら std::invalid_argument]
// }
std::vector<PixelRect> bitmap_text_rects(const std::string& text, int pixel_size, int origin_x, int origin_y) {
    // 1画素は1ピクセル以上でなければ描けない
    if (pixel_size < 1) {
        throw std::invalid_argument("pixel_size は1以上である必要があります");
    }

    std::vector<PixelRect> rects;
    const int advance = static_cast<int>(kBitmapGlyphWidth + 1) * pixel_size;
    // 文字を左から順に描く。i 番目の文字の左端は origin_x + i * advance
    for (std::size_t i = 0; i < text.size(); ++i) {
        const int glyph_x = origin_x + static_cast<int>(i) * advance;
        const std::optional<BitmapGlyph> glyph = bitmap_font_glyph(text[i]);
        // 未定義の文字は消灯として扱い、送りの幅だけ進める
        if (!glyph.has_value()) {
            continue;
        }
        for (std::size_t row = 0; row < kBitmapGlyphHeight; ++row) {
            const std::string_view line = glyph->rows[row];
            for (std::size_t col = 0; col < kBitmapGlyphWidth; ++col) {
                // '1' の画素だけを pixel_size 四方の矩形にする
                if (line[col] != '1') {
                    continue;
                }
                rects.push_back(PixelRect{glyph_x + static_cast<int>(col) * pixel_size,
                                          origin_y + static_cast<int>(row) * pixel_size, pixel_size, pixel_size});
            }
        }
    }
    return rects;
}

} // namespace kadoka::tetris::view
