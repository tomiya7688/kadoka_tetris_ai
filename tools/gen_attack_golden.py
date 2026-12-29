"""旧版 Python の攻撃量の式から、C++ の attack_for_clear と照合する期待値データを生成する。"""

from __future__ import annotations

import itertools
import math
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SRC_DIR = REPO_ROOT / "src"
if str(SRC_DIR) not in sys.path:
    sys.path.insert(0, str(SRC_DIR))

from tetris.core.combat_rules import attack_for_clear as legacy_attack_for_clear  # noqa: E402

LINES_RANGE = range(0, 5)
COMBO_RANGE = range(0, 6)
# Mini の T-Spin は旧版も C++ も引数で区別できないため、データに含めない（報告で扱う）。
T_SPIN_VALUES = (False, True)
BACK_TO_BACK_VALUES = (False, True)
PERFECT_CLEAR_VALUES = (False, True)
DEFAULT_OUTPUT = "tests_cpp/data/attack_golden.txt"
COMMAND = "python3 tools/gen_attack_golden.py tests_cpp/data/attack_golden.txt"
# Mini の節は Single（1 行）と Double（2 行）だけを対象にする。Triple 以上の Mini は存在しない。
MINI_LINES_RANGE = (1, 2)
# Mini 節の先頭に置くコメント行（既存の golden と同じ文言を保つ）。
MINI_HEADER_LINES = (
    "# Mini 節（[Mini]）: T-Spin Mini の確定値。形式: lines<TAB>back_to_back<TAB>combo<TAB>perfect_clear<TAB>攻撃量",
    "# Mini の基本値（Single 0、Double 1）は TETR.IO 攻撃表の画像 2 件で確定。combo 0 の行が画像の確定値で、combo 1 以上は攻撃量の式（倍率・ln・PC +10）に当てはめた値。",
    "# 旧版（Python）は Mini を区別しないため、Mini は本体・差分の節に載せず、この節で照合する。Triple 以上の Mini は存在しないので含めない。",
)


# {
#   "責務": { "_scale_attack": "基本攻撃量に、コンボの倍率と PC の固定ボーナスを当てはめる（C++ 写しの後半）" },
#   "処理": [
#     "lines > 0 のとき x = combo - 1（それ以外は 0）を求める",
#     "x = 0 なら base、base >= 1 なら base * (4 + x) / 4 の切り捨て、base = 0 なら floor(ln(1 + 1.25 * x)) とする",
#     "perfect_clear かつ lines > 0 なら倍率の後に 10 を加える"
#   ],
#   "引数": {
#     "base": "B2B 加算後の基本攻撃量",
#     "lines": "消去したライン数",
#     "combo": "現在のコンボ数",
#     "perfect_clear": "パーフェクトクリアか"
#   },
#   "戻り値": { "attack": "攻撃量" },
#   "エラー": {},
#   "補足": ["cpp_attack_mirror と mini_attack_mirror が共有する"]
# }
def _scale_attack(base: int, lines: int, combo: int, perfect_clear: bool) -> int:
    # コンボ指数 x
    x = max(0, combo - 1) if lines > 0 else 0

    if x == 0:
        attack = base
    elif base >= 1:
        attack = base * (4 + x) // 4
    else:
        attack = math.floor(math.log(1.0 + 1.25 * x))

    # PC の固定ボーナスは倍率の後
    if perfect_clear and lines > 0:
        attack += 10
    return attack


# {
#   "責務": { "mini_attack_mirror": "T-Spin Mini の確定値を、Mini の基本表と同じ式で求める" },
#   "処理": [
#     "Single は基本 0、Double は基本 1 とする（T-Spin 表の値は使わない）",
#     "lines > 0 なら B2B を倍率の前に 1 加算する",
#     "_scale_attack で倍率と PC の固定ボーナスを当てはめる"
#   ],
#   "引数": {
#     "lines": "消去したライン数（1 か 2）",
#     "combo": "現在のコンボ数（0〜5）",
#     "back_to_back": "B2B か",
#     "perfect_clear": "パーフェクトクリアか"
#   },
#   "戻り値": { "attack": "Mini の確定攻撃量" },
#   "エラー": {},
#   "補足": ["画像の確定値（combo 0）と一致する基本表を使う"]
# }
def mini_attack_mirror(
    lines: int, combo: int, back_to_back: bool, perfect_clear: bool
) -> int:
    base = {1: 0, 2: 1}.get(lines, 0)
    if back_to_back and lines > 0:
        base += 1
    return _scale_attack(base, lines, combo, perfect_clear)


