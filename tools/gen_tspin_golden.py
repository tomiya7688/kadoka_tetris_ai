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
COMMAND = "python3 tools/gen_tspin_golden.py tests_cpp/data/tspin_golden.txt"


# {
#   責務: [make_board: 乱数盤面を1枚作る]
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
def make_board(rng: random.Random) -> list[tuple[int, int]]:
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
