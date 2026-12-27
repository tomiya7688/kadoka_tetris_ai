# 配布物の署名とArtifact Attestation

## 要約

- 目的: 利用者へ渡る最終成果物の真正性を、SHA-256と GitHub Artifact Attestation で検証可能にする。
- 状態: 部分実装（Windows portable zip の Attestation まで。Authenticode 署名は CI 手順を実装済みで、証明書の secret が無い間は飛ばして警告）
- 最終確認日: 2026-12-24
- 親ページ: [設計書の目次](README.md)
- 関連: [Issue優先度整理](機能説明/Issue優先度整理.md)、[CIランナーの対象CA除外](ci-trust-remediation.md)、[PythonのCA bundle監査](python-trust.md)

Issue #96 の対応です。配布する最終成果物（今は Windows portable zip）に、GitHub Actions の OIDC で発行する Artifact Attestation を付けます。SHA-256 マニフェストも同じく attestation の対象にします。秘密鍵や証明書はリポジトリに置きません。署名・検証に失敗した成果物は下書きReleaseへ載せません。

## 成果物の一覧

2026-12-24 時点で、このリポジトリが生成・公開する成果物を次のとおり確認しました。`git ls-files` と `.github/workflows` と `build.bat` を根拠にしています。

| 成果物 | 生成元 | 配布 | 真正性の方式 | 状態 |
|--------|--------|------|--------------|------|
| `KadokaTetrisAI-windows.zip`（PyInstaller の onedir を zip 化） | `build.bat`、[release-attestation.yml](../.github/workflows/release-attestation.yml) | 下書きRelease（人が公開） | Artifact Attestation（zip 自体を対象） | 部分実装。Authenticode は鍵がある時だけ署名（未確認） |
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

## 署名（Authenticode・設計）

この節は、Windows の exe・dll・pyd に付ける Authenticode 署名の CI 手順です。手順は [release-attestation.yml](../.github/workflows/release-attestation.yml) の `build` ジョブに入っています。署名用 secret が無い時は署名を飛ばし、警告を出します（失敗させません）。実際の署名の成否は、証明書を用意して CI を実行するまで未確認です。鍵・証明書・パスワードの値は、この設計書にもリポジトリにも書きません。

### 対象と範囲

- 対象: zip に入る PE ファイル（`dist/KadokaTetrisAI` 配下の `*.exe`・`*.dll`・`*.pyd`）。一覧は未確認です（下記）。
- zip 自体と SHA256SUMS.txt は PE ではないため、Authenticode の対象外です。これらは既存の Artifact Attestation で守ります。
- 署名は zip 化の前に行います。そのため、attestation の対象である zip の中に署名済みの exe が入ります。

### シークレットと変数（設計案）

| 名前 | 種類 | 中身 | 状態 |
|------|------|------|------|
| `WINDOWS_SIGN_PFX_BASE64` | secret | 証明書（PFX）を base64 化した値 | 未作成。証明書は外部で用意。両方の secret が揃った時だけ署名する |
| `WINDOWS_SIGN_PFX_PASSWORD` | secret | PFX のパスワード | 未作成 |
| `WINDOWS_TIMESTAMP_URL` | variable | RFC 3161 タイムスタンプサーバーの URL | 秘密ではない。提供元は未確認 |

- 署名の手順は `release` という GitHub Environment で実行し、承認者・タグだけという保護ルールを付ける方針です。Environment の有無は未確認です。
- PFX の代わりに、HSM や管理された署名サービスを使う選択肢もあります。どちらにするかは未決定です。その場合、シークレットの名前は変わります。
- signtool の `/p` は、パスワードをコマンドラインに載せます。公式文書もログや履歴への露出を避けるよう求めています。そのため、値は環境変数で渡し、ログにはマスクをかけます。

### 署名の手順

`build` ジョブで、`build.bat` の後、zip 化の前に行います（workflow 実装済み）。

0. `tools/check_authenticode.py --decide` が `WINDOWS_SIGN_PFX_BASE64` と `WINDOWS_SIGN_PFX_PASSWORD` の両方の有無を判定します。揃わなければ `enabled=false` となり、署名と検証の step は動かず、警告 step が `::warning::` を出します。値は表示しません。
1. `signtool.exe`（Windows SDK の x64 版）を `Windows Kits\10\bin` 配下から探し、最新の版を使います。hosted runner での場所と版は未確認です。
2. `WINDOWS_SIGN_PFX_BASE64` を `RUNNER_TEMP` 配下の一時ファイルに復元します。
3. 署名とタイムスタンプを 1 回の `signtool sign` で行います（PE ファイルごとに同じ呼び出しを使います）。

   ```
   signtool sign /f <復元したPFX> /p <WINDOWS_SIGN_PFX_PASSWORD の値> /fd SHA256 /tr <WINDOWS_TIMESTAMP_URL> /td SHA256 <PEファイル>
   ```

   - `/fd SHA256` は署名のダイジェストに SHA-256 を使います。SHA-1 だけの署名は使いません。
   - `/tr` と `/td SHA256` は RFC 3161 のタイムスタンプを付けます。公式文書は、古い Authenticode のタイムスタンプ（`/t`）より RFC 3161 を勧めています。
   - タイムスタンプが無いと、証明書の期限切れ後に署名が無効になります。そのため、タイムスタンプは必須とします。