# {
#   "責務": { "cpp_attack_mirror": "C++ の attack_for_clear（core/src/attack_rules.cpp）と同じ式で攻撃量を求める" },
#   "処理": [
#     "t_spin の有無で基本攻撃表を選ぶ",
#     "難しい消去かつ B2B なら base に 1 加算する（倍率の前）",
#     "lines > 0 のとき x = combo - 1（それ以外は 0）を求める",
#     "x = 0 なら base、base >= 1 なら base * (4 + x) / 4 の切り捨て、base = 0 なら floor(ln(1 + 1.25 * x)) とする",
#     "perfect_clear かつ lines > 0 なら倍率の後に 10 を加える"
#   ],
#   "引数": {
#     "lines": "消去したライン数（0〜4）",
#     "combo": "現在のコンボ数（0〜5）",
#     "back_to_back": "B2B か",
#     "t_spin": "T-Spin による消去か",
#     "perfect_clear": "パーフェクトクリアか"
#   },
#   "戻り値": { "attack": "C++ 側の攻撃量（期待値として書き出す値）" },
#   "エラー": {},
#   "補足": [
#     "C++ のテストは実際の関数を呼ぶため、この写しと C++ の値が食い違うと差分一覧の検証で失敗する",
#     "この写しは差分の一覧を作るためだけに使い、テストの判定そのものは C++ の出力で行う"
#   ]
# }
def cpp_attack_mirror(
    lines: int,
    combo: int,
    back_to_back: bool,
    t_spin: bool,
    perfect_clear: bool,
) -> int:
    # 基本攻撃表（C++ と同じ値）
    if t_spin:
        base = {0: 0, 1: 2, 2: 4, 3: 6}.get(lines, 6 + max(0, lines - 3))
        difficult = lines > 0
    else:
        base = {0: 0, 1: 0, 2: 1, 3: 2, 4: 4}.get(lines, 4 + max(0, lines - 4))
        difficult = lines >= 4

    # B2B は倍率の前に加算する
    if back_to_back and difficult:
        base += 1

    return _scale_attack(base, lines, combo, perfect_clear)


# {
#   "責務": { "make_rows": "入力の全組み合わせを、旧版と C++ 写しの攻撃量つきで列挙する" },
#   "処理": [
#     "消去行数、T-Spin、B2B、コンボ、PC の直積を順に作る",
#     "各組について旧版 attack_for_clear の値を求める",
#     "同じ組について C++ 写しの値を求める",
#     "両者の値をタプルにして返す"
#   ],
#   "引数": {},
#   "戻り値": { "rows": "(lines, t_spin, back_to_back, combo, perfect_clear, legacy, cpp) のリスト" },
#   "エラー": {},
#   "補足": ["件数は 5 × 2 × 2 × 6 × 2 = 240 件"]
# }
def make_rows() -> list[tuple[int, bool, bool, int, bool, int, int]]:
    rows = []
    for lines, t_spin, back_to_back, combo, perfect_clear in itertools.product(
        LINES_RANGE,
        T_SPIN_VALUES,
        BACK_TO_BACK_VALUES,
        COMBO_RANGE,
        PERFECT_CLEAR_VALUES,
    ):
        legacy = legacy_attack_for_clear(
            lines,
            combo,
            back_to_back,
            t_spin=t_spin,
            perfect_clear=perfect_clear,
        )
        cpp = cpp_attack_mirror(lines, combo, back_to_back, t_spin, perfect_clear)
        rows.append((lines, t_spin, back_to_back, combo, perfect_clear, legacy, cpp))
    return rows


# {
#   "責務": { "make_mini_rows": "T-Spin Mini の入力の組と、確定の攻撃量を列挙する" },
#   "処理": [
#     "消去行数（Single と Double）、B2B、コンボ、PC の直積を順に作る",
#     "各組について C++ 写しを T-Spin として求め、確定の攻撃量とする"
#   ],
#   "引数": {},
#   "戻り値": { "mini_rows": "(lines, back_to_back, combo, perfect_clear, expected) のリスト" },
#   "エラー": {},
#   "補足": ["件数は 2 × 2 × 6 × 2 = 48 件", "旧版は Mini を区別しないため、旧版の値は使わない"]
# }
def make_mini_rows() -> list[tuple[int, bool, int, bool, int]]:
    mini_rows = []
    for lines, back_to_back, combo, perfect_clear in itertools.product(
        MINI_LINES_RANGE,
        BACK_TO_BACK_VALUES,
        COMBO_RANGE,
        PERFECT_CLEAR_VALUES,
    ):
        expected = mini_attack_mirror(lines, combo, back_to_back, perfect_clear)
        mini_rows.append((lines, back_to_back, combo, perfect_clear, expected))
    return mini_rows


