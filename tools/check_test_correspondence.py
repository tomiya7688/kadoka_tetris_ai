"""旧版テスト対応表の C++ 検証名が tests_cpp にあるかを確かめる読み取り専用の検査。"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

# {
#   "責務": {"DEFAULT_DOC": "既定の対応表（リポジトリ相対）"},
#   "補足": ["読み取りだけを行い、ファイルを書き換えない"]
# }
DEFAULT_DOC = "docs/機能説明/CPUベンチマーク移植.md"
DEFAULT_TESTS = "tests_cpp"
CPP_SUFFIXES = (".cpp", ".cc", ".hpp", ".h")
HEADER_NAME = "旧版のテスト"
HEADER_CPP = "C++ の対応テスト"
HEADER_STATUS = "状態"
CHECKED_STATUS_PREFIXES = ("対応済み", "部分")
BACKTICK = re.compile(r"`([^`]+)`")
IDENTIFIER = re.compile(r"[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*")
IDENT_TOKEN = re.compile(r"[A-Za-z_]\w*")
SEPARATOR_CELL = re.compile(r":?-+:?")


# {
#   "責務": {"split_row": "Markdown の表の1行を、前後の | を除いたセルの配列にする"},
#   "処理": ["前後の空白と | を取り除く", "| で分割し、各セルの前後の空白を取り除く"],
#   "引数": {"line": "表の1行（| で始まる文字列）"},
#   "戻り値": {"cells": "セル文字列の配列"}
# }
def split_row(line):
    # 前後の空白と | を取り除く
    body = line.strip()
    if body.startswith("|"):
        body = body[1:]
    if body.endswith("|"):
        body = body[:-1]
    # 各セルの前後の空白を取り除く
    return [cell.strip() for cell in body.split("|")]


# {
#   "責務": {"parse_correspondence_rows": "対応表の見出しに C++ の対応テスト列がある表から、各行の旧版名・状態・C++ 検証名を取り出す"},
#   "処理": ["| で始まる行を表の行として読む", "C++ の対応テスト列を含む見出しで列位置を決める", "区切り行を飛ばす", "表の外の行で列位置を消す", "C++ 列のバッククォート内の文字列を検証名の候補にする"],
#   "引数": {"text": "対応表を含む Markdown 全文"},
#   "戻り値": {"rows": "各行の辞書の配列（旧版のテスト、状態、names）"}
# }
def parse_correspondence_rows(text):
    rows = []
    columns = None
    for line in text.splitlines():
        # 表の外の行で列位置を消す
        if not line.strip().startswith("|"):
            columns = None
            continue
        cells = split_row(line)
        # 見出し行で列位置を決める
        if columns is None:
            if HEADER_NAME in cells and HEADER_CPP in cells and HEADER_STATUS in cells:
                columns = {
                    "name": cells.index(HEADER_NAME),
                    "cpp": cells.index(HEADER_CPP),
                    "status": cells.index(HEADER_STATUS),
                }
            continue
        # 区切り行を飛ばす
        if all(SEPARATOR_CELL.fullmatch(cell) for cell in cells if cell):
            continue
        width = max(columns.values()) + 1
        if len(cells) < width:
            continue
        # C++ 列のバッククォート内の文字列を検証名の候補にする
        rows.append(
            {
                "旧版のテスト": BACKTICK.sub(r"\1", cells[columns["name"]]),
                "状態": cells[columns["status"]],
                "names": BACKTICK.findall(cells[columns["cpp"]]),
            }
        )
    return rows


# {
#   "責務": {"normalize_name": "バッククォート内の文字列を、検証名として確かめられる形にする"},
#   "処理": ["前後の空白を取り除く", "末尾の () を取り除く", "識別子（:: 区切りを含む）でなければ検査対象外として None を返す"],
#   "引数": {"raw": "バッククォート内の文字列"},
#   "戻り値": {"name": "検証名（識別子）。対象外なら None"}
# }
def normalize_name(raw):
    # 前後の空白を取り除き、末尾の () を取り除く
    name = raw.strip()
    if name.endswith("()"):
        name = name[:-2]
    # ファイル名や値など、識別子でない文字列は対象外にする
    if not IDENTIFIER.fullmatch(name):
        return None
    return name


# {
#   "責務": {"collect_identifiers": "tests_cpp 内の C++ ファイルに現れる識別子の集合を作る"},
#   "処理": ["tests_cpp 以下を再帰的に走査する", "C++ の拡張子のファイルだけを読む", "文字列を識別子の単位に分けて集合へ入れる"],
#   "引数": {"tests_dir": "C++ テストのディレクトリ"},
#   "戻り値": {"tokens": "識別子の集合"},
#   "副作用": {"ファイル": "読み取りのみ。書き換えない"}
# }
def collect_identifiers(tests_dir):
    tokens = set()
    for path in sorted(Path(tests_dir).rglob("*")):
        # C++ の拡張子のファイルだけを読む
        if not path.is_file() or path.suffix not in CPP_SUFFIXES:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        tokens.update(IDENT_TOKEN.findall(text))
    return tokens


# {
#   "責務": {"check_names": "対応済み・部分の行の検証名が tests_cpp の識別子にあるかを確かめる"},
#   "処理": ["状態が対応済み・部分の行だけを対象にする", "各検証名の候補を正規化する", ":: の最後の要素が識別子の集合にあるかを確かめる", "無い名前を旧版の行の一覧と組にする"],
#   "引数": {"rows": "parse_correspondence_rows の戻り値", "tokens": "collect_identifiers の戻り値"},
#   "戻り値": {"checked": "検証名から旧版のテスト名の配列への対応", "missing": "見つからなかった検証名の対応（checked と同じ形）"}
# }
def check_names(rows, tokens):
    checked = {}
    for row in rows:
        # 対応済み・部分の行だけを対象にする
        if not row["状態"].startswith(CHECKED_STATUS_PREFIXES):
            continue
        for raw in row["names"]:
            name = normalize_name(raw)
            if name is None:
                continue
            olds = checked.setdefault(name, [])
            if row["旧版のテスト"] not in olds:
                olds.append(row["旧版のテスト"])
    # :: の最後の要素が識別子の集合にあるかを確かめる
    missing = {
        name: olds
        for name, olds in checked.items()
        if name.split("::")[-1] not in tokens
    }
    return {"checked": checked, "missing": missing}


# {
#   "責務": {"main": "対応表の検証名を tests_cpp と照合し、結果を表示して終了コードを返す"},
#   "処理": ["引数を読む", "対応表と tests_cpp の存在を確かめる", "対応表の行を読む", "識別子の集合を作る", "検証名を照合する", "件数と見つからない名前を表示する"],
#   "引数": {"argv": "コマンドライン引数の配列。None なら sys.argv を使う"},
#   "戻り値": {"exit_code": "0 は全て一致、1 は見つからない名前あり、2 は入力の不備"},
#   "エラー": {"入力の不備": "対応表が無い、tests_cpp が無い、対応表に該当する表が無い場合は 2 を返す"}
# }
def main(argv=None):
    parser = argparse.ArgumentParser(description="対応表の C++ 検証名が tests_cpp にあるかを確かめる")
    parser.add_argument("--doc", default=None, help="対応表の Markdown（既定: 本書の対応表）")
    parser.add_argument("--tests-cpp", default=None, help="C++ テストのディレクトリ（既定: tests_cpp）")
    args = parser.parse_args(argv)

    root = Path(__file__).resolve().parents[1]
    doc = Path(args.doc) if args.doc else root / DEFAULT_DOC
    tests_dir = Path(args.tests_cpp) if args.tests_cpp else root / DEFAULT_TESTS
    # 対応表と tests_cpp の存在を確かめる
    if not doc.is_file():
        print(f"対応表が見つからない: {doc}", file=sys.stderr)
        return 2
    if not tests_dir.is_dir():
        print(f"tests_cpp が見つからない: {tests_dir}", file=sys.stderr)
        return 2

    # 対応表の行を読む
    rows = parse_correspondence_rows(doc.read_text(encoding="utf-8"))
    if not rows:
        print(f"対応表の表（{HEADER_CPP} 列を含む）が見つからない: {doc}", file=sys.stderr)
        return 2

    # 識別子の集合を作り、検証名を照合する
    tokens = collect_identifiers(tests_dir)
    result = check_names(rows, tokens)
    checked = result["checked"]
    missing = result["missing"]

    print(f"検査した表の行: {sum(1 for row in rows if row['状態'].startswith(CHECKED_STATUS_PREFIXES))} 件")
    print(f"検査した検証名: {len(checked)} 件")
    print(f"見つからない検証名: {len(missing)} 件")
    # 件数と見つからない名前を表示する
    for name in sorted(missing):
        print(f"- {name}（旧版: {', '.join(missing[name])}）")
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
