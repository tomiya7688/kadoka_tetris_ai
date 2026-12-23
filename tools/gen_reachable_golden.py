"""旧版 Python の到達可能配置の列挙を呼び、C++ 実装との照合用の期待値を出力する。

座標は旧版の可視盤面座標（x は左端0、y は可視の上端を0とし、隠し行は y < 0）。
出発点は x=3、y=0。候補は同じ最終セル集合ごとに (x, y, rotation) の最小のものを残す
（C++ 側の enumerate_reachable_placements と同じ代表化規則）。

生成コマンド:
    python3 tools/gen_reachable_golden.py > tests_cpp/data/reachable_golden.txt
"""

import random
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO_ROOT / "src"))

from tetris.core import PieceType  # noqa: E402
from tetris.cpu.visible_placement_planner import VisiblePlacementPlanner  # noqa: E402

SEED = 20261225
WIDTH = 10
HEIGHT = 20
BOARDS_PER_PIECE = 40
SPAWN_X = (WIDTH - 4) // 2  # 旧版の出発点の列。3 になる。
SPAWN_Y = 0  # 旧版の座標での出発点の行（可視の上端）。
FILL_TOP = 12  # この行以下に乱数で占有を置く。
FILL_RATE = 0.45  # 1セルを占有する確率。


# {
#   責務: [_RecordingPlanner: 旧版の列挙を、消去なしのセル集合を残す形で呼べるようにする]
#   処理: [旧版の _clear_full_rows を恒等にする。列挙の探索と鍵は変えず、結果の cells を消去前の (固定セル + ミノ) にする]
#   引数: [なし]
#   戻り値: [なし]
#   副作用: [なし。旧版の探索コードは編集しない]
#   補足: [旧版の列挙は消去後のセルを返すため、同じ最終セル集合の代表化に必要な消去前の集合を得る目的でのみ差し替える]
# }
class _RecordingPlanner(VisiblePlacementPlanner):
    def _clear_full_rows(self, cells, width, height):
        return cells, 0


# {
#   責務: [make_board: 下の方に乱数で占有セルを置いた盤面を作る]
#   処理: [1: FILL_TOP行から下の各行で、各列を確率FILL_RATEで占有する 2: 満杯になった行は乱数の1列を空けて満杯行を作らない]
#   引数: [rng: 乱数生成器]
#   戻り値: [占有セル (x, y) の集合]
#   副作用: [rngの状態を進める]
#   補足: [隠し行は常に空にする]
# }
def make_board(rng):
    cells = []
    for y in range(FILL_TOP, HEIGHT):
        row = [x for x in range(WIDTH) if rng.random() < FILL_RATE]
        if len(row) == WIDTH:
            row.pop(rng.randrange(WIDTH))
        cells.extend((x, y) for x in row)
    return frozenset(cells)


# {
#   責務: [enumerate_reference: 旧版の列挙を呼び、代表化済みの候補一覧を返す]
#   処理: [1: 旧版の列挙を消去なしで呼ぶ 2: 消去なしの列挙件数が通常の列挙と一致することを確認する 3: 各候補の消去前のミノのセルと (x, y, rotation) を求める 4: 同じセル集合ごとに最小の (x, y, rotation) を残す 5: 昇順に整列する]
#   引数: [kind: ピース種類 board: 占有セルの集合]
#   戻り値: [(x, y, rotation) の昇順の一覧]
#   副作用: [なし]
#   エラー: [旧版の列挙と件数が一致しなければ RuntimeError を送出する]
#   補足: [y は、消去前のミノのセルの最上行から回転形の最上行を引いて求める]
# }
def enumerate_reference(kind, board):
    plain = VisiblePlacementPlanner(spawn_y=SPAWN_Y)
    recording = _RecordingPlanner(spawn_y=SPAWN_Y)
    plain_results = plain._reachable_placements(board, kind, WIDTH, HEIGHT)
    results = recording._reachable_placements(board, kind, WIDTH, HEIGHT)
    if len(plain_results) != len(results):
        raise RuntimeError("旧版の列挙件数が消去なしの列挙と一致しない")

    best = {}
    for result in results:
        rotation = result.rotation
        piece_cells = result.cells - board
        shape = recording._piece_cells(kind, rotation)
        top_y = min(cell_y for _, cell_y in piece_cells)
        shape_top = min(local_y for _, local_y in shape)
        candidate = (result.x, top_y - shape_top, rotation)
        key = frozenset(piece_cells)
        if key not in best or candidate < best[key]:
            best[key] = candidate
    return sorted(best.values()), len(results)


# {
#   責務: [format_cells: 盤面の占有セルを行の表現へ変換する]
#   処理: [y、xの昇順に並べ、x,y を ; で連結する]
#   引数: [cells: 占有セルの集合]
#   戻り値: [x,y;x,y の文字列。空なら空文字列]
#   副作用: [なし]
# }
def format_cells(cells):
    return ";".join(f"{x},{y}" for y, x in sorted((y, x) for x, y in cells))


# {
#   責務: [format_candidates: 候補の一覧を行の表現へ変換する]
#   処理: [各候補を x,y,r にして ; で連結する]
#   引数: [candidates: (x, y, rotation) の一覧]
#   戻り値: [x,y,r;x,y,r の文字列]
#   副作用: [なし]
# }
def format_candidates(candidates):
    return ";".join(f"{x},{y},{rotation}" for x, y, rotation in candidates)


# {
#   責務: [main: 固定シードの盤面ごとに旧版の到達可能配置を出力する]
#   処理: [1: シードから乱数生成器を作る 2: 各ピース種類について盤面を作り、候補を求める 3: 1盤面1行で標準出力へ書く 4: 件数の要約を標準エラーへ書く]
#   引数: [なし]
#   戻り値: [終了コード 0]
#   副作用: [標準出力と標準エラーへ書く]
# }
def main():
    rng = random.Random(SEED)
    print(
        f"# 生成: python3 tools/gen_reachable_golden.py > tests_cpp/data/reachable_golden.txt"
        f" seed={SEED} width={WIDTH} height={HEIGHT} boards_per_piece={BOARDS_PER_PIECE}"
        f" spawn_x={SPAWN_X} spawn_y={SPAWN_Y}"
    )
    raw_total = 0
    line_total = 0
    for kind in PieceType:
        for _ in range(BOARDS_PER_PIECE):
            board = make_board(rng)
            candidates, raw_count = enumerate_reference(kind, board)
            raw_total += raw_count
            line_total += 1
            print(
                f"{kind.value} {format_cells(board)}\t{format_candidates(candidates)}"
            )
    print(
        f"生成: 行数={line_total} 旧版の生候補合計={raw_total}",
        file=sys.stderr,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
