"""JSON風コメントが json.loads で読めるかを検査するツール（読み取りのみ）。

対象は core/, runtime/, app/, tools/ 配下の .hpp, .cpp, .h, .py。
C++ は /* ... */ のうち中身が { で始まるもの、Python は # の連続行のうち中身が { で始まるものを検査する。
"""

from __future__ import annotations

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


# {
#   "責務": "1件の違反を保持する",
#   "処理": "表示と集計に必要な場所と理由をそのまま持つ",
#   "フィールド": {
#     "path": "リポジトリ直下からの相対パス（POSIX形式）",
#     "line": "ブロックの開始行（1始まり）",
#     "reason": "違反理由"
#   }
# }
class Violation(NamedTuple):
    path: str
    line: int
    reason: str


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
def _flush_python_run(run: List[Tuple[int, str]], blocks: List[Tuple[int, str]]) -> None:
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
            violations.append(Violation(rel, line, reason))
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
        lines.append(f"ファイル別内訳（違反 {len(counts)} ファイル、上位{_TOP_FILE_COUNT}件）:")
        ranked = sorted(counts.items(), key=lambda item: (-item[1], item[0]))
        for path, count in ranked[:_TOP_FILE_COUNT]:
            lines.append(f"  {count:>4} {path}")
    lines.append(f"違反 {len(result.violations)} 件 / 対象ブロック {result.block_count} 件")
    return lines


# {
#   "責務": "リポジトリ直下を検査し、結果を表示して終了コードを返す",
#   "処理": "このファイルの位置からリポジトリ直下を求め、scan_repo と format_report を実行する",
#   "引数": {},
#   "戻り値": "違反があれば 1、なければ 0"
# }
def main() -> int:
    root = Path(__file__).resolve().parent.parent
    result = scan_repo(root)
    for line in format_report(result):
        print(line)
    return 1 if result.violations else 0


if __name__ == "__main__":
    sys.exit(main())
