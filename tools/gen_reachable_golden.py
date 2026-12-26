"""旧版 Python の到達可能配置の列挙を呼び、C++ 実装との照合用の期待値を出力する。

座標は C++ 側と同じ（隠し行を含む。y=0 が隠し行の上端）。旧版の可視座標の y に HIDDEN_ROWS を加えて写す。
出発点は x=3、y=SPAWN_Y_CPP（=2）。
旧版の列挙は代表化せず、候補の最終セル集合（消去なし、重複を除いたもの）の集合を期待値とする。
旧版の生の候補数は、ヘッダの合計として残す（比較の対象にはしない）。

出力は1盤面1行で、タブ区切りの4項目を持つ。
    種類 \t 盤面のセル \t 旧版のセル集合の数 \t 旧版の各セル集合（セルは x,y を ; で区切り、集合は | で区切る）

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
HIDDEN_ROWS = 2  # C++ 側の隠し行数。旧版の y に加えて C++ の座標へ写す。
SPAWN_Y_CPP = SPAWN_Y + HIDDEN_ROWS  # C++ 座標での出発点の行。2 になる。
FILL_TOP = 12  # この行以下に乱数で占有を置く。旧版の可視座標。
FILL_RATE = 0.45  # 1セルを占有する確率。


# {
#   責務: [_RecordingPlanner: 旧版の列挙を、消去なしのセル集合を残す形で呼べるようにする]
#   処理: [旧版の _clear_full_rows を恒等にする。列挙の探索と鍵は変えず、結果の cells を消去前の (固定セル + ミノ) にする]
#   引数: [なし]
#   戻り値: [なし]
#   副作用: [なし。旧版の探索コードは編集しない]
#   補足: [旧版の列挙は消去後のセルを返すため、最終セル集合を得る目的でのみ差し替える]
# }
class _RecordingPlanner(VisiblePlacementPlanner):
    def _clear_full_rows(self, cells, width, height):
        return cells, 0


# {
#   責務: [make_board: 下の方に乱数で占有セルを置いた盤面を作る（旧版の可視座標）]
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
#   責務: [to_cpp: 旧版の可視座標のセル集合を C++ 座標（隠し行を含む）へ写す]
#   処理: [各セルの y に HIDDEN_ROWS を加える]
#   引数: [cells: 旧版の可視座標 (x, y) の集合]
#   戻り値: [C++ 座標の (x, y) の集合]
#   副作用: [なし]
# }
def to_cpp(cells):
    return frozenset((x, y + HIDDEN_ROWS) for x, y in cells)


# {
#   責務: [cell_set_key: セル集合を整列のための鍵へ変換する]
#   処理: [各セルを (y, x) の組にして昇順に並べた組を返す]
#   引数: [cells: セル (x, y) の集合]
#   戻り値: [(y, x) の昇順の組]
#   副作用: [なし]
# }
def cell_set_key(cells):
    return tuple(sorted((y, x) for x, y in cells))


# {
#   責務: [enumerate_reference: 旧版の列挙を呼び、最終セル集合の一覧（代表化なし）と生の候補数を返す]
#   処理: [1: 旧版の列挙を消去なしで呼ぶ 2: 消去なしの列挙件数が通常の列挙と一致することを確認する 3: 各候補の消去前の最終セルから盤面を引いてミノのセル集合を求める 4: 重複を除き、C++ 座標へ写して整列する]
#   引数: [kind: ピース種類 board: 占有セルの集合（旧版の可視座標）]
#   戻り値: [(セル集合の一覧, 旧版の生の候補数) の組。セル集合は C++ 座標で、重複を除いて整列済み]
#   副作用: [なし]
#   エラー: [旧版の列挙と件数が一致しなければ RuntimeError を送出する]
#   補足: [同じセル集合を持つ候補が複数あってもセル集合は1つにまとめる。生の件数は比較せず、情報として返す]
# }
def enumerate_reference(kind, board):
    plain = VisiblePlacementPlanner(spawn_y=SPAWN_Y)
    recording = _RecordingPlanner(spawn_y=SPAWN_Y)
    plain_results = plain._reachable_placements(board, kind, WIDTH, HEIGHT)
    results = recording._reachable_placements(board, kind, WIDTH, HEIGHT)
    if len(plain_results) != len(results):
        raise RuntimeError("旧版の列挙件数が消去なしの列挙と一致しない")

    cell_sets = {to_cpp(result.cells - board) for result in results}
    return sorted(cell_sets, key=cell_set_key), len(results)


# {
#   責務: [format_cells: セル集合を行の表現へ変換する]
#   処理: [y、xの昇順に並べ、x,y を ; で連結する]
#   引数: [cells: セル (x, y) の集合]
#   戻り値: [x,y;x,y の文字列。空なら空文字列]
#   副作用: [なし]
# }
def format_cells(cells):
    return ";".join(f"{x},{y}" for y, x in cell_set_key(cells))


# {
#   責務: [format_cell_sets: セル集合の一覧を行の表現へ変換する]
#   処理: [各セル集合を format_cells で文字列にし、| で連結する]
#   引数: [cell_sets: セル集合の一覧]
#   戻り値: [集合ごとの文字列を | で連結した文字列。空なら空文字列]
#   副作用: [なし]
# }
def format_cell_sets(cell_sets):
    return "|".join(format_cells(cells) for cells in cell_sets)


# {
#   責務: [main: 固定シードの盤面ごとに旧版の到達可能配置のセル集合を出力する]
#   処理: [1: シードから乱数生成器を作る 2: 各ピース種類について盤面を作り、セル集合と生の候補数を求める 3: 旧版の生の候補数の合計をヘッダに残し、1盤面1行で標準出力へ書く 4: 件数の要約を標準エラーへ書く]
#   引数: [なし]
#   戻り値: [終了コード 0]
#   副作用: [標準出力と標準エラーへ書く]
# }
def main():
    rng = random.Random(SEED)
    rows = []
    raw_total = 0
    set_total = 0
    for kind in PieceType:
        for _ in range(BOARDS_PER_PIECE):
            board = make_board(rng)
            cell_sets, raw_count = enumerate_reference(kind, board)
            raw_total += raw_count
            set_total += len(cell_sets)
            rows.append(
                f"{kind.value}\t{format_cells(to_cpp(board))}"
                f"\t{len(cell_sets)}\t{format_cell_sets(cell_sets)}"
            )

    print(
        f"# 生成: python3 tools/gen_reachable_golden.py > tests_cpp/data/reachable_golden.txt"
        f" seed={SEED} width={WIDTH} height={HEIGHT} boards_per_piece={BOARDS_PER_PIECE}"
        f" spawn_x={SPAWN_X} spawn_y={SPAWN_Y_CPP} hidden_rows={HIDDEN_ROWS}"
        f" 旧版の生候補合計={raw_total} 旧版のセル集合合計={set_total}"
    )
    for row in rows:
        print(row)
    print(
        f"生成: 行数={len(rows)} 旧版の生候補合計={raw_total} 旧版のセル集合合計={set_total}",
        file=sys.stderr,
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
