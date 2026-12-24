# 配布物の署名とArtifact Attestation

## 要約

- 目的: 利用者へ渡る最終成果物の真正性を、SHA-256と GitHub Artifact Attestation で検証可能にする。
- 状態: 部分実装（Windows portable zip の Attestation まで。Authenticode 署名は未対応）
- 最終確認日: 2026-12-24
- 親ページ: [設計書の目次](README.md)
- 関連: [Issue優先度整理](機能説明/Issue優先度整理.md)、[CIランナーの対象CA除外](ci-trust-remediation.md)、[PythonのCA bundle監査](python-trust.md)

Issue #96 の対応です。配布する最終成果物（今は Windows portable zip）に、GitHub Actions の OIDC で発行する Artifact Attestation を付けます。SHA-256 マニフェストも同じく attestation の対象にします。秘密鍵や証明書はリポジトリに置きません。署名・検証に失敗した成果物は下書きReleaseへ載せません。

## 成果物の一覧

2026-12-24 時点で、このリポジトリが生成・公開する成果物を次のとおり確認しました。`git ls-files` と `.github/workflows` と `build.bat` を根拠にしています。

| 成果物 | 生成元 | 配布 | 真正性の方式 | 状態 |
|--------|--------|------|--------------|------|
| `KadokaTetrisAI-windows.zip`（PyInstaller の onedir を zip 化） | `build.bat`、[release-attestation.yml](../.github/workflows/release-attestation.yml) | 下書きRelease（人が公開） | Artifact Attestation（zip 自体を対象） | 部分実装。Authenticode は未対応 |
| `SHA256SUMS.txt`（zip の SHA-256 マニフェスト） | release-attestation.yml | 下書きRelease | Artifact Attestation（マニフェスト自体を対象） | 実装済み（初回のCI実行待ち） |
| C++ の DLL・EXE（`build-cpp/Release`） | `cmake` | 配布しない（CI の試験・smoke test のみ） | 対象外 | 配布していないため対象外 |
| Python の wheel・sdist | なし（`pyproject.toml` に `[project]` が無い） | 配布しない | 対象外 | 生成していない |
| macOS の .app・.pkg・.dmg、Android の APK・AAB、container image、NuGet・npm・crate | なし | 配布しない | 対象外 | 生成していない |

`windows-build.yml` は Windows の portable 配布を CI 上で作り、artifact として保存します。これは PR の検査用で、利用者へ渡す経路ではありません。利用者へ渡す経路は release-attestation.yml の下書きReleaseです。

## 既存成果物の調査

- 2026-12-24 に `gh api repos/tomiya7688/kadoka_tetris_ai/releases` と `.../tags` を確認しました。公開Releaseは 0 件、タグは 0 件です。
- したがって、利用者へ渡って署名も attestation も無い現行成果物はありません。
- 将来の配布物は、このワークフローを経由するものだけにします。

## 検証手順

利用者は、ダウンロードした zip と SHA256SUMS.txt を次の手順で確認してください。

1. SHA-256 を照合します。マニフェストと zip を同じフォルダに置き、次を実行します。

   ```bash
   sha256sum -c SHA256SUMS.txt
   ```

   `KadokaTetrisAI-windows.zip: OK` と表示されれば、マニフェストと一致します。

2. GitHub CLI で Attestation を検証します。`<owner>/<repo>` は配布元のリポジトリに置き換えてください。

   ```bash
   gh attestation verify KadokaTetrisAI-windows.zip --repo <owner>/<repo>
   gh attestation verify SHA256SUMS.txt --repo <owner>/<repo>
   ```

   検証に成功すると、成果物がこのリポジトリの GitHub Actions（release-attestation.yml）で作られたことを確認できます。

3. Windows の Authenticode 署名は、現時点では付いていません。Windows の SmartScreen や発行元の表示は、この検証の代わりになりません。

## ワークフローの流れ

[release-attestation.yml](../.github/workflows/release-attestation.yml) は次の順に動きます。

1. `build`（windows-latest）: 既存の CA 除外・監査・C++ ビルド・`build.bat` を実行し、zip と SHA256SUMS.txt を作って `release-candidate` として保存します。
2. `attest`（ubuntu-24.04）: `actions/attest-build-provenance` で zip と SHA256SUMS.txt に attestation を付けます。権限は `id-token: write` と `attestations: write` だけです。
3. `verify`: `sha256sum -c` と `gh attestation verify` を両方のファイルに実行します。失敗すると後続の publish は動きません。
4. `publish`: タグ（`v*`）起動の時だけ、検証済みの2ファイルを下書きReleaseに載せます。`--draft` のため、公開は人が行います。

## 検査

`python3 tools/check_release_attestation.py` は次を確かめます。

- workflow にタグ起動、attestation 発行、SHA-256、`gh attestation verify`、必要な権限、下書き公開があること
- publish ジョブが verify の後にだけ動くこと
- 追跡中のファイルに `.pfx`・`.p12`・`.jks`・`.keystore`・`.key`・`.p8` が無いこと
- この設計書が検証手順・完了条件の対応・未解決の見出しを持つこと

この検査は workflow の文字列を見るだけです。実際の署名・attestation の成否は、GitHub Actions の実行結果で確かめます。

## 完了条件の対応

Issue #96 の完了条件と、今の状態は次のとおりです。

| 完了条件 | 状態 | 根拠 |
|----------|------|------|
| 成果物の種類を列挙した | 充足 | 本書「成果物の一覧」 |
| 各成果物に適した署名・attestation を実装した | 部分 | Windows zip と SHA256SUMS.txt は attestation。Authenticode 未対応 |
| 最終成果物自体の SHA-256 と真正性を検証できる | 充足（CI 実行後） | `sha256sum -c` と `gh attestation verify`。初回実行は未確認 |
| CI で署名・attestation の検証が成功する | 未確認 | release-attestation.yml の verify ジョブが初回タグ・手動実行で成功する必要がある |
| 鍵・証明書の秘密情報がリポジトリに存在しない | 充足（検査済み） | `tools/check_release_attestation.py` の秘密ファイル検査 |
| ユーザー向けの検証手順が文書化されている | 充足 | 本書「検証手順」。Release notes は下書き作成時に本書へ誘導 |
| 現行の公開成果物の対応状況を確認した | 充足 | 本書「既存成果物の調査」（公開 Release 0 件） |

## 未解決

- Authenticode 署名（Windows）: 信頼された Code Signing 証明書と RFC 3161 タイムスタンプが必要です。証明書は外部で用意し、秘密鍵をリポジトリに置かない方針です。準備できるまで、Windows の発行元は Unknown のままです。自己署名証明書は一般配布の最終解にしません。
- Actions のバージョンは既存の workflow と同じタグ指定（`@v4`・`@v2`）です。コミットSHA への固定は未対応です。
- macOS（Developer ID・notarization）、Android（release key）、container、パッケージ公開は、この配布物がないため未対応です。新しい配布物を作る時に、この表へ追加してください。
- 本設計の CI は、まだ実行していません。初回の実行で verify が通るまで、Issue #96 は完了にしません。
- 目次（[docs/README.md](README.md)）への追加は、この作業では行っていません。
