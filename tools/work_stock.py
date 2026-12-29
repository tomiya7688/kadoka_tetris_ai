#!/usr/bin/env python3
"""作業在庫（.claude/cloud-rules/WORK_STOCK.md）の未着手・進行中の件数を数え、8 件未満なら終了コード 1 を返す。

使い方:
  python3 tools/work_stock.py            # 件数を表示し、8 件未満なら終了コード 1
  python3 tools/work_stock.py --minimum 8

処理: 表の行を読み、「状態」列が「未着手」または「進行中」の行を数える。
"""

import argparse
import pathlib
import sys

# 在庫表の既定の場所（リポジトリルートからの相対パス）
STOCK_PATH = pathlib.Path(".claude/cloud-rules/WORK_STOCK.md")
# 在庫として数える状態の一覧
OPEN_STATES = ("未着手", "進行中")


def count_open_items(text: str) -> int:
    """
    責務: 在庫表の本文から、未着手・進行中の行の件数を数える。
    引数: text は在庫表の本文。
    戻り値: 未着手・進行中の行数。
    副作用: なし。
    エラー: なし（表が無ければ 0）。
    """
    count = 0
    for line in text.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        # 在庫表の行は、ID 列が S で始まり、状態列を持つ
        if len(cells) >= 3 and cells[0].startswith("S") and cells[0][1:].isdigit():
            if cells[2] in OPEN_STATES:
                count += 1
    return count


# {
#   "責務": ["count_done_items: 在庫表の本文から、状態が「完了」で始まる行の件数を数える"],
#   "処理": ["表の行を読み、ID 列が S 始まりの行のうち状態列が「完了」で始まるものを数える"],
#   "引数": ["text: 在庫表の本文"],
#   "戻り値": ["完了の行数"],
#   "副作用": ["なし"],
#   "エラー": ["なし（表が無ければ 0）"]
# }
def count_done_items(text: str) -> int:
    """
    責務: 在庫表の本文から、状態が「完了」で始まる行の件数を数える。
    引数: text は在庫表の本文。
    戻り値: 完了の行数。
    副作用: なし。
    エラー: なし（表が無ければ 0）。
    """
    count = 0
    for line in text.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        # 在庫表の行は、ID 列が S で始まり、状態列を持つ
        if len(cells) >= 3 and cells[0].startswith("S") and cells[0][1:].isdigit():
            if cells[2].startswith("完了"):
                count += 1
    return count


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
    if count < args.minimum:
        print(
            "在庫が下限に届きません。在庫表に単位を補充してから終えてください。",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
