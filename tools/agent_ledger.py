#!/usr/bin/env python3
"""サブエージェントの起動記録と、モデル比率の検査を行う。

使い方:
  python3 tools/agent_ledger.py record <haiku|sonnet|opus> <件数> <内容>
      起動前に実行する。1回の記録は1回の並列起動（同じメッセージで同時に起動する一式）に対応する。
      件数が8未満の記録は、内容（label）に「理由:」と届かない理由を書いた時だけ受け付ける（書かなければ終了コード1）。
      8件に届くまで依存しない単位を切り出せるなら、切り出してから起動する。
      sonnet/opus で比率が上限を超える場合は記録せず終了コード1にする。
  python3 tools/agent_ledger.py status
      累計と比率を表示する。sonnet が5%を超えていれば終了コード1。

記録ファイル: .claude/cloud-rules/agent_ledger.csv（追記のみ。消さない）
"""

import csv
import datetime
import pathlib
import sys

LEDGER = (
    pathlib.Path(__file__).resolve().parent.parent
    / ".claude"
    / "cloud-rules"
    / "agent_ledger.csv"
)
LIMITS = {"sonnet": 0.05, "opus": 0.0}  # opus は利用者が指示した場合だけ（上限0）
MIN_BATCH = 8  # 1回の並列起動の目安（8件未満は label に「理由:」が無ければ拒否する）
REASON_MARK = "理由:"  # 8件未満の記録に必要な、届かない理由の印
MODELS = {"haiku", "sonnet", "opus"}


def read_rows():
    """記録済みの行を読む。ファイルが無ければ空。"""
    if not LEDGER.exists():
        return []
    with LEDGER.open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


def totals(rows):
    """モデル別の件数と全体の件数を返す。"""
    counts = {m: 0 for m in MODELS}
    for r in rows:
        counts[r["model"]] += int(r["count"])
    return counts, sum(counts.values())


def record(model, count, label):
    """起動件数を追記する。比率の上限を超える場合は記録しない。"""
    if count < MIN_BATCH and (REASON_MARK not in label or not label.split(REASON_MARK, 1)[1].strip()):
        print(
            f"拒否: 並列起動が {count} 件で、目安の {MIN_BATCH} 件に届きません。内容に「{REASON_MARK} 届かない理由」を 1 行で書いてください。"
        )
        return 1
    rows = read_rows()
    counts, total = totals(rows)
    new_total = total + count
    new_count = counts[model] + count
    if model in LIMITS and new_total > 0 and new_count / new_total > LIMITS[model]:
        print(
            f"拒否: {model} を追加すると比率が {new_count / new_total:.1%} になり、上限 {LIMITS[model]:.0%} を超えます。haiku で起動してください。"
        )
        return 1
    new_file = not LEDGER.exists()
    with LEDGER.open("a", encoding="utf-8", newline="") as f:
        writer = csv.writer(f)
        if new_file:
            writer.writerow(["date", "model", "count", "label"])
        writer.writerow([datetime.date.today().isoformat(), model, count, label])
    print(
        f"記録しました: {model} {count}件（累計 {new_total}件、{model} {new_count}件、比率 {new_count / new_total:.1%}）"
    )
    return 0


def status():
    """累計と比率を表示し、上限超えがあれば非0を返す。"""
    counts, total = totals(read_rows())
    if total == 0:
        print("記録はまだありません。")
        return 0
    print(
        f"累計 {total}件: "
        + ", ".join(
            f"{m} {counts[m]}件 ({counts[m] / total:.1%})"
            for m in ("haiku", "sonnet", "opus")
        )
    )
    for model, limit in LIMITS.items():
        if counts[model] / total > limit:
            print(f"違反: {model} が上限 {limit:.0%} を超えています。")
            return 1
    return 0


def main(argv):
    """コマンドを解釈して実行する。"""
    if len(argv) >= 2 and argv[1] == "status":
        return status()
    if (
        len(argv) == 5
        and argv[1] == "record"
        and argv[2] in MODELS
        and argv[3].isdigit()
    ):
        return record(argv[2], int(argv[3]), argv[4])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
