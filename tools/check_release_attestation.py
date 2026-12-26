"""配布物の真正性に関する検査（標準ライブラリのみ・外部通信なし）。

使い方: python3 tools/check_release_attestation.py
検査:
  1. リリース用workflowに、タグ起動・Attestation・SHA-256・検証・下書き公開の要素があるか
  2. publishジョブが verify の後にだけ動くか
  3. 追跡中のファイルに、署名鍵・証明書の秘密ファイルが無いか
  4. 検証手順の設計書が存在し、必要な見出しを持つか
終了コード: 0=問題なし / 1=問題あり
"""

# モジュール: リリース配布の署名・Attestation要件をリポジトリの内容から検査するCLI。

import fnmatch
import os
import subprocess
import sys

WORKFLOW = ".github/workflows/release-attestation.yml"
DOC = "docs/release-attestation.md"
KEY_PATTERNS = ("*.pfx", "*.p12", "*.jks", "*.keystore", "*.key", "*.p8")
REQUIRED_WORKFLOW_TEXT = (
    ('tags:', "タグ起動（tags:）が無い"),
    ('"v*"', "タグのパターン v* が無い"),
    ("actions/attest-build-provenance@", "Artifact Attestation の発行手順が無い"),
    ("sha256sum", "SHA-256 マニフェストの作成・検査が無い"),
    ("gh attestation verify", "Attestation の検証手順が無い"),
    ("id-token: write", "OIDC の id-token 権限が無い"),
    ("attestations: write", "attestations 書込権限が無い"),
    ("--draft", "Release を下書きで作る設定が無い（自動公開の恐れ）"),
)
REQUIRED_DOC_HEADINGS = ("## 検証手順", "## 完了条件の対応", "## 未解決")


# {"責務":{"check_workflow":"リリース用workflowの必須要素と公開ゲートを検査する"},
#  "処理":["必須の文字列を順に確かめる","publishジョブの節を取り出す","publishジョブが verify を needs していることを確かめる"],
#  "引数":{"text":"workflowファイルの本文"},"戻り値":{"problems":"問題の説明の配列（空なら問題なし）"}}
def check_workflow(text):
    problems = []
    for needle, message in REQUIRED_WORKFLOW_TEXT:
        if needle not in text:
            problems.append(message)
    # publishジョブの節（publish: から次のジョブ名まで）を取り出す
    start = text.find("\n  publish:")
    if start < 0:
        problems.append("publishジョブが無い")
    else:
        section = text[start:]
        if "needs: verify" not in section:
            problems.append("publishジョブが verify の後に限定されていない")
    if "\n  verify:" not in text or "needs: attest" not in text:
        problems.append("verifyジョブが attest の後に置かれていない")
    return problems


# {"責務":{"check_key_files":"追跡ファイルに署名鍵・証明書の秘密ファイルが無いかを見る"},
#  "処理":["各パスのファイル名を取り出す","秘密ファイルの拡張子パターンと照合する"],
#  "引数":{"paths":"git ls-files で得た相対パス一覧"},"戻り値":{"problems":"見つかった秘密ファイルの説明の配列"}}
def check_key_files(paths):
    problems = []
    for path in paths:
        name = os.path.basename(path)
        if any(fnmatch.fnmatch(name.lower(), pat) for pat in KEY_PATTERNS):
            problems.append("秘密ファイルがリポジトリに含まれている: " + path)
    return problems


# {"責務":{"check_doc":"検証手順の設計書が必要な見出しを持つかを見る"},
#  "処理":["各必須見出しが本文にあるか確かめる","不足の見出しを集める"],
#  "引数":{"text":"設計書の本文"},"戻り値":{"problems":"不足の見出しの説明の配列"}}
def check_doc(text):
    return [
        "設計書に見出しがない: " + heading
        for heading in REQUIRED_DOC_HEADINGS
        if heading not in text
    ]


# {"責務":{"tracked_files":"Gitの追跡ファイル一覧を得る"},
#  "処理":["git ls-files を実行する","失敗時は空の一覧を返す"],
#  "引数":{},"戻り値":{"paths":"相対パスの配列"},
#  "エラー":{"git未導入・非リポジトリ":"空の配列を返す（検査は秘密ファイル以外を続ける）"}}
def tracked_files():
    try:
        out = subprocess.check_output(["git", "ls-files"], text=True, encoding="utf-8")
    except (OSError, subprocess.CalledProcessError):
        return []
    return [line for line in out.splitlines() if line]


# {"責務":{"main":"各検査を実行し結果と終了コードを返す"},
#  "処理":["workflowを読んで検査する","追跡ファイルの秘密ファイルを検査する","設計書を読んで検査する","問題を表示する"],
#  "引数":{"argv":"コマンドライン引数（未使用）"},"戻り値":{"code":"終了コード(0/1)"},
#  "副作用":{"stdout":"検査結果の表示"},
#  "エラー":{"ファイル欠落":"問題として数え、終了コード1を返す"}}
def main(argv):
    try:
        sys.stdout.reconfigure(encoding="utf-8")  # Windowsの文字化け対策
    except (AttributeError, ValueError):
        pass
    problems = []
    for path, check in ((WORKFLOW, check_workflow), (DOC, check_doc)):
        if not os.path.isfile(path):
            problems.append("ファイルがありません: " + path)
            continue
        with open(path, encoding="utf-8-sig") as handle:
            problems.extend(check(handle.read()))
    problems.extend(check_key_files(tracked_files()))
    for problem in problems:
        print("エラー: " + problem)
    print("結果: " + ("問題あり" if problems else "問題なし"))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
