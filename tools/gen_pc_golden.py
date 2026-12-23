"""旧版 Python の Perfect Clear 準備度を呼び、C++ 実装との照合用の期待値を出力する。

生成コマンド:
    python3 tools/gen_pc_golden.py > tests_cpp/data/pc_golden.txt
"""

import random
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "src"))

from tetris.cpu.visible_perfect_clear_readiness import (  # noqa: E402
    VisiblePerfectClearReadinessEvaluator,
)

SEED = 20261224
WIDTH = 10
HEIGHT = 20
COUNT = 200
MAX_COMPLETION_PIECES = 3
MAX_TARGET_ROWS = 4


TETROMINO_BASES = (
    ((0, 0), (1, 0), (2, 0), (1, 1)),  # T
    ((0, 0), (1, 0), (2, 0), (0, 1)),  # L
    ((0, 0), (1, 0), (2, 0), (2, 1)),  # J
    ((0, 0), (1, 0), (1, 1), (2, 1)),  # Z
    ((1, 0), (2, 0), (0, 1), (1, 1)),  # S
    ((0, 0), (1, 0), (2, 0), (3, 0)),  # I
    ((0, 0), (1, 0), (0, 1), (1, 1)),  # O
)


# {
#   責務: [テトロミノの全回転形を、原点を左上に揃えた座標の集合として返す]
#   処理: [1: 基本形を受け取る 2: 90度ずつ回転して形を集める 3: 各形を最小座標が0になるよう正規化する 4: 重複を除いて返す]
#   引数: {
#     "base": "基本形のセル座標の列"
#   }
#   戻り値: [正規化済みの回転形の列（重複なし）]
#   副作用: [なし]
#   エラー: [なし]
#   補足: [O 型は1種類、I 型は2種類になる]
# }
def rotations(base: tuple[tuple[int, int], ...]) -> list[tuple[tuple[int, int], ...]]:
    forms: list[tuple[tuple[int, int], ...]] = []
    current = base
    for _ in range(4):
        min_x = min(x for x, _ in current)
        min_y = min(y for _, y in current)
        normalized = tuple(sorted((x - min_x, y - min_y) for x, y in current))
        if normalized not in forms:
            forms.append(normalized)
        current = tuple((-y, x) for x, y in current)
    return forms


ALL_SHAPES = tuple(form for base in TETROMINO_BASES for form in rotations(base))


# {
#   責務: [満杯の下段から仮想ミノ相当のセルを取り除いた盤面を作る（PC 成立の盤面を作りやすくする）]
#   処理: [1: 下から1〜4行を満杯にする 2: 1〜3個のテトロミノを、まだ残っているセルに重ならない位置へ置き、そのセルを取り除く 3: 置けなければ作り直す 4: 残りを返す]
#   引数: {
#     "rng": "random.Random のインスタンス（固定シードで生成する）"
#   }
#   戻り値: [占有セル (x, y) のリスト。行は完成していない]
#   副作用: [rng の内部状態を進める]
#   エラー: [なし]
#   補足: [取り除くセルは必ず満杯行の中から選ぶため、取り除いた行は完成しない]
# }
def make_tiled_board(rng: random.Random) -> list[tuple[int, int]]:
    while True:
        rows = rng.randint(1, 4)
        top = HEIGHT - rows
        remaining = {(x, y) for y in range(top, HEIGHT) for x in range(WIDTH)}
        pieces = rng.randint(1, 3)
        removed_ok = True
        for _ in range(pieces):
            placed = False
            for _attempt in range(50):
                shape = rng.choice(ALL_SHAPES)
                origin_x = rng.randrange(WIDTH)
                origin_y = rng.randrange(top, HEIGHT)
                cells = [(origin_x + x, origin_y + y) for x, y in shape]
                if all(cell in remaining for cell in cells):
                    remaining -= set(cells)
                    placed = True
                    break
            if not placed:
                removed_ok = False
                break
        if removed_ok and all(
            sum(1 for x in range(WIDTH) if (x, y) in remaining) < WIDTH
            for y in range(top, HEIGHT)
        ):
            return sorted(remaining, key=lambda cell: (cell[1], cell[0]))


