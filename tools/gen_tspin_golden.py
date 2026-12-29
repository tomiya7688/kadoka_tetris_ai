"""Generate golden expected values for the C++ T-Spin readiness port from the legacy Python evaluator."""

from __future__ import annotations

import random
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SRC_DIR = REPO_ROOT / "src"
if str(SRC_DIR) not in sys.path:
    sys.path.insert(0, str(SRC_DIR))

from tetris.cpu.visible_t_spin_readiness import VisibleTSpinReadinessEvaluator  # noqa: E402

SEED = 20261223
WIDTH = 10
HEIGHT = 20
BOARD_COUNT = 300
FILL_ROWS = 12
DENSITY_MIN = 0.2
DENSITY_MAX = 0.6
WELL_RATIO = 0.9
WELL_FILL_PROB = 0.97
WELL_OVERHANG_PROB = 0.8
COMMAND = "python3 tools/gen_tspin_golden.py tests_cpp/data/tspin_golden.txt"


# {
#   責務: [make_random_board: 乱数盤面を1枚作る（下の方にランダムに置く）]
#   処理: [
#     "占有率を 20%〜60% の範囲で1盤面ごとに決める",
#     "下の FILL_ROWS 行だけに、その占有率でセルを置く",
#     "完成行になった行は1セルだけ空ける（行を完成させない）",
#     "座標を (x, y) の昇順に並べて返す"
#   ]
#   引数: {"rng": "乱数生成器（シード固定）"}
#   戻り値: {"cells": "占有セル (x, y) のリスト。y は上端が 0"}
#   副作用: {"rng": "乱数の状態を進める"}
#   補足: ["y は旧版と同じく上端を 0 とする座標系"]
# }
def make_random_board(rng: random.Random) -> list[tuple[int, int]]:
    # 盤面ごとの占有率を決める
    density = rng.uniform(DENSITY_MIN, DENSITY_MAX)
    cells: set[tuple[int, int]] = set()
    for y in range(HEIGHT - FILL_ROWS, HEIGHT):
        row = {x for x in range(WIDTH) if rng.random() < density}
        # 完成行を作らないため、満杯の行は1セル空ける
        if len(row) == WIDTH:
            row.discard(rng.randrange(WIDTH))
        cells.update((x, y) for x in row)
    return sorted(cells, key=lambda cell: (cell[1], cell[0]))


# {
#   責務: [make_well_board: T のスピン準備（溝・横棒の受け・張り出し）を直接作った溝つき盤面を1枚作る]
#   処理: [
#     "溝の列 w（両脇に横棒の幅を取るため 1〜WIDTH-2）と深さ d（1〜3行）を乱数で決める",
#     "溝の上段（横棒の行）は溝の両脇 w-1, w, w+1 だけ空け、それ以外を埋める（満杯にしない）",
#     "溝の行より下は溝の列だけ空け、両脇は必ず埋め、他は高い確率で埋める",
#     "WELL_OVERHANG_PROB の確率で、横棒の上の段に片側の張り出しを1セル置く（T の3隅の1つ）",
#     "満杯の行は1セルだけ空ける（行を完成させない）",
#     "座標を (x, y) の昇順に並べて返す"
#   ]
#   引数: {"rng": "乱数生成器（シード固定）"}
#   戻り値: {"cells": "占有セル (x, y) のリスト。y は上端が 0"}
#   副作用: {"rng": "乱数の状態を進める"}
#   補足: [
#     "横棒の行の空きは w-1..w+1 の3セルで、T の横棒がそこへ入る形",
#     "溝の列の stub は溝の最上段に入り、横棒の両脇の上に乗って止まる",
#     "張り出しが無い盤面は3隅が揃わず、0 件の期待値も含む"
#   ]
# }
def make_well_board(rng: random.Random) -> list[tuple[int, int]]:
    well_x = rng.randrange(1, WIDTH - 1)
    depth = rng.randint(1, 3)
    well_top = HEIGHT - depth
    bar_y = well_top - 1
    cells: set[tuple[int, int]] = set()
    # 溝より下の行は、溝の列を空け、両脇は必ず埋める
    for y in range(well_top, HEIGHT):
        for x in range(WIDTH):
            if x == well_x:
                continue
            if abs(x - well_x) == 1 or rng.random() < WELL_FILL_PROB:
                cells.add((x, y))
    # 横棒の行は、溝の両脇の3セルだけ空ける
    for x in range(WIDTH):
        if abs(x - well_x) > 1:
            cells.add((x, bar_y))
    # 横棒の上の段に、片側の張り出しを確率的に置く（T の3隅の1つ）
    if rng.random() < WELL_OVERHANG_PROB:
        cells.add((well_x + rng.choice((-1, 1)), bar_y - 1))
    # 完成行を作らないため、満杯の行は1セルだけ空ける
    for y in range(HEIGHT):
        if sum((x, y) in cells for x in range(WIDTH)) == WIDTH:
            cells.discard((rng.randrange(WIDTH), y))
    return sorted(cells, key=lambda cell: (cell[1], cell[0]))


# {
#   責務: [make_board: 溝つき盤面とランダム盤面を WELL_RATIO の割合で作る]
#   処理: [
#     "乱数で盤面の種類を決める（WELL_RATIO の確率で溝つき盤面）",
#     "選んだ生成関数で1盤面を作って返す"
#   ]
#   引数: {"rng": "乱数生成器（シード固定）"}
#   戻り値: {"cells": "占有セル (x, y) のリスト。y は上端が 0"}
#   副作用: {"rng": "乱数の状態を進める"}
#   補足: ["種類の選択も同じ乱数生成器で行うため、シードだけで全件が決まる"]
# }
def make_board(rng: random.Random) -> list[tuple[int, int]]:
    if rng.random() < WELL_RATIO:
        return make_well_board(rng)
    return make_random_board(rng)


# {
#   責務: [main: 乱数盤面を作り、旧版の best_attack の結果をタブ区切りで出力する]
#   処理: [
#     "シードを固定した乱数生成器で盤面を BOARD_COUNT 件作る",
#     "各盤面を旧版 VisibleTSpinReadinessEvaluator.best_attack で評価する",
#     "ヘッダ（生成コマンドとシード）を書いた後、1盤面を1行で出力する"
#   ]
#   引数: {"argv[1]": "出力先ファイルのパス（省略時は標準出力）"}
#   戻り値: {"exit_code": "正常終了は0"}
#   副作用: {"出力先": "指定パスへ書き込む（既存内容は上書き）"}
#   補足: ["行形式は 'x,y;x,y;...<TAB>結果' で、盤面が空なら左側は空文字"]
# }
def main() -> int:
    rng = random.Random(SEED)
    evaluator = VisibleTSpinReadinessEvaluator()
    lines = [
        "# T-Spin 準備度の期待値データ（旧版 VisibleTSpinReadinessEvaluator.best_attack の出力）",
        f"# 生成コマンド: {COMMAND}",
        f"# シード: {SEED}, 幅: {WIDTH}, 高さ: {HEIGHT}, 件数: {BOARD_COUNT}",
        "# 形式: 占有セル 'x,y' を ';' 区切り<TAB>best_attack の結果",
    ]
    for _ in range(BOARD_COUNT):
        cells = make_board(rng)
        attack = evaluator.best_attack(frozenset(cells), WIDTH, HEIGHT)
        cell_text = ";".join(f"{x},{y}" for x, y in cells)
        lines.append(f"{cell_text}\t{attack}")
    text = "\n".join(lines) + "\n"

    if len(sys.argv) > 1:
        out_path = Path(sys.argv[1])
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_text(text, encoding="utf-8")
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
