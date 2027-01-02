"""対戦結果の応答の形と、JSONL API 仕様の例が一致することを確かめる読み取り専用の検査。

C++ の versus_response_to_json を直接呼べないため、仕様書の「対戦結果」節にある
「利用者向けの例（応答の形）」の JSON を読み、キーの並び・型・勝敗の整合を固定する。
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

# 既定の仕様書の場所（リポジトリルートからの相対パス）
DEFAULT_SPEC = Path("docs") / "機能説明" / "JSONL API仕様.md"
# 読む節の見出し（## 対戦結果 の節の中だけを見る）
SECTION_HEADING = "## 対戦結果"
# 例の見出し（この見出しの直後の json フェンスを例とみなす）
EXAMPLE_HEADING = "### 利用者向けの例（応答の形）"
# 応答のキーの並び（関数の出力と同じ順）
EXPECTED_KEYS = ["ok", "winner", "draw"]
# 勝者番号として許す値
VALID_WINNERS = (0, 1)

# 終了コード
EXIT_OK = 0
EXIT_MISMATCH = 1
EXIT_READ_ERROR = 2


class SpecReadError(Exception):
    """仕様書の節や例が見つからない、または JSON として読めない時に投げる例外。"""


def _section_lines(spec_text: str) -> list[str]:
    """{
      "責務": { "_section_lines": "仕様書から「対戦結果」節の本文の行だけを取り出す" },
      "引数": { "spec_text": "仕様書の全文" },
      "戻り値": { "lines": "節の見出しの次の行から、次の ## 見出しの直前までの行の並び" },
      "エラー": { "SpecReadError": "対戦結果の節が無い時" }
    }
    """
    lines = spec_text.splitlines()
    start = None
    for index, line in enumerate(lines):
        if line.strip() == SECTION_HEADING:
            start = index + 1
            break
    if start is None:
        raise SpecReadError(f"節が見つかりません: {SECTION_HEADING}")
    body: list[str] = []
    for line in lines[start:]:
        # 次の「## 」見出し（同じ階層）で節は終わる。### は節の中の小見出し
        if line.startswith("## "):
            break
        body.append(line)
    return body


def extract_example_text(spec_text: str) -> str:
    """{
      "責務": { "extract_example_text": "対戦結果の節の例の見出しの直後にある json フェンスの中身を取り出す" },
      "引数": { "spec_text": "仕様書の全文" },
      "戻り値": { "text": "フェンスの中の文字列（前後の改行は含まない）" },
      "エラー": { "SpecReadError": "例の見出しや json フェンスが無い時" }
    }
    """
    body = _section_lines(spec_text)
    try:
        heading_index = next(i for i, line in enumerate(body) if line.strip() == EXAMPLE_HEADING)
    except StopIteration as exc:
        raise SpecReadError(f"例の見出しが見つかりません: {EXAMPLE_HEADING}") from exc
    rest = body[heading_index + 1:]
    try:
        fence_start = next(i for i, line in enumerate(rest) if line.strip() == "```json")
    except StopIteration as exc:
        raise SpecReadError("例の json フェンスが見つかりません") from exc
    collected: list[str] = []
    for line in rest[fence_start + 1:]:
        if line.strip() == "```":
            return "\n".join(collected).strip("\n")
        collected.append(line)
    raise SpecReadError("例の json フェンスが閉じられていません")


def _reject_duplicate_keys(pairs: list[tuple[str, object]]) -> dict:
    """{
      "責務": { "_reject_duplicate_keys": "JSON のオブジェクトを順序を保って作り、同じキーが2回あれば失敗させる" },
      "引数": { "pairs": "json が読んだ (キー, 値) の並び" },
      "戻り値": { "obj": "キーの並びを保った dict" },
      "エラー": { "ValueError": "同じキーが複数ある時" }
    }
    """
    obj: dict = {}
    for key, value in pairs:
        if key in obj:
            raise ValueError(f"キーが重複しています: {key}")
        obj[key] = value
    return obj


def parse_example(example_text: str) -> dict:
    """{
      "責務": { "parse_example": "例の文字列を、キーの並びを保った JSON オブジェクトに読む" },
      "引数": { "example_text": "例の json の文字列" },
      "戻り値": { "obj": "読んだオブジェクト（dict）" },
      "エラー": { "SpecReadError": "JSON として読めない時、またはオブジェクトでない時" }
    }
    """
    try:
        obj = json.loads(example_text, object_pairs_hook=_reject_duplicate_keys)
    except ValueError as exc:
        raise SpecReadError(f"例が JSON として読めません: {exc}") from exc
    if not isinstance(obj, dict):
        raise SpecReadError("例が JSON のオブジェクトではありません")
    return obj


def check_shape(example_text: str, obj: dict) -> list[str]:
    """{
      "責務": { "check_shape": "例の形（1行・キーの並び・型・勝敗の整合）を固定の規則で調べ、食い違いを文で返す" },
      "引数": {
        "example_text": "例の json の文字列（1行であることを見る）",
        "obj": "parse_example が読んだオブジェクト"
      },
      "戻り値": { "problems": "食い違いの説明の並び。空なら一致" },
      "処理": [
        "例が改行を含まない1行であることを見る",
        "キーが ok・winner・draw の順で、過不足なく並ぶことを見る",
        "ok が真偽値の true であることを見る",
        "winner が整数の 0 か 1、または null であることを見る（真偽値は整数とみなさない）",
        "draw が真偽値であることを見る",
        "draw が true なら winner は null、draw が false なら winner は 0 か 1 であることを見る"
      ]
    }
    """
    problems: list[str] = []
    if "\n" in example_text:
        problems.append("例が1行ではありません（応答は改行を含まない1行）")
    keys = list(obj.keys())
    if keys != EXPECTED_KEYS:
        problems.append(f"キーの並びが {EXPECTED_KEYS} と違います: {keys}")
        # 型の検査はキーが揃っている時だけ意味がある
        return problems
    ok = obj["ok"]
    winner = obj["winner"]
    draw = obj["draw"]
    if ok is not True:
        problems.append(f"ok は true の真偽値である必要があります: {ok!r}")
    winner_is_int = isinstance(winner, int) and not isinstance(winner, bool)
    if not (winner is None or (winner_is_int and winner in VALID_WINNERS)):
        problems.append(f"winner は 0 か 1 か null である必要があります: {winner!r}")
    if not isinstance(draw, bool):
        problems.append(f"draw は真偽値である必要があります: {draw!r}")
    elif draw is True and winner is not None:
        problems.append(f"draw が true の時 winner は null である必要があります: {winner!r}")
    elif draw is False and winner is None:
        problems.append("draw が false の時 winner は 0 か 1 である必要があります")
    return problems


def check_spec(spec_path: Path) -> list[str]:
    """{
      "責務": { "check_spec": "仕様書を読み、対戦結果の例の形の食い違いを返す" },
      "引数": { "spec_path": "仕様書のパス" },
      "戻り値": { "problems": "食い違いの説明の並び。空なら一致" },
      "エラー": { "SpecReadError": "仕様書が読めない、または例が読めない時" }
    }
    """
    try:
        spec_text = spec_path.read_text(encoding="utf-8")
    except OSError as exc:
        raise SpecReadError(f"仕様書が読めません: {spec_path}: {exc}") from exc
    example_text = extract_example_text(spec_text)
    obj = parse_example(example_text)
    return check_shape(example_text, obj)


def main(argv: list[str] | None = None) -> int:
    """{
      "責務": { "main": "既定の仕様書（または引数のパス）を検査し、結果を標準出力と終了コードで返す" },
      "引数": { "argv": "コマンドライン引数。先頭に仕様書のパスを1つ任意で渡せる" },
      "戻り値": { "code": "0 は一致、1 は食い違い、2 は読めない時" }
    }
    """
    args = sys.argv[1:] if argv is None else argv
    spec_path = Path(args[0]) if args else DEFAULT_SPEC
    try:
        problems = check_spec(spec_path)
    except SpecReadError as exc:
        print(f"読めません: {exc}", file=sys.stderr)
        return EXIT_READ_ERROR
    if problems:
        for problem in problems:
            print(f"食い違い: {problem}")
        return EXIT_MISMATCH
    print("OK: 対戦結果の応答の形は仕様の例と一致します")
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
