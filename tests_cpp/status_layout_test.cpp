#include "hud_layout.hpp"

#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using kadoka::tetris::view::game_over_banner_rect;
using kadoka::tetris::view::PixelRect;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

// {
//   責務: [expect_invalid: 引数が不正なとき std::invalid_argument が投げられることを確認する]
//   処理: [1: game_over_banner_rect を呼ぶ 2: invalid_argument なら戻る 3: 例外が無ければ失敗で終了する]
//   引数: [origin_x・origin_y・area_width・area_height: 検査する引数 / message: 失敗時の表示]
//   戻り値: [なし]
//   副作用: [検査が失敗したとき標準エラーへ出力して終了する]
// }
void expect_invalid(int origin_x, int origin_y, int area_width, int area_height, const char* message) {
    try {
        (void)game_over_banner_rect(origin_x, origin_y, area_width, area_height);
    } catch (const std::invalid_argument&) {
        return;
    }
    check(false, message);
}

} // namespace

// {
//   責務: [main: game_over_banner_rect の帯の位置・幅・高さと、不正引数の例外を検査する]
//   処理: [1: 200x400 の領域で帯が幅いっぱい、高さ80、縦の中央に来ることを確認 2: 高さが小さい領域で帯が1px以上あることを確認 3: 不正引数の例外を確認]
//   引数: [なし]
//   戻り値: [全検査が通れば0、失敗時は非0]
//   副作用: [失敗時に標準エラーへ出力する]
// }
int main() {
    // 原点(10,20)、幅200、高さ400の領域では、帯は高さ80で縦の中央（上端から160）に来る
    const PixelRect banner = game_over_banner_rect(10, 20, 200, 400);
    check(banner.x == 10, "帯の x は origin_x であるべき");
    check(banner.width == 200, "帯の幅は領域の幅であるべき");
    check(banner.height == 80, "帯の高さは領域の高さの5分の1であるべき");
    check(banner.y == 20 + 160, "帯は縦の中央に置かれるべき");

    // 余りがある高さでは、余りは上側に寄せる（高さ 401 の帯の高さは 80、上端は 160）
    const PixelRect odd = game_over_banner_rect(0, 0, 10, 401);
    check(odd.height == 80, "高さ401の帯の高さは80であるべき");
    check(odd.y == (401 - 80) / 2, "余りは上側に寄せるべき");

    // 高さが小さすぎても帯は1px以上になる
    const PixelRect tiny = game_over_banner_rect(0, 0, 10, 3);
    check(tiny.height == 1, "高さ3の領域でも帯は1pxであるべき");
    check(tiny.y >= 0 && tiny.y + tiny.height <= 3, "帯は領域の内側に収まるべき");

    // 不正な引数は std::invalid_argument を投げる
    expect_invalid(0, 0, 0, 100, "area_width=0 は例外であるべき");
    expect_invalid(0, 0, 10, 0, "area_height=0 は例外であるべき");
    expect_invalid(0, 0, -1, 100, "area_width<0 は例外であるべき");
    expect_invalid(0, 0, 10, -1, "area_height<0 は例外であるべき");

    return 0;
}
