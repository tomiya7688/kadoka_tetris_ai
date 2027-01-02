#!/usr/bin/env python3
"""作業在庫（.claude/cloud-rules/WORK_STOCK.md）の状態を数え、未着手・進行中の件数が 8 件未満なら終了コード 1 を返す。

使い方:
  python3 tools/work_stock.py            # 件数を表示し、8 件未満なら終了コード 1
  python3 tools/work_stock.py --minimum 8

処理: 表の行を読み、「状態」列の語（未着手・完了・取消）で数える。括弧付きの「未着手（...）」は未着手として数える。
語彙外の語は数えず、find_unknown_states で検出対象として取り出せる。既定の実行は語彙外の行ごとに警告を標準エラーへ出す（終了コードは変えない）。
"""

from __future__ import annotations

import argparse
import pathlib
import sys

# 在庫表の既定の場所（リポジトリルートからの相対パス）
STOCK_PATH = pathlib.Path(".claude/cloud-rules/WORK_STOCK.md")

# 在庫表の状態語彙。語の定義はこの 1 箇所だけに置く。
STATE_TODO = "未着手"
STATE_DONE = "完了"
STATE_CANCELLED = "取消"
STATE_VOCABULARY = (STATE_TODO, STATE_DONE, STATE_CANCELLED)
# 既存の表との互換のために受け入れる語（語彙には含めず、在庫には数える）
STATE_IN_PROGRESS = "進行中"
LEGACY_STATES = (STATE_IN_PROGRESS,)
# 在庫として数える状態
OPEN_STATES = (STATE_TODO, STATE_IN_PROGRESS)
# 状態の語の直後に補足を括弧で添える書き方（全角・半角）
NOTE_OPENERS = ("（", "(")


# {
#   "責務": ["iter_stock_rows: 在庫表の本文から、在庫の行の ID と状態列を取り出す"],
#   "処理": ["表の行を読み、ID 列が S で始まり数字が続く行について、ID と状態列の組を行順に集める"],
#   "引数": ["text: 在庫表の本文"],
#   "戻り値": ["(ID, 状態列) の組の一覧。行順"],
#   "副作用": ["なし"],
#   "エラー": ["なし（表が無ければ空の一覧）"]
# }
def iter_stock_rows(text: str) -> list[tuple[str, str]]:
    """
    責務: 在庫表の本文から、在庫の行の ID と状態列を取り出す。
    引数: text は在庫表の本文。
    戻り値: (ID, 状態列) の組の一覧。行順。
    副作用: なし。
    エラー: なし（表が無ければ空の一覧）。
    """
    rows: list[tuple[str, str]] = []
    for line in text.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        # 在庫表の行は、ID 列が S で始まり、状態列を持つ
        if len(cells) >= 3 and cells[0].startswith("S") and cells[0][1:].isdigit():
            rows.append((cells[0], cells[2]))
    return rows


# {
#   "責務": ["state_word: 状態列の文字列から、語彙の語を取り出す。括弧付きの補足は語に含めない"],
#   "処理": ["語と完全一致する、または語の直後に全角か半角の括弧が続くものを語として返す。どれにも当たらなければ None を返す"],
#   "引数": ["cell: 状態列の文字列（前後の空白は除去済み）"],
#   "戻り値": ["語彙または互換語の文字列。当たらなければ None"],
#   "副作用": ["なし"],
#   "エラー": ["なし"]
# }
def state_word(cell: str) -> str | None:
    """
    責務: 状態列の文字列から、語彙の語を取り出す。括弧付きの補足は語に含めない。
    引数: cell は状態列の文字列（前後の空白は除去済み）。
    戻り値: 語彙または互換語。当たらなければ None。
    副作用: なし。
    エラー: なし。
    """
    for word in STATE_VOCABULARY + LEGACY_STATES:
        if cell == word or any(cell.startswith(word + opener) for opener in NOTE_OPENERS):
            return word
    return None


# {
#   "責務": ["count_open_items: 在庫表の本文から、未着手・進行中の行の件数を数える"],
#   "処理": ["iter_stock_rows で行を取り、状態列の語が OPEN_STATES に入るものを数える"],
#   "引数": ["text: 在庫表の本文"],
#   "戻り値": ["未着手・進行中の行数"],
#   "副作用": ["なし"],
#   "エラー": ["なし（表が無ければ 0）"]
# }
def count_open_items(text: str) -> int:
    """
    責務: 在庫表の本文から、未着手・進行中の行の件数を数える。
    引数: text は在庫表の本文。
    戻り値: 未着手・進行中の行数。
    副作用: なし。
    エラー: なし（表が無ければ 0）。
    """
    return sum(1 for _, cell in iter_stock_rows(text) if state_word(cell) in OPEN_STATES)


# {
#   "責務": ["count_done_items: 在庫表の本文から、状態が完了の行の件数を数える"],
#   "処理": ["iter_stock_rows で行を取り、状態列の語が完了のものを数える。完了（...）も完了として数える"],
#   "引数": ["text: 在庫表の本文"],
#   "戻り値": ["完了の行数"],
#   "副作用": ["なし"],
#   "エラー": ["なし（表が無ければ 0）"]
# }
def count_done_items(text: str) -> int:
    """
    責務: 在庫表の本文から、状態が完了の行の件数を数える。
    引数: text は在庫表の本文。
    戻り値: 完了の行数。
    副作用: なし。
    エラー: なし（表が無ければ 0）。
    """
    return sum(1 for _, cell in iter_stock_rows(text) if state_word(cell) == STATE_DONE)