# {
#   "責務": { "format_key": "1 組の入力を、データファイルの 5 列（タブ区切り）の文字列にする" },
#   "処理": ["lines, t_spin, back_to_back, combo, perfect_clear の順に 0/1 と数字で並べる", "タブで連結する"],
#   "引数": {
#     "lines": "消去行数",
#     "t_spin": "T-Spin か",
#     "back_to_back": "B2B か",
#     "combo": "コンボ数",
#     "perfect_clear": "PC か"
#   },
#   "戻り値": { "key": "5 列のタブ区切り文字列" },
#   "エラー": {},
#   "補足": ["C++ 側のパーサと列の順番を一致させる"]
# }
def format_key(
    lines: int, t_spin: bool, back_to_back: bool, combo: int, perfect_clear: bool
) -> str:
    return "\t".join(
        [
            str(lines),
            str(int(t_spin)),
            str(int(back_to_back)),
            str(combo),
            str(int(perfect_clear)),
        ]
    )


# {
#   "責務": { "write_golden": "期待値データを、本体と差分の 2 節に分けてファイルへ書き出す" },
#   "処理": [
#     "旧版の値を本体の節へ全件書く",
#     "旧版と C++ 写しの値が違う組を差分の節へ、両方の値つきで書く",
#     "Mini の組を [Mini] の節へ、確定の攻撃量つきで書く",
#     "ヘッダに件数と生成コマンドを書く"
#   ],
#   "引数": {
#     "path": "書き出し先のファイルパス",
#     "rows": "make_rows が返した行の列",
#     "mini_rows": "make_mini_rows が返した行の列"
#   },
#   "戻り値": { "counts": "{総数, 差分数, Mini 数} の辞書" },
#   "副作用": { "path": "データファイルを上書きする" },
#   "エラー": {},
#   "補足": ["差分の節の行は、本体の同じ組と旧版の値が一致する", "[Mini] の節は差分の節の後に置く"]
# }
def write_golden(
    path: Path,
    rows: list[tuple[int, bool, bool, int, bool, int, int]],
    mini_rows: list[tuple[int, bool, int, bool, int]],
) -> dict[str, int]:
    diffs = [row for row in rows if row[5] != row[6]]
    lines_out = [
        "# 攻撃量の期待値データ（旧版 Python combat_rules.attack_for_clear の出力と、C++ 写しの差分）",
        f"# 生成コマンド: {COMMAND}",
        f"# 総数: {len(rows)}, 差分: {len(diffs)}",
        "# 形式: lines<TAB>t_spin<TAB>back_to_back<TAB>combo<TAB>perfect_clear<TAB>旧版の攻撃量",
        "# 差分の節: 上の 5 列<TAB>旧版の攻撃量<TAB>C++ の攻撃量",
        *MINI_HEADER_LINES,
        "[本体]",
    ]
    for lines, t_spin, back_to_back, combo, perfect_clear, legacy, _cpp in rows:
        lines_out.append(
            f"{format_key(lines, t_spin, back_to_back, combo, perfect_clear)}\t{legacy}"
        )
    lines_out.append("[差分]")
    for lines, t_spin, back_to_back, combo, perfect_clear, legacy, cpp in diffs:
        key = format_key(lines, t_spin, back_to_back, combo, perfect_clear)
        lines_out.append(f"{key}\t{legacy}\t{cpp}")
    lines_out.append("[Mini]")
    for lines, back_to_back, combo, perfect_clear, expected in mini_rows:
        lines_out.append(
            "\t".join(
                [
                    str(lines),
                    str(int(back_to_back)),
                    str(combo),
                    str(int(perfect_clear)),
                    str(expected),
                ]
            )
        )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines_out) + "\n", encoding="utf-8")
    return {"総数": len(rows), "差分": len(diffs), "Mini": len(mini_rows)}


# {
#   "責務": { "main": "攻撃量の期待値データを生成し、件数を表示する" },
#   "処理": ["出力先を引数または既定値から決める", "全組み合わせを作る", "データファイルを書き出す", "件数を表示する"],
#   "引数": { "argv[1]": "出力先のパス（省略時は既定値）" },
#   "戻り値": { "exit_code": "成功時 0" },
#   "副作用": { "出力先": "データファイルを上書きする" },
#   "エラー": {},
#   "補足": ["実行はリポジトリのルートから行う"]
# }
def main(argv: list[str]) -> int:
    output = Path(argv[1]) if len(argv) > 1 else REPO_ROOT / DEFAULT_OUTPUT
    rows = make_rows()
    mini_rows = make_mini_rows()
    counts = write_golden(output, rows, mini_rows)
    matched = counts["総数"] - counts["差分"]
    print(
        f"総数: {counts['総数']}, 一致: {matched}, 差分: {counts['差分']}, Mini: {counts['Mini']}"
    )
    print(f"出力: {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
