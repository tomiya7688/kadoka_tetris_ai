"""配布フォルダ差分の表の「段階」の列が、配布切替計画の段階に対応しているかを機械で確かめるスクリプト（標準ライブラリのみ・外部通信なし）。

使い方: python3 tools/check_distribution_diff_table.py [--root リポジトリのパス]
  --root を省略時はこのスクリプトのあるリポジトリを対象にする。
対象:
  表: docs/機能説明/配布フォルダ差分.md の差分表（見出しに「段階」を含む列がある最初の表）。
  段階の正本: docs/機能説明/配布入口の切替計画.md の「### 段階 N:」の見出し。
判定:
  行ごとに「段階」の列の値を読み、次を確かめる。
  - 値に「段階 N」か「切替前」が 1 つ以上ある（「切替前」は切替計画の段階 0「切替前の決定」として数える）。
  - 参照する段階の番号が、切替計画の段階の見出しにあるもの（既定では 0〜4）である。
  表の行が 1 行も無い場合、「段階」の列が無い場合、切替計画の段階が読めない場合も不一致とする。
終了コード: 0=不一致が無い / 1=不一致がある、または表や段階を読めない。
"""

# モジュール: 差分表の「段階」の列と切替計画の段階の対応を判定し、結果を表示するCLIの入口。

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TABLE_DOC = "docs/機能説明/配布フォルダ差分.md"
PLAN_DOC = "docs/機能説明/配布入口の切替計画.md"
STAGE_COLUMN_KEYWORD = "段階"
BEFORE_SWITCH_WORD = "切替前"
BEFORE_SWITCH_STAGE = 0
STAGE_REF_RE = re.compile(r"段階\s*(\d+)")
PLAN_HEADING_RE = re.compile(r"^### 段階\s*(\d+):", re.MULTILINE)
SEPARATOR_RE = re.compile(r"^\|?\s*:?-+:?\s*(\|\s*:?-+:?\s*)*\|?$")


# {"責務":{"split_row":"Markdown の表の 1 行をセルの文字列の一覧に分ける"},
#  "処理":["前後の | を外す","| で分けて前後の空白を落とす"],
#  "引数":{"line":"表の 1 行（例: | a | b |）"},
#  "戻り値":{"cells":"セルの文字列の一覧"}}
def split_row(line):
    body = line.strip()
    if body.startswith("|"):
        body = body[1:]
    if body.endswith("|"):
        body = body[:-1]
    return [cell.strip() for cell in body.split("|")]


# {"責務":{"find_stage_table":"「段階」を含む列見出しを持つ最初の Markdown の表を探す"},
#  "処理":["各行を | の表の行として読む","区切り行（|---|）の直前の行を見出しとして、「段階」を含むセルがあるか確かめる","最初に見つかった表の見出しと、その下の データ行 を返す"],
#  "引数":{"text":"Markdown 文書の全文"},
#  "戻り値":{"table":"(見出しのセル一覧, データ行のセル一覧の一覧) の組。見つからない場合は None"}}
def find_stage_table(text):
    lines = text.splitlines()
    for index in range(1, len(lines)):
        if not SEPARATOR_RE.match(lines[index].strip()) or "-" not in lines[index]:
            continue
        if not lines[index - 1].strip().startswith("|"):
            continue
        header = split_row(lines[index - 1])
        if not any(STAGE_COLUMN_KEYWORD in cell for cell in header):
            continue
        rows = []
        for line in lines[index + 1:]:
            if not line.strip().startswith("|"):
                break
            rows.append(split_row(line))
        return header, rows
    return None


# {"責務":{"find_stage_column":"見出しの中で「段階」を含む列の番号を返す"},
#  "処理":["見出しのセルを先頭から順に調べる","「段階」を含む最初のセルの番号を返す"],
#  "引数":{"header":"見出しのセル一覧"},
#  "戻り値":{"index":"列の番号（0 始まり）。無い場合は None"}}
def find_stage_column(header):
    for index, cell in enumerate(header):
        if STAGE_COLUMN_KEYWORD in cell:
            return index
    return None


# {"責務":{"plan_stages":"切替計画の「### 段階 N:」の見出しから、段階の番号の集合を読む"},
#  "処理":["見出しの正規表現で段階の番号をすべて集める"],
#  "引数":{"text":"切替計画の全文"},
#  "戻り値":{"stages":"段階の番号の集合（例: {0, 1, 2, 3, 4}）"}}
def plan_stages(text):
    return {int(number) for number in PLAN_HEADING_RE.findall(text)}


