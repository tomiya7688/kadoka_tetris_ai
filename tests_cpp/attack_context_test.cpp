#include "kadoka/tetris/attack_context.hpp"
#include "kadoka/tetris/attack_rules.hpp"

#include <cassert>
#include <stdexcept>

using namespace kadoka::tetris;

// {
//   責務: [main: 旧版（Python）の攻撃表・コンボ・B2B・PC の期待値を resolve_attack_context で再現して検証する]
//   処理: [1: 旧版の攻撃表の期待値を確認する 2: コンボの継続と途切れを確認する 3: B2B の継続と途切れを確認する 4: 負値の拒否を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
namespace {

// 入力をまとめて組み立てて結果を返す。テスト本体の記述を短くするための補助。
AttackContextResult resolve(int lines, TSpinKind t_spin = TSpinKind::none, bool back_to_back = false, int combo = 0,
                            bool perfect_clear = false) {
    return resolve_attack_context(AttackContextInput{
        .lines = lines,
        .t_spin = t_spin,
        .back_to_back = back_to_back,
        .previous_combo = combo,
        .perfect_clear = perfect_clear,
    });
}

} // namespace

int main() {
    // attack_for_clear(4)=4。
    assert(resolve(4).attack == 4);
    // 二重消去（base 1）で直前 2 → 今回 combo 3、x = 3 - 1 = 2。
    // 倍率: base * (4 + x) / 4 = 1 * (4 + 2) / 4 = 6 / 4 = 1（整数の切り捨て）。
    assert(resolve(2, TSpinKind::none, false, 2).attack == 1);

    // 旧版 test_combat_events.py: T-spin single は lines=1 で攻撃 2、コンボは 1。
    const AttackContextResult t_single = resolve(1, TSpinKind::normal);
    assert(t_single.attack == 2);
    assert(t_single.next_combo == 1);
    // T-Spin での消去は難しい消去として B2B を有効にする。
    assert(t_single.next_back_to_back);

    // 旧版: 連続テトリスで 1 回目は combo 1・B2B なし、2 回目は combo 2・B2B ありで攻撃 6。
    const AttackContextResult first_tetris = resolve(4);
    assert(first_tetris.attack == 4);
    assert(first_tetris.next_combo == 1);
    assert(first_tetris.next_back_to_back);
    const AttackContextResult second_tetris =
        resolve(4, TSpinKind::none, first_tetris.next_back_to_back, first_tetris.next_combo);
    assert(second_tetris.next_combo == 2);
    assert(second_tetris.attack == 6);
    assert(second_tetris.next_back_to_back);

    // 旧版: T-spin double（combo 直前 2、B2B あり）は今回 combo 3 で攻撃 7。
    const AttackContextResult t_double = resolve(2, TSpinKind::normal, true, 2);
    assert(t_double.attack == 7);
    assert(t_double.next_combo == 3);
    assert(t_double.next_back_to_back);

    // 旧版: attack_for_clear(4, perfect_clear=True)=14。パーフェクトクリアは +10。
    const AttackContextResult perfect = resolve(4, TSpinKind::none, false, 0, true);
    assert(perfect.attack == 14);
    assert(perfect.next_combo == 1);

    // 旧版: attack_for_clear(0, combo=5)=0。消去がなければ攻撃 0 でコンボは途切れる。
    const AttackContextResult no_clear = resolve(0, TSpinKind::none, false, 5);
    assert(no_clear.attack == 0);
    assert(no_clear.next_combo == 0);

    // コンボの継続: 直前 2 の単発消去は今回 3 となる。単発の base は 0 なので対数式を使う。
    // x = 3 - 1 = 2、攻撃 = floor(ln(1 + 1.25 * 2)) = floor(ln(3.5)) = floor(1.2528...) = 1。
    const AttackContextResult combo_continue = resolve(1, TSpinKind::none, false, 2);
    assert(combo_continue.next_combo == 3);
    assert(combo_continue.attack == 1);

    // コンボの途切れ: 直前 3 でも消去がない手は次のコンボを 0 にする。
    const AttackContextResult combo_break = resolve(0, TSpinKind::none, false, 3);
    assert(combo_break.next_combo == 0);

    // B2B の継続: 難しい消去が続く間は B2B が有効のまま。
    const AttackContextResult b2b_continue = resolve(4, TSpinKind::none, true, 0);
    assert(b2b_continue.attack == 5);
    assert(b2b_continue.next_back_to_back);

    // B2B の途切れ: 通常の単発消去は B2B を無効にし、直前の B2B 分の +1 も付かない。
    const AttackContextResult b2b_break = resolve(1, TSpinKind::none, true, 0);
    assert(b2b_break.attack == 0);
    assert(!b2b_break.next_back_to_back);

    // 消去がない手は B2B 状態を保つ。
    const AttackContextResult b2b_keep = resolve(0, TSpinKind::none, true, 2);
    assert(b2b_keep.next_back_to_back);
    assert(b2b_keep.next_combo == 0);

    // mini は旧版と同じく normal と同じ攻撃表を使う。
    assert(resolve(1, TSpinKind::mini).attack == resolve(1, TSpinKind::normal).attack);

    // 既存の attack_for_clear と一致すること（combo は次の値を渡す）。
    assert(resolve(3, TSpinKind::none, false, 1).attack == attack_for_clear(3, 2, false, false, false));

    // 負の入力は例外で拒否する。
    bool lines_rejected = false;
    try {
        (void)resolve(-1);
    } catch (const std::invalid_argument&) {
        lines_rejected = true;
    }
    assert(lines_rejected);

    bool combo_rejected = false;
    try {
        (void)resolve(1, TSpinKind::none, false, -1);
    } catch (const std::invalid_argument&) {
        combo_rejected = true;
    }
    assert(combo_rejected);

    return 0;
}
