"""未検証の値の索引と、各設計書の「未検証」表記が食い違わないかを確かめる読み取り専用の検査。"""

from __future__ import annotations

import argparse
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path
from urllib.parse import unquote

# 既定の索引の場所（リポジトリルートからの相対パス）
DEFAULT_INDEX = Path("docs") / "機能説明" / "未検証の値一覧.md"
# 索引の表の見出し
TABLE_HEADING = "## 値の索引"
# 表の列名（索引の見出し行と一致させる）
COL_NAME = "値の名前"
COL_STATUS = "状態（文書の記述）"
COL_DOC = "書いてある文書"
REQUIRED_COLUMNS = (COL_NAME, COL_STATUS, COL_DOC)
# 未検証とみなす語
UNVERIFIED_WORDS = ("未検証", "未確認")
# Markdown リンクの飛び先を取り出す
LINK = re.compile(r"\[[^\]\n]*\]\(([^)\s]+)\)")
# 表の区切り行（|---|---| など）
SEPARATOR = re.compile(r"^:?-+:?$")


class IndexFormatError(Exception):
    """索引の表が読めない時に投げる例外。"""


@dataclass
class IndexRow:
    """索引の 1 行（1 項目）を保持するデータクラス。

    {
      "責務": { "IndexRow": "索引の表の 1 行と、その出典の設計書のパスを保持する" },
      "フィールド": {
        "no": "索引の No. 列の値",
        "name": "値の名前",
        "status": "状態（文書の記述）の列の値",
        "doc": "出典の設計書のパス（索引の文書からの相対パス。無ければ空文字）",
        "line": "索引の中の行番号（1 始まり）"
      }
    }
    """

    no: str
    name: str
    status: str
    doc: str
    line: int


@dataclass
class Discrepancy:
    """索引と設計書の食い違い 1 件を保持するデータクラス。

    {
      "責務": { "Discrepancy": "索引の項目と出典の設計書が食い違った内容を保持する" },
      "フィールド": {
        "no": "索引の No.",
        "name": "値の名前",
        "doc": "出典の設計書のパス",
        "reason": "食い違いの内容"
      }
    }
    """

    no: str
    name: str
    doc: str
    reason: str


@dataclass
class CheckResult:
    """検査の結果（確認した件数と食い違いの一覧）を保持するデータクラス。

    {
      "責務": { "CheckResult": "検査した件数と食い違いの一覧をまとめる" },
      "フィールド": {
        "checked": "確認した索引の項目数",
        "discrepancies": "食い違いの一覧",
        "errors": "検査を続けられなかった理由の一覧（索引が無い、表が無い等）"
      }
    }
    """

    checked: int = 0
    discrepancies: list[Discrepancy] = field(default_factory=list)
    errors: list[str] = field(default_factory=list)


def claims_unverified(text: str) -> bool:
    """文字列に未検証・未確認の語が含まれるかを返す。

    {
      "責務": { "claims_unverified": "状態や本文が未検証・未確認を示すかを判定する" },
      "処理": ["未検証・未確認の語を探す", "1 つでもあれば真を返す"],
      "引数": { "text": "判定する文字列（索引の状態の列、または設計書の本文）" },
      "戻り値": { "result": "未検証・未確認の語があれば真" }
    }
    """
    # 語のどれかが含まれるか
    return any(word in text for word in UNVERIFIED_WORDS)


def split_row(line: str) -> list[str]:
    """Markdown の表の 1 行をセルの配列に分ける。

    {
      "責務": { "split_row": "表の 1 行を前後の | を除いてセルに分ける" },
      "処理": ["前後の空白と | を取り除く", "| で分割し、各セルの前後の空白を取る"],
      "引数": { "line": "表の 1 行" },
      "戻り値": { "cells": "セルの文字列の配列" }
    }
    """
    # 前後の | を外して分割する
    body = line.strip()
    if body.startswith("|"):
        body = body[1:]
    if body.endswith("|"):
        body = body[:-1]
    return [cell.strip() for cell in body.split("|")]