# {
#   "責務": ["count_cancelled_items: 在庫表の本文から、状態が取消の行の件数を数える"],
#   "処理": ["iter_stock_rows で行を取り、状態列の語が取消のものを数える。取消（...）も取消として数える"],
#   "引数": ["text: 在庫表の本文"],
#   "戻り値": ["取消の行数"],
#   "副作用": ["なし"],
#   "エラー": ["なし（表が無ければ 0）"]
# }
def count_cancelled_items(text: str) -> int:
    """
    責務: 在庫表の本文から、状態が取消の行の件数を数える。
    引数: text は在庫表の本文。
    戻り値: 取消の行数。
    副作用: なし。
    エラー: なし（表が無ければ 0）。
    """
    return sum(1 for _, cell in iter_stock_rows(text) if state_word(cell) == STATE_CANCELLED)


# {
#   "責務": ["find_unknown_states: 在庫表の行のうち、状態列が語彙外の語のものを報告できる形で取り出す"],
#   "処理": ["iter_stock_rows で行を取り、state_word が None になる行の ID と状態列の組を集める。件数には含めない"],
#   "引数": ["text: 在庫表の本文"],
#   "戻り値": ["(ID, 状態列) の組の一覧。行順。語彙外が無ければ空の一覧"],
#   "副作用": ["なし"],
#   "エラー": ["なし（表が無ければ空の一覧）"]
# }
def find_unknown_states(text: str) -> list[tuple[str, str]]:
    """
    責務: 在庫表の行のうち、状態列が語彙外の語のものを報告できる形で取り出す。
    引数: text は在庫表の本文。
    戻り値: (ID, 状態列) の組の一覧。行順。語彙外が無ければ空の一覧。
    副作用: なし。件数には含めない。
    エラー: なし（表が無ければ空の一覧）。
    """
    return [(sid, cell) for sid, cell in iter_stock_rows(text) if state_word(cell) is None]


# {
#   "責務": ["unknown_state_warnings: 語彙外の状態の行ごとに、表示用の警告の 1 行を作る"],
#   "処理": ["find_unknown_states の組ごとに、ID と状態列と語彙を含む 1 行の文字列を行順に作る。語彙外が無ければ空の一覧"],
#   "引数": ["text: 在庫表の本文"],
#   "戻り値": ["警告の行の一覧。行順。語彙外が無ければ空の一覧"],
#   "副作用": ["なし"],
#   "エラー": ["なし（表が無ければ空の一覧）"]
# }
def unknown_state_warnings(text: str) -> list[str]:
    """
    責務: 語彙外の状態の行ごとに、表示用の警告の 1 行を作る。
    引数: text は在庫表の本文。
    戻り値: 警告の行の一覧。行順。語彙外が無ければ空の一覧。
    副作用: なし。
    エラー: なし（表が無ければ空の一覧）。
    """
    vocabulary = "・".join(STATE_VOCABULARY)
    return [
        f"警告: 語彙外の状態 {sid}「{cell}」（件数に含めていません。語彙: {vocabulary}）"
        for sid, cell in find_unknown_states(text)
    ]


# {
#   "責務": ["main: 在庫の件数を表示し、未着手・進行中が下限に満たなければ失敗を返す"],
#   "処理": ["在庫表を読み、未着手・進行中・完了・取消の件数を表示する。未着手・進行中が下限未満なら 1 を返す"],
#   "引数": ["なし（--minimum で下限を指定する。既定 8）"],
#   "戻り値": ["下限以上なら 0、未満なら 1。在庫表が無ければ 2"],
#   "副作用": ["標準出力に件数を書く。下限未満のとき標準エラーに補充の案内を書く"],
#   "エラー": ["在庫表が無ければ終了コード 2"]
# }
def main() -> int:
    """
    責務: 在庫の件数を表示し、下限に満たなければ失敗を返す。
    引数: --minimum で下限を指定する（既定 8）。
    戻り値: 下限以上なら 0、未満なら 1。
    副作用: 標準出力に件数を書く。
    エラー: 在庫表が無ければ終了コード 2。
    """
    parser = argparse.ArgumentParser()
    parser.add_argument("--minimum", type=int, default=8)
    args = parser.parse_args()
    if not STOCK_PATH.exists():
        print(f"在庫表がありません: {STOCK_PATH}", file=sys.stderr)
        return 2
    text = STOCK_PATH.read_text(encoding="utf-8")
    count = count_open_items(text)
    print(f"未着手・進行中の在庫: {count} 件（下限 {args.minimum} 件）")
    print(f"完了した行: {count_done_items(text)} 件")
    print(f"取消した行: {count_cancelled_items(text)} 件")
    for warning in unknown_state_warnings(text):
        print(warning, file=sys.stderr)
    if count < args.minimum:
        print(
            "在庫が下限に届きません。在庫表に単位を補充してから終えてください。",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
