"""配布入口の切替計画の段階 0 の完了条件を、設計書から機械的に確かめるスクリプト（標準ライブラリのみ・外部通信なし）。

使い方: python3 tools/check_distribution_stage0.py [設計書のパス]
  省略時は docs/機能説明/配布入口の切替計画.md を対象にする。
機械判定する条件（設計書の段階 0 と「切替前に決めるべき事項」に書かれた条件だけ）:
  C1. 段階 0 の節があり、「完了条件」の行がある。
  C2. 「切替前に決めるべき事項」に番号 1〜10 の項目が、過不足なく順番どおりに 10 件ある。
  C3. 各項目が「決定済み」か「未確認のまま切替する」を明記している（未確認件数の上限は 0）。
人手で確認する項目（推測で判定しない。スクリプトは結果を出さない）:
  H1 10 件の決定内容が、利用者の判断として妥当であること。
  H2 「未確認のまま切替する」とした項目について、利用者の承認を得ていること。
  H3 決定内容が、本書と関連設計書に記録されていること。
  H4 段階 0 の変更がドキュメントだけで、コードに影響しないこと（git の差分を目視する）。
終了コード: 0=機械判定の条件をすべて満たす / 1=満たさない条件がある、または設計書が読めない。
"""

# モジュール: 段階 0 の完了条件を設計書から読み、機械判定と人手項目の一覧を表示するCLI。

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_DOC = ROOT / "docs" / "機能説明" / "配布入口の切替計画.md"
STAGE0_PREFIX = "### 段階 0"
DECIDE_PREFIX = "## 切替前に決めるべき事項"
ITEM_RE = re.compile(r"^(\d+)\. (.+)$")
HEADING_RE = re.compile(r"^(#+) ")
DECIDED = "決定済み"
ACCEPTED_UNCONFIRMED = "未確認のまま切替する"
ITEM_COUNT = 10
UNCONFIRMED_LIMIT = 0
MANUAL_ITEMS = [
    ("H1", "10 件の決定内容が、利用者の判断として妥当であること。"),
    ("H2", "「未確認のまま切替する」とした項目について、利用者の承認を得ていること。"),
    ("H3", "決定内容が、本書と関連設計書に記録されていること。"),
    (
        "H4",
        "段階 0 の変更がドキュメントだけで、コードに影響しないこと（git の差分を目視する）。",
    ),
]


# {"責務":{"section_body":"見出しで始まる節の本文行を取り出す"},
#  "処理":["見出し行を探す","次に現れる同じか上位レベルの見出しまでを集める"],
#  "引数":{"lines":"文書の行の配列","prefix":"見出し行の先頭（例: ### 段階 0）"},
#  "戻り値":{"body":"節の本文行の配列。見出しが無ければ None"}}
def section_body(lines, prefix):
    # 見出しの深さ（# の数）を求め、同じか浅い見出しで節を終える
    level = len(prefix) - len(prefix.lstrip("#"))
    start = None
    for i, line in enumerate(lines):
        if line.startswith(prefix):
            start = i + 1
            break
    if start is None:
        return None
    body = []
    for line in lines[start:]:
        m = HEADING_RE.match(line)
        if m and len(m.group(1)) <= level:
            break
        body.append(line)
    return body


# {"責務":{"parse_items":"切替前に決める項目を番号付きの行から取り出す"},
#  "処理":["番号付きの行だけを拾う","番号と本文の組にする"],
#  "引数":{"body":"「切替前に決めるべき事項」の本文行"},
#  "戻り値":{"items":"(番号, 本文) の配列（文書の順）"}}
def parse_items(body):
    items = []
    for line in body:
        m = ITEM_RE.match(line.strip())
        if m:
            items.append((int(m.group(1)), m.group(2)))
    return items


# {"責務":{"classify":"1件の項目が、決定済みか、未確認のまま切替するか、未確認かを判定する"},
#  "処理":["決定済みの明記を確認する","未確認のまま切替するの明記を確認する","どちらも無ければ未確認とする"],
#  "引数":{"text":"項目の本文"},
#  "戻り値":{"status":"decided / accepted / unconfirmed のいずれか"}}
def classify(text):
    # 決定済みを優先する（両方の語がある場合は決定済みとして数える）
    if DECIDED in text:
        return "decided"
    if ACCEPTED_UNCONFIRMED in text:
        return "accepted"
    return "unconfirmed"


