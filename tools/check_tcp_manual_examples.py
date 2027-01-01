"""人間対CPU確認手順の「TCP 待ち受けの確認（段階 2）」節の JSON 例を、JSONL API仕様に照らして検査するツール（読み取りのみ）。

検査対象は節の中の {...} 形式の JSON 例（1行に収まるもの）。
- 読めない JSON、JSON のオブジェクトでないもの、種類を判定できないものは不一致とする。
- 要求の例（player または action を持つもの）は、player と action だけを持ち、
  player が 0 以上 INT_MAX 以下の整数、action が 7 種類のどれかであることを求める。
- 応答の例（ok を持つもの）は、成功なら {"ok":true,"queued":true}、
  エラーなら {"ok":false,"error":"..."} の形で、error が仕様の既知のメッセージであることを求める。
- 「...」を含む断片（例: {"ok":false,...}）は省略形の例なので検査の対象外とし、件数だけ表示する。

実行: python3 tools/check_tcp_manual_examples.py [--manual PATH]
終了コード: 0 は全て一致、1 は不一致または読めない入力があったこと。
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import List, Optional, Sequence, Tuple

# リポジトリ直下（tools/ の親）
_REPO_ROOT = Path(__file__).resolve().parent.parent
# 既定の確認手順の文書（リポジトリルートからの相対パス）
_DEFAULT_MANUAL = _REPO_ROOT / "docs" / "機能説明" / "人間対CPU確認手順.md"
# 検査対象の節の見出し（完全一致）
_SECTION_TITLE = "## TCP 待ち受けの確認（段階 2）"
# 省略形の例を示す記号（この記号を含む断片は検査の対象外）
_ELLIPSIS = "..."
# JSONL API仕様の player の上限（INT_MAX）
_INT_MAX = 2147483647
# 要求のフィールド（仕様の「フィールド」の表。これ以外のキーは拒否される）
_REQUEST_FIELDS = frozenset({"player", "action"})
# 要求の action の 7 種類（仕様の「action の値」の表）
_ACTIONS = frozenset(
    {"move_left", "move_right", "rotate_cw", "rotate_ccw", "soft_drop", "hard_drop", "hold"}
)
# 応答のエラーメッセージ（仕様の「エラー応答」の表。完全一致のもの）
_ERROR_EXACT = frozenset(
    {
        "input action must not be empty",
        "input action must be an object",
        "player must be a nonnegative integer",
        "unknown action",
        "player が範囲外です",
    }
)
# 応答のエラーメッセージ（仕様の表。末尾の内容が続くもの。前方一致で判定する）
_ERROR_PREFIXES = (
    "invalid input action JSON: ",
    "unknown input action fields: ",
    "missing input action fields: ",
)
# 1行に収まる {...} の断片（入れ子は対象外）
_OBJECT = re.compile(r"\{[^{}\n]*\}")


# {
#   "責務": "検査対象の節の行（行番号付き）を取り出す",
#   "処理": [
#     "見出しと完全一致する行を探す",
#     "次の「## 」の見出しの直前までの行を集める",
#     "行番号は文書の先頭からの 1 始まりで付ける"
#   ],
#   "引数": {
#     "text": "確認手順の文書の全文"
#   },
#   "戻り値": "(行番号, 行の本文) のリスト。見出しの行は含まない",
#   "エラー": {
#     "ValueError": "見出しが文書に無い"
#   }
# }
def extract_section_lines(text: str) -> List[Tuple[int, str]]:
    # 見出しが見つかったかどうかを保持する
    found = False
    # 節の中の行を集める
    lines: List[Tuple[int, str]] = []
    for number, line in enumerate(text.splitlines(), start=1):
        if not found:
            # 見出しの行を探す
            if line.strip() == _SECTION_TITLE:
                found = True
            continue
        # 次の節の見出しで終わる
        if line.startswith("## "):
            break
        lines.append((number, line))
    if not found:
        raise ValueError(f"節の見出しが見つからない: {_SECTION_TITLE}")
    return lines


# {
#   "責務": "節の中の JSON 例を行ごとに取り出す",
#   "処理": [
#     "各行から 1 行に収まる {...} の断片を探す",
#     "「...」を含む断片は省略形なので数だけ数えて除く",
#     "残りを行番号と一緒に返す"
#   ],
#   "引数": {
#     "lines": "extract_section_lines の戻り値"
#   },
#   "戻り値": {
#     "examples": "(行番号, JSON 断片) のリスト",
#     "skipped": "省略形として除いた断片の数"
#   }
# }
def find_examples(lines: List[Tuple[int, str]]) -> Tuple[List[Tuple[int, str]], int]:
    # 検査対象の断片
    examples: List[Tuple[int, str]] = []
    # 省略形として除いた数
    skipped = 0
    for number, line in lines:
        for match in _OBJECT.finditer(line):
            fragment = match.group(0)
            if _ELLIPSIS in fragment:
                skipped += 1
                continue
            examples.append((number, fragment))
    return examples, skipped


# {
#   "責務": "要求の例が JSONL API仕様の要求の形式に従うかを検査する",
#   "処理": [
#     "フィールドの過不足を確かめる",
#     "player が 0 以上 INT_MAX 以下の整数（真偽値は除く）かを確かめる",
#     "action が 7 種類のどれかを確かめる"
#   ],
#   "引数": {
#     "obj": "JSON として読めたオブジェクト（dict）"
#   },
#   "戻り値": "不一致の説明の一覧。空なら一致"
# }
def check_request(obj: dict) -> List[str]:
    # 不一致の説明
    problems: List[str] = []
    keys = set(obj.keys())
    # 不足しているフィールド（仕様の必須項目）
    missing = sorted(_REQUEST_FIELDS - keys)
    if missing:
        problems.append(f"要求に必須フィールドが無い: {', '.join(missing)}")
    # 仕様に無いフィールド
    extra = sorted(keys - _REQUEST_FIELDS)
    if extra:
        problems.append(f"要求に仕様に無いフィールドがある: {', '.join(extra)}")
    if "player" in obj:
        player = obj["player"]
        # bool は int の部分型なので除く
        if isinstance(player, bool) or not isinstance(player, int):
            problems.append("player が整数でない")
        elif not 0 <= player <= _INT_MAX:
            problems.append(f"player が 0 以上 INT_MAX 以下の範囲外: {player}")
    if "action" in obj:
        action = obj["action"]
        if not isinstance(action, str) or action not in _ACTIONS:
            problems.append(f"action が仕様の 7 種類に無い: {action!r}")
    return problems


# {
#   "責務": "応答の例が JSONL API仕様の成功応答またはエラー応答の形に従うかを検査する",
#   "処理": [
#     "ok が真偽値かを確かめる",
#     "成功なら keys が ok と queued だけで queued が true かを確かめる",
#     "エラーなら keys が ok と error だけで error が仕様の既知のメッセージかを確かめる"
#   ],
#   "引数": {
#     "obj": "JSON として読めたオブジェクト（dict）"
#   },
#   "戻り値": "不一致の説明の一覧。空なら一致"
# }
def check_response(obj: dict) -> List[str]:
    # 不一致の説明
    problems: List[str] = []
    ok = obj.get("ok")
    keys = set(obj.keys())
    if not isinstance(ok, bool):
        problems.append("応答の ok が真偽値でない")
        return problems
    if ok:
        if keys != {"ok", "queued"} or obj.get("queued") is not True:
            problems.append(f"成功応答の形が仕様と違う: {sorted(keys)}")
        return problems
    if keys != {"ok", "error"}:
        problems.append(f"エラー応答の形が仕様と違う: {sorted(keys)}")
        return problems
    error = obj.get("error")
    if not isinstance(error, str):
        problems.append("エラー応答の error が文字列でない")
    elif error not in _ERROR_EXACT and not error.startswith(_ERROR_PREFIXES):
        problems.append(f"error が仕様の既知のメッセージに無い: {error}")
    return problems


# {
#   "責務": "1 個の JSON 断片が読めて、要求または応答の形に従うかを検査する",
#   "処理": [
#     "json.loads で読む。読めなければ不一致",
#     "オブジェクトでなければ不一致",
#     "player か action があれば要求、ok があれば応答として検査する",
#     "どちらでもなければ種類を判定できないので不一致"
#   ],
#   "引数": {
#     "lineno": "断片のある行番号（報告用）",
#     "fragment": "{...} の断片の文字列"
#   },
#   "戻り値": {
#     "problems": "不一致の説明の一覧（行番号付き）",
#     "kind": "判定した種類（request、response、または空文字列）"
#   }
# }
def check_example(lineno: int, fragment: str) -> Tuple[List[str], str]:
    try:
        obj = json.loads(fragment)
    except json.JSONDecodeError as error:
        return [f"{lineno} 行: JSON として読めない: {error.msg}"], ""
    if not isinstance(obj, dict):
        return [f"{lineno} 行: JSON がオブジェクトでない"], ""
    if "player" in obj or "action" in obj:
        problems = check_request(obj)
        kind = "request"
    elif "ok" in obj:
        problems = check_response(obj)
        kind = "response"
    else:
        return [f"{lineno} 行: 要求・応答のどちらとも判定できない"], ""
    return [f"{lineno} 行: {problem}" for problem in problems], kind


# {
#   "責務": "確認手順の文書の節を検査し、不一致の一覧を返す",
#   "処理": [
#     "節の行を取り出す。見出しが無ければ不一致として返す",
#     "JSON 例を取り出し、1 件ずつ検査する",
#     "要求の例が 1 件も無ければ不一致とする"
#   ],
#   "引数": {
#     "text": "確認手順の文書の全文"
#   },
#   "戻り値": {
#     "problems": "不一致の説明の一覧（空なら一致）",
#     "checked": "検査した JSON 例の数",
#     "skipped": "省略形として除いた断片の数"
#   }
# }
def check_manual(text: str) -> Tuple[List[str], int, int]:
    try:
        lines = extract_section_lines(text)
    except ValueError as error:
        return [str(error)], 0, 0
    examples, skipped = find_examples(lines)
    problems: List[str] = []
    request_count = 0
    for lineno, fragment in examples:
        example_problems, kind = check_example(lineno, fragment)
        problems.extend(example_problems)
        if kind == "request":
            request_count += 1
    if request_count == 0:
        problems.append("節に要求の例（player と action を持つ JSON）が無い")
    return problems, len(examples), skipped


# {
#   "責務": "コマンドとして確認手順の節を検査し、終了コードを決める",
#   "処理": [
#     "--manual の文書を読む。読めなければ終了コード 1",
#     "check_manual で検査する",
#     "不一致があれば一覧を表示して 1、無ければ件数を表示して 0 を返す"
#   ],
#   "引数": {
#     "argv": "コマンドライン引数（省略時は sys.argv）"
#   },
#   "戻り値": "終了コード（0 は一致、1 は不一致または読めない入力）",
#   "副作用": {
#     "標準出力・標準エラー": "検査結果、または読めない理由を表示する"
#   }
# }
def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="TCP 待ち受けの確認（段階 2）の JSON 例を検査する")
    parser.add_argument("--manual", type=Path, default=_DEFAULT_MANUAL, help="確認手順の文書")
    args = parser.parse_args(argv)
    try:
        text = args.manual.read_text(encoding="utf-8")
    except OSError as error:
        print(f"NG: 文書を読めない: {error}", file=sys.stderr)
        return 1
    problems, checked, skipped = check_manual(text)
    if problems:
        for problem in problems:
            print(f"NG: {problem}")
        return 1
    print(f"OK: JSON 例 {checked} 件を検査した（省略形のため対象外 {skipped} 件）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
