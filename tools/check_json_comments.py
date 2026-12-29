"""JSON風コメントが json.loads で読めるかを検査するツール（読み取りのみ）。

対象は core/, runtime/, app/, tools/ 配下の .hpp, .cpp, .h, .py。
C++ は /* ... */ のうち中身が { で始まるもの、Python は # の連続行のうち中身が { で始まるものを検査する。

実行モード:
- 引数なし: 全違反を表示する（違反があれば終了コード 1）。
- --write-baseline PATH: 現在の違反を基準ファイルに書き出す（終了コード 0）。
- --baseline PATH: 基準ファイルに無い新規の違反だけを表示する（新規があれば 1、無ければ 0）。
基準は「ファイル名」と「コメントの最初の内容行」で違反を識別し、行番号には依存しない。
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path
from typing import List, NamedTuple, Optional, Tuple

# 検査対象のディレクトリ（リポジトリ直下からの相対パス）
_TARGET_DIRS: Tuple[str, ...] = ("core", "runtime", "app", "tools")
# C++ として扱う拡張子
_CPP_SUFFIXES: Tuple[str, ...] = (".hpp", ".cpp", ".h")
# Python として扱う拡張子
_PY_SUFFIXES: Tuple[str, ...] = (".py",)
# 内訳表示で出す上位件数
_TOP_FILE_COUNT = 10
# /* ... */ の中身を取り出す正規表現（複数行に対応）
_CPP_BLOCK = re.compile(r"/\*(.*?)\*/", re.DOTALL)
# 基準ファイルで「パス」と「内容行」を区切る文字（内容行には現れないタブ）
_BASELINE_SEPARATOR = "\t"


# {
#   "責務": "1件の違反を保持する",
#   "処理": "表示と集計に必要な場所と理由に、基準照合用の識別子を加えて持つ",
#   "フィールド": {
#     "path": "リポジトリ直下からの相対パス（POSIX形式）",
#     "line": "ブロックの開始行（1始まり）",
#     "reason": "違反理由",
#     "key": "コメントの最初の内容行（基準照合用。行番号を含まない）"
#   }
# }
class Violation(NamedTuple):
    path: str
    line: int
    reason: str
    key: str


# {
#   "責務": "走査結果（対象ブロック数と違反一覧）を保持する",
#   "処理": "scan_repo の戻り値として使う",
#   "フィールド": {
#     "block_count": "JSON風と判定された対象ブロックの数",
#     "violations": "違反の一覧"
#   }
# }
class ScanResult(NamedTuple):
    block_count: int
    violations: List[Violation]


# {
#   "責務": "C++ ソースから JSON風の /* ... */ ブロックを抽出する",
#   "処理": "各ブロックの各行から先頭の空白と * を除き、中身が { で始まるものだけ返す",
#   "引数": {
#     "text": "C++ ソースの全文"
#   },
#   "戻り値": "(開始行, 正規化した中身) のリスト。開始行は /* の行（1始まり）"
# }
def extract_cpp_blocks(text: str) -> List[Tuple[int, str]]:
    blocks: List[Tuple[int, str]] = []
    for match in _CPP_BLOCK.finditer(text):
        lines = [re.sub(r"^\s*\*?", "", line) for line in match.group(1).split("\n")]
        content = "\n".join(lines).strip()
        if content.startswith("{"):
            start_line = text.count("\n", 0, match.start()) + 1
            blocks.append((start_line, content))
    return blocks


# {
#   "責務": "Python ソースから JSON風の # ブロックを抽出する",
#   "処理": "# で始まる連続行をひとまとめにし、中身が { で始まるものだけ返す",
#   "引数": {
#     "text": "Python ソースの全文"
#   },
#   "戻り値": "(開始行, 正規化した中身) のリスト。開始行は先頭の # の行（1始まり）"
# }
def extract_python_blocks(text: str) -> List[Tuple[int, str]]:
    blocks: List[Tuple[int, str]] = []
    run: List[Tuple[int, str]] = []
    for line_no, raw in enumerate(text.splitlines(), 1):
        stripped = raw.strip()
        if stripped.startswith("#"):
            run.append((line_no, stripped[1:]))
            continue
        _flush_python_run(run, blocks)
        run = []
    _flush_python_run(run, blocks)
    return blocks


# {
#   "責務": "連続する # 行の塊を JSON風ブロックなら blocks に追加する",
#   "処理": "塊の中身を改行で連結し、先頭が { なら開始行と中身を追加する",
#   "引数": {
#     "run": "(行番号, # を除いた行) の連続した塊",
#     "blocks": "抽出結果を追加する先のリスト"
#   },
#   "戻り値": "なし。blocks を直接更新する",
#   "副作用": "blocks を変更する"
# }
def _flush_python_run(
    run: List[Tuple[int, str]], blocks: List[Tuple[int, str]]
) -> None:
    if not run:
        return
    content = "\n".join(text for _, text in run).strip()
    if content.startswith("{"):
        blocks.append((run[0][0], content))


# {
#   "責務": "JSON風ブロックの中身が json.loads で読めるかを判定する",
#   "処理": "json.loads を試し、失敗したら理由の文字列を返す",
#   "引数": {
#     "content": "抽出済みのブロックの中身"
#   },
#   "戻り値": "問題がなければ None、違反なら理由の文字列",
#   "エラー": "JSONDecodeError は捕捉して理由に変換する"
# }
def check_block(content: str) -> Optional[str]:
    try:
        json.loads(content)
    except json.JSONDecodeError as error:
        return f"JSONとして不正です: {error.msg}（ブロック内 {error.lineno}行 {error.colno}桁）"
    return None


# {
#   "責務": "JSON風ブロックの違反を基準照合用の識別子で表す",
#   "処理": "中身を行に分け、空行と { だけの行を除いた最初の行を返す。そのような行が無ければ最初の行を返す",
#   "引数": {
#     "content": "抽出済みのブロックの中身（先頭が {）"
#   },
#   "戻り値": "最初の内容行（前後の空白を除き、タブは空白に置換した文字列）。行番号は含まない",
#   "補足": "先頭の { だけの行は全ブロック共通なので飛ばす。行番号に依存しないため、行がずれても同じ識別子になる"
# }
def comment_key(content: str) -> str:
    lines = [line.strip() for line in content.split("\n")]
    meaningful = [line for line in lines if line and line != "{"]
    chosen = meaningful[0] if meaningful else (lines[0] if lines else "")
    return chosen.replace("\t", " ")


# {
#   "責務": "1ファイルの JSON風ブロックを検査する",
#   "処理": "拡張子に応じて抽出方法を選び、各ブロックを check_block で判定する",
#   "引数": {
#     "path": "検査するファイルの絶対パス",
#     "root": "リポジトリ直下のパス（表示用の相対パスを作るため）"
#   },
#   "戻り値": "(対象ブロック数, 違反の一覧) のタプル"
# }
def scan_file(path: Path, root: Path) -> Tuple[int, List[Violation]]:
    text = path.read_text(encoding="utf-8", errors="replace")
    if path.suffix in _CPP_SUFFIXES:
        blocks = extract_cpp_blocks(text)
    else:
        blocks = extract_python_blocks(text)
    rel = path.relative_to(root).as_posix()
    violations: List[Violation] = []
    for line, content in blocks:
        reason = check_block(content)
        if reason is not None:
            violations.append(Violation(rel, line, reason, comment_key(content)))
    return len(blocks), violations


# {
#   "責務": "検査対象の .hpp, .cpp, .h, .py ファイルを列挙する",
#   "処理": "_TARGET_DIRS の下を再帰的に走査し、対象拡張子のファイルをパス順に返す",
#   "引数": {
#     "root": "リポジトリ直下のパス"
#   },
#   "戻り値": "対象ファイルの絶対パスのリスト（パス順）"
# }
def iter_target_files(root: Path) -> List[Path]:
    files: List[Path] = []
    for dir_name in _TARGET_DIRS:
        base = root / dir_name
        if not base.is_dir():
            continue
        for path in base.rglob("*"):
            if path.is_file() and path.suffix in _CPP_SUFFIXES + _PY_SUFFIXES:
                files.append(path)
    return sorted(files)


# {
#   "責務": "リポジトリ全体の JSON風コメントを検査する",
#   "処理": "対象ファイルを順に scan_file にかけ、ブロック数と違反を合計する",
#   "引数": {
#     "root": "リポジトリ直下のパス"
#   },
#   "戻り値": "ScanResult（対象ブロック数と違反一覧）"
# }
def scan_repo(root: Path) -> ScanResult:
    block_count = 0
    violations: List[Violation] = []
    for path in iter_target_files(root):
        count, found = scan_file(path, root)
        block_count += count
        violations.extend(found)
    return ScanResult(block_count, violations)


# {
#   "責務": "検査結果を表示用の行に整形する",
#   "処理": "違反を「ファイル:行: 理由」で並べ、ファイル別の上位件数を付け、最後に件数の要約を置く",
#   "引数": {
#     "result": "scan_repo の戻り値"
#   },
#   "戻り値": "表示する行のリスト（最後の行が要約）"
# }
def format_report(result: ScanResult) -> List[str]:
    lines = [f"{v.path}:{v.line}: {v.reason}" for v in result.violations]
    counts = Counter(v.path for v in result.violations)
    if counts:
        lines.append(
            f"ファイル別内訳（違反 {len(counts)} ファイル、上位{_TOP_FILE_COUNT}件）:"
        )
        ranked = sorted(counts.items(), key=lambda item: (-item[1], item[0]))
        for path, count in ranked[:_TOP_FILE_COUNT]:
            lines.append(f"  {count:>4} {path}")
    lines.append(
        f"違反 {len(result.violations)} 件 / 対象ブロック {result.block_count} 件"
    )
    return lines


# {
#   "責務": "基準ファイルの書き出しに使う違反の行を作る",
#   "処理": "各違反を「パス・タブ・内容行」の文字列にし、並べ替えて返す",
#   "引数": {
#     "result": "scan_repo の戻り値"
#   },
#   "戻り値": "基準ファイルの1行ずつの文字列のリスト（並べ替え済み、重複を含む）"
# }
def baseline_entries(result: ScanResult) -> List[str]:
    return sorted(f"{v.path}{_BASELINE_SEPARATOR}{v.key}" for v in result.violations)


# {
#   "責務": "違反の一覧を基準ファイルに書き出す",
#   "処理": "baseline_entries の各行を1行ずつ UTF-8 で書く",
#   "引数": {
#     "result": "scan_repo の戻り値",
#     "path": "書き出し先のファイル"
#   },
#   "戻り値": "なし",
#   "副作用": "path のファイルを上書きする"
# }
def write_baseline(result: ScanResult, path: Path) -> None:
    text = "".join(f"{entry}\n" for entry in baseline_entries(result))
    path.write_text(text, encoding="utf-8")


# {
#   "責務": "基準ファイルを読み、許容する違反の件数を求める",
#   "処理": "空行を飛ばし、タブで分けて (パス, 内容行) の件数を数える",
#   "引数": {
#     "path": "基準ファイルのパス"
#   },
#   "戻り値": "(パス, 内容行) をキーとし、件数を値とする Counter",
#   "エラー": "タブを含まない行があれば ValueError を送出する。読めない場合は OSError"
# }
def read_baseline(path: Path) -> Counter:
    allowed: Counter = Counter()
    for raw in path.read_text(encoding="utf-8").splitlines():
        if not raw.strip():
            continue
        rel, separator, key = raw.partition(_BASELINE_SEPARATOR)
        if not separator:
            raise ValueError(f"基準ファイルの行が不正です: {raw}")
        allowed[(rel, key)] += 1
    return allowed


# {
#   "責務": "基準に無い新規の違反だけを選ぶ",
#   "処理": "基準の件数を消費しながら違反を順に照合し、残りが無い違反を新規とする。基準にしかない件数も数える",
#   "引数": {
#     "result": "scan_repo の戻り値",
#     "baseline": "read_baseline の戻り値"
#   },
#   "戻り値": "(新規の違反の一覧, 基準から解消された件数) のタプル",
#   "補足": "同じ識別子が複数ある場合は件数で比べるため、同じ内容の違反が増えたときだけ新規になる"
# }
def new_violations(
    result: ScanResult, baseline: Counter
) -> Tuple[List[Violation], int]:
    remaining = Counter(baseline)
    new: List[Violation] = []
    for violation in result.violations:
        identity = (violation.path, violation.key)
        if remaining[identity] > 0:
            remaining[identity] -= 1
        else:
            new.append(violation)
    resolved = sum(count for count in remaining.values() if count > 0)
    return new, resolved


# {
#   "責務": "基準との差分を表示用の行に整形する",
#   "処理": "新規の違反を「ファイル:行: 理由」で並べ、解消件数と要約を付ける",
#   "引数": {
#     "result": "scan_repo の戻り値",
#     "new": "new_violations の新規の違反の一覧",
#     "resolved": "new_violations の基準から解消された件数"
#   },
#   "戻り値": "表示する行のリスト（最後の行が要約）"
# }
def format_baseline_report(
    result: ScanResult, new: List[Violation], resolved: int
) -> List[str]:
    lines = [f"{v.path}:{v.line}: {v.reason}" for v in new]
    if new:
        lines.append(
            "新規の違反があります。修正するか、--write-baseline で基準を作り直してください。"
        )
    if resolved:
        lines.append(
            f"基準から解消された違反 {resolved} 件（--write-baseline で基準を更新できます）"
        )
    lines.append(
        f"新規の違反 {len(new)} 件 / 現在の違反 {len(result.violations)} 件 / 対象ブロック {result.block_count} 件"
    )
    return lines


# {
#   "責務": "リポジトリ直下を検査し、結果を表示して終了コードを返す",
#   "処理": "引数に応じて、全違反の表示、基準の書き出し、基準との差分の表示のいずれかを行う",
#   "引数": {
#     "argv": "コマンドライン引数のリスト。None なら sys.argv を使う",
#     "root": "検査するリポジトリ直下のパス。None なら このファイルの位置から求める"
#   },
#   "戻り値": "違反（引数なしなら全違反、--baseline なら新規の違反）があれば 1、なければ 0。基準を読めない場合は 2",
#   "副作用": "--write-baseline 指定時は基準ファイルを書き出す"
# }
def main(argv: Optional[List[str]] = None, root: Optional[Path] = None) -> int:
    parser = argparse.ArgumentParser(
        description="JSON風コメントの検査（基準との差分にも対応）"
    )
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument(
        "--baseline",
        type=Path,
        metavar="PATH",
        help="基準ファイルと比べ、新規の違反だけ報告する",
    )
    mode.add_argument(
        "--write-baseline",
        type=Path,
        metavar="PATH",
        help="現在の違反を基準ファイルに書き出す",
    )
    args = parser.parse_args(argv)
    if root is None:
        root = Path(__file__).resolve().parent.parent
    result = scan_repo(root)
    if args.write_baseline is not None:
        write_baseline(result, args.write_baseline)
        print(
            f"基準を書き出しました: {args.write_baseline}（違反 {len(result.violations)} 件）"
        )
        return 0
    if args.baseline is not None:
        try:
            allowed = read_baseline(args.baseline)
        except (OSError, ValueError) as error:
            print(f"基準ファイルを読めません: {error}", file=sys.stderr)
            return 2
        new, resolved = new_violations(result, allowed)
        for line in format_baseline_report(result, new, resolved):
            print(line)
        return 1 if new else 0
    for line in format_report(result):
        print(line)
    return 1 if result.violations else 0


if __name__ == "__main__":
    sys.exit(main())