def link_target(cell: str) -> str:
    """セルの中の Markdown リンクの飛び先（URL デコード済み）を返す。

    {
      "責務": { "link_target": "出典のセルから設計書へのリンクの飛び先を取り出す" },
      "処理": ["最初の Markdown リンクを探す", "飛び先を URL デコードする"],
      "引数": { "cell": "書いてある文書の列の文字列" },
      "戻り値": { "target": "飛び先のパス。リンクが無ければ空文字" }
    }
    """
    # リンクが無ければ空を返す
    match = LINK.search(cell)
    if match is None:
        return ""
    # %20 などを元の文字に戻す
    return unquote(match.group(1))


def parse_index(text: str) -> list[IndexRow]:
    """索引の文書から「値の索引」の表の 1 行目以降を読む。

    {
      "責務": { "parse_index": "索引の表を読み、項目ごとの行の配列にする" },
      "処理": [
        "見出し「値の索引」の後の最初の表を探す",
        "見出し行から必要な列の位置を求める",
        "区切り行を飛ばし、表の 1 行目以降を項目として読む"
      ],
      "引数": { "text": "索引の文書の全文" },
      "戻り値": { "rows": "索引の項目の配列（表の行の順）" },
      "エラー": {
        "IndexFormatError": "見出しや表が無い、または必要な列が無い"
      }
    }
    """
    lines = text.splitlines()
    # 見出しの位置を探す
    start = None
    for number, line in enumerate(lines):
        if line.strip() == TABLE_HEADING:
            start = number + 1
            break
    if start is None:
        raise IndexFormatError(f"見出し「{TABLE_HEADING}」が無い")

    # 見出しの後の最初の表の範囲を集める
    table: list[tuple[int, str]] = []
    for number in range(start, len(lines)):
        line = lines[number]
        if line.strip().startswith("|"):
            table.append((number + 1, line))
        elif table:
            break
    if not table:
        raise IndexFormatError("値の索引の表が無い")

    # 見出し行から列の位置を求める
    header = split_row(table[0][1])
    missing = [name for name in REQUIRED_COLUMNS if name not in header]
    if missing:
        raise IndexFormatError("表の列が無い: " + "、".join(missing))
    no_col = header.index("No.") if "No." in header else None
    name_col = header.index(COL_NAME)
    status_col = header.index(COL_STATUS)
    doc_col = header.index(COL_DOC)

    # 区切り行を飛ばし、1 行目以降を項目として読む
    rows: list[IndexRow] = []
    for line_no, line in table[1:]:
        cells = split_row(line)
        if all(SEPARATOR.match(cell) for cell in cells if cell):
            continue
        # 列が足りない行は、欠けた部分を空として扱う
        cells += [""] * (len(header) - len(cells))
        rows.append(
            IndexRow(
                no=cells[no_col] if no_col is not None else "",
                name=cells[name_col],
                status=cells[status_col],
                doc=link_target(cells[doc_col]),
                line=line_no,
            )
        )
    return rows