# {
#   責務: [盤面を1件ランダムに作る。半分は取り除き型、残りは一様ランダム型で、PC 成立と不成立の両方を含める]
#   処理: [1: 乱数で取り除き型か一様型かを選ぶ 2: 取り除き型なら make_tiled_board を呼ぶ 3: 一様型なら下から1〜6行の充填率ランダムの盤面を作る 4: 満杯行は1セル空けて完成させない 5: 空の盤面にならないよう最低1セルを置く 6: 座標を並べて返す]
#   引数: {
#     "rng": "random.Random のインスタンス（固定シードで生成する）"
#   }
#   戻り値: [占有セル (x, y) のリスト。y は下端が HEIGHT - 1]
#   副作用: [rng の内部状態を進める]
#   エラー: [なし]
#   補足: [取り除き型の盤面は、その後 0 から 1 セル単位で崩して不成立の境界例も作る]
# }
def make_board(rng: random.Random) -> list[tuple[int, int]]:
    if rng.random() < 0.5:
        cells = set(make_tiled_board(rng))
        if rng.random() < 0.4 and cells:
            cells.discard(rng.choice(sorted(cells)))
        elif rng.random() < 0.4:
            top = HEIGHT - 4
            free = [
                (x, y)
                for y in range(top, HEIGHT)
                for x in range(WIDTH)
                if (x, y) not in cells
                and sum(1 for cx, cy in cells if cy == y) < WIDTH - 1
            ]
            if free:
                cells.add(rng.choice(free))
        return sorted(cells, key=lambda cell: (cell[1], cell[0]))

    occupied_rows = rng.randint(1, 6)
    density = rng.uniform(0.3, 0.9)
    cells_list: list[tuple[int, int]] = []
    for y in range(HEIGHT - occupied_rows, HEIGHT):
        row = [(x, y) for x in range(WIDTH) if rng.random() < density]
        if len(row) == WIDTH:
            row.pop(rng.randrange(WIDTH))
        cells_list.extend(row)
    if not cells_list:
        cells_list.append((rng.randrange(WIDTH), HEIGHT - 1))
    return sorted(cells_list, key=lambda cell: (cell[1], cell[0]))


# {
#   責務: [固定シードの盤面を旧版で評価し、期待値の行を出力する]
#   処理: [1: ヘッダの # 行を出力する 2: 盤面を COUNT 件作る 3: 旧版の既定値で score を呼ぶ 4: "x,y" をセミコロン区切りにして、タブと結果を続けて出力する]
#   引数: {}
#   戻り値: [なし。標準出力に書き出す]
#   副作用: [標準出力へ書き込む]
#   エラー: [旧版の import が失敗した場合はその例外をそのまま送出する]
#   補足: [既定値は旧版の既定値 max_completion_pieces=3, max_target_rows=4 を使う]
# }
def main() -> None:
    evaluator = VisiblePerfectClearReadinessEvaluator(
        max_completion_pieces=MAX_COMPLETION_PIECES,
        max_target_rows=MAX_TARGET_ROWS,
    )
    rng = random.Random(SEED)
    print(
        "# 生成: python3 tools/gen_pc_golden.py > tests_cpp/data/pc_golden.txt"
    )
    print(
        f"# seed={SEED} width={WIDTH} height={HEIGHT} count={COUNT} "
        f"max_completion_pieces={MAX_COMPLETION_PIECES} "
        f"max_target_rows={MAX_TARGET_ROWS}"
    )
    for _ in range(COUNT):
        cells = make_board(rng)
        result = evaluator.score(frozenset(cells), WIDTH, HEIGHT)
        encoded = ";".join(f"{x},{y}" for x, y in cells)
        print(f"{encoded}\t{result}")


if __name__ == "__main__":
    main()