# {"責務":{"stage_refs":"1 つのセルの値が参照している段階の番号を集める"},
#  "処理":["「段階 N」の番号をすべて集める","「切替前」を含めば段階 0 を加える"],
#  "引数":{"cell":"「段階」の列のセルの文字列"},
#  "戻り値":{"refs":"参照している段階の番号の集合"}}
def stage_refs(cell):
    refs = {int(number) for number in STAGE_REF_RE.findall(cell)}
    if BEFORE_SWITCH_WORD in cell:
        refs.add(BEFORE_SWITCH_STAGE)
    return refs


# {"責務":{"check_row":"1 行の「段階」の値が切替計画の段階に対応するかを判定する"},
#  "処理":["値から段階の参照を集める","参照が 1 つも無ければ不一致とする","参照に切替計画の段階に無い番号があれば不一致とする"],
#  "引数":{"cell":"「段階」の列のセルの文字列","valid":"切替計画の段階の番号の集合"},
#  "戻り値":{"result":"(判定, 詳細) の組。判定は True（対応する）か False（不一致）"}}
def check_row(cell, valid):
    refs = stage_refs(cell)
    if not refs:
        return False, "段階の参照が無い"
    unknown = sorted(refs - valid)
    if unknown:
        return False, "切替計画に無い段階: " + "、".join(str(n) for n in unknown)
    return True, "段階 " + "、".join(str(n) for n in sorted(refs))


# {"責務":{"evaluate":"差分表の全行を判定し、行ごとの結果と全体の不一致の一覧を返す"},
#  "処理":["表と切替計画を読む","「段階」の列を特定する","表の行が 1 行以上あるかを確かめる","各行を check_row で判定する"],
#  "引数":{"root":"リポジトリのパス"},
#  "戻り値":{"result":"(行ごとの結果の一覧, 不一致や欠落の説明の一覧) の組。行の結果は (行番号, 判定, 詳細) の組"}}
def evaluate(root):
    problems = []
    table_path = root / TABLE_DOC
    plan_path = root / PLAN_DOC
    if not table_path.is_file():
        return [], [f"差分表の文書が無い: {TABLE_DOC}"]
    if not plan_path.is_file():
        return [], [f"切替計画の文書が無い: {PLAN_DOC}"]
    valid = plan_stages(plan_path.read_text(encoding="utf-8"))
    if not valid:
        return [], [f"切替計画に段階の見出しが無い: {PLAN_DOC}"]
    found = find_stage_table(table_path.read_text(encoding="utf-8"))
    if found is None:
        return [], [f"「段階」の列を持つ表が無い: {TABLE_DOC}"]
    header, rows = found
    column = find_stage_column(header)
    if column is None:
        return [], ["「段階」の列が無い"]
    if not rows:
        return [], ["表の行が 1 行も無い"]
    results = []
    for number, cells in enumerate(rows, start=1):
        cell = cells[column] if column < len(cells) else ""
        ok, detail = check_row(cell, valid)
        results.append((number, ok, detail))
        if not ok:
            problems.append(f"行 {number}: {detail}（値: {cell}）")
    return results, problems


# {"責務":{"main":"コマンドラインの引数を読み、判定結果を表示して終了コードを返す"},
#  "処理":["--root を読む（省略時はリポジトリのパス）","evaluate で判定する","行ごとの結果と不一致を表示する","不一致や欠落が 1 つでもあれば 1、無ければ 0 を返す"],
#  "引数":{"argv":"コマンドライン引数の一覧（None の場合は sys.argv）"},
#  "戻り値":{"code":"終了コード（0 または 1）"}}
def main(argv=None):
    parser = argparse.ArgumentParser(description="配布フォルダ差分の表の段階の列を、切替計画の段階と照合する")
    parser.add_argument("--root", type=Path, default=ROOT, help="リポジトリのパス")
    args = parser.parse_args(argv)
    results, problems = evaluate(args.root)
    for number, ok, detail in results:
        print(f"行 {number}: {'対応する' if ok else '不一致'}（{detail}）")
    for problem in problems:
        print(f"不一致: {problem}")
    if problems or not results:
        return 1
    print(f"判定: {len(results)} 行すべて対応する")
    return 0


if __name__ == "__main__":
    sys.exit(main())
