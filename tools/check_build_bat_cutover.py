"""配布入口の切替計画の段階 3（build.bat の切替）の前提を、build.bat の内容から機械判定するスクリプト（標準ライブラリのみ・外部通信なし）。

使い方: python3 tools/check_build_bat_cutover.py [--bat build.bat のパス]
  --bat を省略時は、このスクリプトのあるリポジトリの build.bat を対象にする。
判定:
  切替前: build.bat の既定の経路（`:legacy` ラベルより前）に PyInstaller の呼出し（-m PyInstaller）が、コメント行以外にある。
  切替後: 既定の経路にそのような呼出しが無い（`:legacy` ラベル以降の旧版の手順は判定しない）。
終了コード: 切替前=0（判定のみ）/ 切替後=1（段階 3 の前提が満たされていない）/ build.bat が無い・オプションが不正=2。
"""

# モジュール: build.bat が旧 Python の配布（PyInstaller）を呼んでいるかを判定し、結果を表示するCLIの入口。

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BAT = ROOT / "build.bat"
BEFORE = "切替前"
AFTER = "切替後"
EXIT_BEFORE = 0
EXIT_AFTER = 1
EXIT_ERROR = 2
# PyInstaller の呼出し（例: "%PYTHON%" -m PyInstaller ^）を、大文字小文字を問わず探す
PYINSTALLER_CALL_RE = re.compile(r"-m\s+PyInstaller\b", re.IGNORECASE)
# バッチのコメント行（rem で始まる行、または :: で始まる行）
BATCH_COMMENT_RE = re.compile(r"^\s*(?:rem\b|::)", re.IGNORECASE)
# 旧版の手順を置く入口ラベル（build.bat legacy で飛ぶ先）。既定の経路はこの行より前
LEGACY_LABEL_RE = re.compile(r"^\s*:legacy\b", re.IGNORECASE)


# {"責務":"build.bat の既定の経路から、PyInstaller の呼出しがコメント行以外にあるかを判定する",
#  "処理":["行ごとに分ける","`:legacy` ラベルの行で打ち切る（以降は旧版の手順）","コメント行を除く","PyInstaller の呼出しを探す"],
#  "引数":{"text":"build.bat の全文"},
#  "戻り値":{"before_cutover":"既定の経路に呼出しがあれば True（切替前）、無ければ False（切替後）"}}
def has_pyinstaller_call(text):
    for line in text.splitlines():
        if LEGACY_LABEL_RE.match(line):
            break
        if BATCH_COMMENT_RE.match(line):
            continue
        if PYINSTALLER_CALL_RE.search(line):
            return True
    return False


# {"責務":"build.bat を読み、切替前か切替後かを表示し、終了コードを返す",
#  "処理":["引数を解釈する","build.bat を読む（無ければ終了コード 2）","判定結果を表示する"],
#  "引数":{"argv":"コマンドライン引数のリスト（None なら sys.argv を使う）"},
#  "戻り値":{"exit_code":"切替前=0、切替後=1、エラー=2"}}
def main(argv=None):
    parser = argparse.ArgumentParser(description="build.bat の切替前・切替後を判定する")
    parser.add_argument("--bat", type=Path, default=DEFAULT_BAT, help="判定する build.bat のパス")
    try:
        args = parser.parse_args(argv)
    except SystemExit:
        return EXIT_ERROR
    if not args.bat.is_file():
        print(f"build.bat が見つかりません: {args.bat}", file=sys.stderr)
        return EXIT_ERROR
    text = args.bat.read_text(encoding="utf-8")
    if has_pyinstaller_call(text):
        print(BEFORE)
        return EXIT_BEFORE
    print(AFTER)
    return EXIT_AFTER


if __name__ == "__main__":
    sys.exit(main())