# {"責務":{"evaluate":"段階 0 の機械判定の条件（C1〜C3）を評価する"},
#  "処理":["段階 0 の節の完了条件の行を確かめる（C1）","決める項目の件数と番号の並びを確かめる（C2）","各項目の状態を分類し、未確認件数の上限を確かめる（C3）"],
#  "引数":{"text":"設計書の全文"},
#  "戻り値":{"results":"(条件ID, 説明, 満たすか, 詳細) の配列","statuses":"項目番号から状態への辞書"}}
def evaluate(text):
    lines = text.splitlines()
    results = []
    statuses = {}

    # C1: 段階 0 の節に完了条件の行がある
    stage0 = section_body(lines, STAGE0_PREFIX)
    has_done = stage0 is not None and any(
        l.lstrip("- ").startswith("完了条件") for l in stage0
    )
    results.append(
        (
            "C1",
            "段階 0 の節に完了条件がある",
            has_done,
            "" if has_done else "段階 0 の節、または完了条件の行が見つかりません",
        )
    )

    # C2: 決める項目が番号 1〜10 で過不足なく並ぶ
    decide = section_body(lines, DECIDE_PREFIX)
    items = parse_items(decide) if decide is not None else []
    numbers = [n for n, _ in items]
    count_ok = numbers == list(range(1, ITEM_COUNT + 1))
    results.append(
        (
            "C2",
            f"切替前に決める項目が番号 1〜{ITEM_COUNT} の {ITEM_COUNT} 件ある",
            count_ok,
            f"検出 {len(items)} 件、番号 {numbers}"
            if not count_ok
            else f"{len(items)} 件",
        )
    )

    # C3: 各項目が決定済みか、未確認のまま切替すると明記されている（未確認件数の上限は 0）
    for n, text_item in items:
        statuses[n] = classify(text_item)
    unconfirmed = [n for n, s in statuses.items() if s == "unconfirmed"]
    c3_ok = count_ok and len(unconfirmed) <= UNCONFIRMED_LIMIT
    results.append(
        (
            "C3",
            f"各項目が決定済みか未確認のまま切替すると明記され、未確認件数が {UNCONFIRMED_LIMIT} 以下",
            c3_ok,
            f"未確認 {len(unconfirmed)} 件: 番号 {unconfirmed}",
        )
    )
    return results, statuses


# {"責務":{"render":"判定結果と人手の項目を表示用の文字列にまとめる"},
#  "処理":["満たす条件を並べる","満たさない条件を並べる","人手で確認する項目を並べる"],
#  "引数":{"results":"evaluate の判定結果","statuses":"項目番号から状態への辞書"},
#  "戻り値":{"report":"表示用の文字列"}}
def render(results, statuses):
    out = []
    met = [r for r in results if r[2]]
    unmet = [r for r in results if not r[2]]
    out.append("== 機械判定: 満たす条件")
    out.extend(f"  OK  {cid} {label}" for cid, label, _, _ in met)
    if not met:
        out.append("  （なし）")
    out.append("== 機械判定: 満たさない条件")
    out.extend(f"  NG  {cid} {label} / {detail}" for cid, label, _, detail in unmet)
    if not unmet:
        out.append("  （なし）")
    out.append("== 項目の状態")
    for n in sorted(statuses):
        out.append(f"  {n}. {statuses[n]}")
    out.append("== 人手で確認する項目（機械判定しない）")
    out.extend(f"  {hid} {text}" for hid, text in MANUAL_ITEMS)
    return "\n".join(out)


# {"責務":{"main":"設計書を読み、段階 0 の完了条件を判定して表示するCLIの入口"},
#  "処理":["引数の設計書パスを決める（省略時は既定の設計書）","設計書を読む","判定して表示する","機械判定の結果から終了コードを決める"],
#  "引数":{"argv":"コマンドライン引数（設計書のパスを任意で1つ）"},
#  "戻り値":{"exit_code":"0=すべて満たす / 1=満たさない条件がある・設計書が読めない"}}
def main(argv=None):
    args = sys.argv[1:] if argv is None else argv
    doc = Path(args[0]) if args else DEFAULT_DOC
    try:
        text = doc.read_text(encoding="utf-8")
    except OSError as e:
        print(f"設計書を読めません: {doc} ({e})", file=sys.stderr)
        return 1
    results, statuses = evaluate(text)
    print(render(results, statuses))
    return 0 if all(r[2] for r in results) else 1


if __name__ == "__main__":
    sys.exit(main())