4. 検証します。各 PE ファイルに `signtool verify /pa /v /tw <PEファイル>` を実行します。
   - `/pa` は既定の Authenticode 検証の方針を使います。
   - `/tw` は、タイムスタンプが無い署名を警告にします。
   - 終了コードは、0 が成功、1 が失敗、2 が警告です。公式文書は、リリースの流れでは警告を失敗として扱うよう勧めています。この設計では 0 以外を失敗とします。
5. 復元した PFX を `if: always()` の step で削除します。
6. 以降は既存の流れのとおりです（zip 化、SHA-256、attest、verify、下書きRelease）。

### 失敗時の扱い

| 事象 | 扱い |
|------|------|
| 署名用 secret が無い | 署名を飛ばし、警告を出す。ジョブは失敗させない（未署名の配布物になるため、公開前に人が確認する） |
| secret は揃うが `WINDOWS_TIMESTAMP_URL` が無い | 署名の手前で失敗させる。タイムスタンプ無しでは署名しない |
| PFX の復元失敗、パスワード誤り、証明書の期限切れ | ジョブを失敗させる。未署名の成果物を作らない |
| タイムスタンプサーバーが応答しない | ジョブを失敗させる。タイムスタンプ無しで続行しない。同じタグで `workflow_dispatch` を再実行する |
| `signtool verify` が 0 以外（警告の 2 を含む） | ジョブを失敗させる |
| PE ファイルの一部だけ署名に失敗 | 全体を失敗にする。一部だけ署名された配布物を出さない |
| 証明書の漏えいが疑われる | 証明書を失効させ、シークレットを更新する。再署名は新しい証明書で行う |

- `build` が失敗すると、attest・verify・publish は動きません。下書きReleaseは作られません。
- このワークフローは `push`（タグ）と `workflow_dispatch` だけで動きます。fork からの PR では secrets が渡らないため、署名は行えず失敗します。

### 確認状況

確認に使った公式文書（Microsoft Learn、2026-12-24 に取得）:

1. 「Use signtool to sign a file」（`using-signtool-to-sign-a-file`）: `/fd SHA256 /tr … /td SHA256` の例、`signtool verify /pa /v` の例、終了コード 0・1・2、`/f` と `/p` の注意。
2. 「SignTool.exe（signtool）」のリファレンス: `/tr` は RFC 3161 サーバーの URL、`/tw` の意味、`/td` 省略時の警告。
3. 「Time Stamping Authenticode Signatures」: `/fd SHA256`、RFC 3161 の推奨、タイムスタンプを必ず付けること。

未確認（7件）:

1. 証明書の種類と入手先（OV・EV・HSM・クラウド署名）、その費用と運用。
2. タイムスタンプサーバーの提供元と可用性。公式文書の URL は例です。
3. GitHub-hosted `windows-latest` に signtool があるか、PATH と版。
4. `/p` によるパスワードの露出リスク（同じランナー内の他プロセスから見えるか）。
5. `release` Environment の保護ルールの有無（リポジトリ設定は未確認）。
6. zip 内の PE 一覧（`build.bat` の出力に exe・dll・pyd 以外が無いか）。
7. 署名用 secret が無いまま公開された場合の扱い。現在は警告で飛ばすため、未署名の配布物が出る可能性があります。公開を止める条件を人が決めます。

### 次の作業

- 証明書と、タイムスタンプの提供元を決める（人が判断する事項）。secret と variable を登録する。
- 判定は `tools/check_authenticode.py`（テスト: `tests/test_check_authenticode.py`）で行います。PE の証明書テーブルの有無と、secret の揃い具合を確かめます。
- 完了条件「CI で署名・attestation の検証が成功する」は、証明書を登録してタグを作ったあとに確かめる。

## 検査

`python3 tools/check_release_attestation.py` は次を確かめます。

- workflow にタグ起動、attestation 発行、SHA-256、`gh attestation verify`、必要な権限、下書き公開があること
- publish ジョブが verify の後にだけ動くこと
- 追跡中のファイルに `.pfx`・`.p12`・`.jks`・`.keystore`・`.key`・`.p8` が無いこと
- 署名の判定（`python3 tools/check_authenticode.py --dir <dir> --require-signed`）は、CI で署名後の exe・dll・pyd の証明書テーブルを確かめます。テストは `python3 -m unittest tests.test_check_authenticode` です。
- この設計書が検証手順・完了条件の対応・未解決の見出しを持つこと

この検査は workflow の文字列を見るだけです。実際の署名・attestation の成否は、GitHub Actions の実行結果で確かめます。

## 完了条件の対応

Issue #96 の完了条件と、今の状態は次のとおりです。

| 完了条件 | 状態 | 根拠 |
|----------|------|------|
| 成果物の種類を列挙した | 充足 | 本書「成果物の一覧」 |
| 各成果物に適した署名・attestation を実装した | 部分 | Windows zip と SHA256SUMS.txt は attestation。Authenticode は手順実装済み、証明書待ち |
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