def check_index(index_path: Path) -> CheckResult:
    """索引の各項目の出典の設計書が、未検証・未確認の表記を持つかを確かめる。

    {
      "責務": { "check_index": "索引と設計書の未検証表記の食い違いを読み取りだけで検査する" },
      "処理": [
        "索引を読み、項目の配列を得る",
        "項目ごとに、索引の状態が未検証・未確認かを判定する",
        "未検証を示す項目は、出典の設計書が同じ語を含むかを確かめる",
        "出典の設計書が無い、またはリンクが無い項目は食い違いにする"
      ],
      "引数": { "index_path": "未検証の値の索引のパス" },
      "戻り値": { "result": "確認件数、食い違いの一覧、検査できなかった理由" },
      "副作用": { "ファイル": "読み取りのみ。書き込みはしない" },
      "エラー": {
        "索引が無い": "errors に理由を入れて返す",
        "表が読めない": "errors に理由を入れて返す"
      },
      "補足": [
        "設計書の判定は文書全体での語の有無で行う（項目ごとの行までは見ない）"
      ]
    }
    """
    result = CheckResult()
    # 索引を読む
    try:
        text = index_path.read_text(encoding="utf-8-sig")
    except OSError as exc:
        result.errors.append(f"索引を読めない: {index_path} ({exc})")
        return result
    try:
        rows = parse_index(text)
    except IndexFormatError as exc:
        result.errors.append(f"索引の形式が不正: {exc}")
        return result

    # 設計書は索引のあるフォルダからの相対パスで解決する
    base = index_path.parent
    documents: dict[str, str | None] = {}
    for row in rows:
        result.checked += 1
        # 索引が未検証を示さない項目は、この検査の対象外
        if not claims_unverified(row.status):
            continue
        # 出典のリンクが無い
        if not row.doc:
            result.discrepancies.append(
                Discrepancy(row.no, row.name, "", "出典の設計書へのリンクが無い")
            )
            continue
        # 設計書を読む（同じ文書は 1 回だけ読む）
        if row.doc not in documents:
            doc_path = base / row.doc
            try:
                documents[row.doc] = doc_path.read_text(encoding="utf-8-sig")
            except OSError:
                documents[row.doc] = None
        doc_text = documents[row.doc]
        # 設計書が無い
        if doc_text is None:
            result.discrepancies.append(
                Discrepancy(row.no, row.name, row.doc, "出典の設計書が読めない")
            )
            continue
        # 設計書に未検証・未確認の表記が無い
        if not claims_unverified(doc_text):
            result.discrepancies.append(
                Discrepancy(
                    row.no,
                    row.name,
                    row.doc,
                    "索引は未検証とするが、設計書に「未検証」「未確認」の表記が無い",
                )
            )
    return result


def format_report(result: CheckResult, index_path: Path) -> str:
    """検査の結果を人が読む一覧の文字列にする。

    {
      "責務": { "format_report": "検査の件数と食い違いの一覧を表示用の文字列にする" },
      "処理": ["確認件数と食い違い件数を書く", "検査できなかった理由を書く", "食い違いを 1 件ずつ書く"],
      "引数": {
        "result": "検査の結果",
        "index_path": "検査した索引のパス（表示用）"
      },
      "戻り値": { "report": "表示用の文字列" }
    }
    """
    lines = [f"索引: {index_path}", f"確認した項目数: {result.checked}"]
    for error in result.errors:
        lines.append(f"エラー: {error}")
    lines.append(f"食い違いの件数: {len(result.discrepancies)}")
    for item in result.discrepancies:
        lines.append(
            f"- No.{item.no} {item.name} [{item.doc or '出典なし'}]: {item.reason}"
        )
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> int:
    """コマンドラインから検査を実行し、食い違いや検査不能があれば 1 を返す。

    {
      "責務": { "main": "索引の検査を実行し、結果を表示して終了コードを決める" },
      "処理": [
        "引数から索引のパスを決める（既定はリポジトリの索引）",
        "検査を実行する",
        "結果を表示する",
        "食い違い・検査不能があれば 1、無ければ 0 を返す"
      ],
      "引数": { "argv": "コマンドライン引数（省略時は sys.argv[1:]）" },
      "戻り値": { "exit_code": "0 は全て一致、1 は食い違いまたは検査不能" }
    }
    """
    parser = argparse.ArgumentParser(description="未検証の値の索引と設計書の表記の食い違いを検査する")
    parser.add_argument(
        "--index",
        type=Path,
        default=Path(__file__).resolve().parents[1] / DEFAULT_INDEX,
        help="検査する索引のパス（既定: docs/機能説明/未検証の値一覧.md）",
    )
    args = parser.parse_args(argv)
    result = check_index(args.index)
    print(format_report(result, args.index))
    return 1 if result.errors or result.discrepancies else 0


if __name__ == "__main__":
    sys.exit(main())
