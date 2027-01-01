#include "hud_layout.hpp"

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

using kadoka::tetris::view::versus_draw_label;
using kadoka::tetris::view::versus_winner_label;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

// {
//   責務: [test_winner_only_shows_winner_text: 勝者がいるとき勝者の文言だけが得られ、DRAW は得られないことを確かめる]
//   処理: [1: 勝者 0 と 1 のそれぞれで versus_winner_label が P0 WIN・P1 WIN を返すことを確認する 2: 勝者がいる結果（draw ではない）で versus_draw_label が空文字であることを確認する 3: 勝者の文言が DRAW を含まないことを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗したとき標準エラーへ出力して終了する]
// }
void test_winner_only_shows_winner_text() {
    const std::string win0 = versus_winner_label(std::optional<int>(0));
    const std::string win1 = versus_winner_label(std::optional<int>(1));
    check(win0 == "P0 WIN", "勝者 0 の表示は P0 WIN であるべき");
    check(win1 == "P1 WIN", "勝者 1 の表示は P1 WIN であるべき");

    // 勝者がいる結果は draw ではなく、同時敗北でもない
    check(versus_draw_label(false, false).empty(), "勝者がいるとき DRAW を出さないべき");
    check(win0.find("DRAW") == std::string::npos && win1.find("DRAW") == std::string::npos,
          "勝者の文言は DRAW を含まないべき");
}

// {
//   責務: [test_draw_only_shows_draw_text: 引き分けのとき DRAW だけが得られ、勝者の文言は得られないことを確かめる]
//   処理: [1: 勝者なし（nullopt）で versus_winner_label が空文字であることを確認する 2: 引き分けで同時敗北でないとき versus_draw_label が DRAW を返すことを確認する 3: 両方の文言が同時に空でないことを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗したとき標準エラーへ出力して終了する]
// }
void test_draw_only_shows_draw_text() {
    const std::string winner_text = versus_winner_label(std::nullopt);
    const std::string draw_text = versus_draw_label(true, false);
    check(winner_text.empty(), "引き分けの勝者表示は空文字であるべき");
    check(draw_text == "DRAW", "引き分けの表示は DRAW であるべき");
    check(!(winner_text.empty() && draw_text.empty()), "引き分けでは DRAW が出るべき");
    check(winner_text != draw_text, "引き分けの勝者表示と DRAW は同じ文言であってはならない");
}

// {
//   責務: [test_winner_and_draw_never_both_present: 現実的な組み合わせで勝者の文言と DRAW が同時に空でなくならないことを確かめる]
//   処理: [1: 勝者がいる（非 draw）組み合わせを順に調べ、DRAW が空であることを確認する 2: 勝者なし・引き分けの組み合わせを順に調べ、勝者の文言が空であることを確認する 3: 勝者なし・非 draw（未決定や同時敗北）の組み合わせで両方とも空であることを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗したとき標準エラーへ出力して終了する]
// }
void test_winner_and_draw_never_both_present() {
    const bool simultaneous_flags[] = {false, true};

    // 勝者がいるとき（決着は非 draw）は DRAW が出ない
    for (const bool simultaneous_loss : simultaneous_flags) {
        for (const std::optional<int> winner : {std::optional<int>(0), std::optional<int>(1)}) {
            const bool winner_shown = !versus_winner_label(winner).empty();
            const bool draw_shown = !versus_draw_label(false, simultaneous_loss).empty();
            check(winner_shown, "勝者がいるとき勝者の文言は出るべき");
            check(!draw_shown, "勝者がいるとき DRAW は出ないべき");
            check(!(winner_shown && draw_shown), "勝者の文言と DRAW が同時に出てはならない");
        }
    }

    // 引き分けのとき（勝者なし）は勝者の文言が出ない。同時敗北なら DRAW も出ない
    for (const bool simultaneous_loss : simultaneous_flags) {
        const bool winner_shown = !versus_winner_label(std::nullopt).empty();
        const bool draw_shown = !versus_draw_label(true, simultaneous_loss).empty();
        check(!winner_shown, "勝者なしのとき勝者の文言は出ないべき");
        check(draw_shown != simultaneous_loss, "引き分けは同時敗北のときだけ DRAW を出さないべき");
        check(!(winner_shown && draw_shown), "勝者の文言と DRAW が同時に出てはならない");
    }

    // 勝者なしで引き分けでもないとき（未決定など）は両方とも出ない
    check(versus_winner_label(std::nullopt).empty(), "未決定のとき勝者の文言は出ないべき");
    check(versus_draw_label(false, false).empty(), "未決定のとき DRAW は出ないべき");
}

} // namespace

// {
//   責務: [main: 対戦の結果で勝者の文言と DRAW が排他的に得られることを確かめるテストを順に実行する]
//   処理: [1: 勝者がいるとき勝者の文言だけが得られることを確認する 2: 引き分けのとき DRAW だけが得られることを確認する 3: 現実的な組み合わせで両方が同時に出ないことを確認する]
//   引数: [なし]
//   戻り値: [全検査が通れば0、失敗時は非0]
//   副作用: [失敗時に標準エラーへ出力する]
// }
int main() {
    test_winner_only_shows_winner_text();
    test_draw_only_shows_draw_text();
    test_winner_and_draw_never_both_present();
    return 0;
}
