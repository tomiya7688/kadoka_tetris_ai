#!/usr/bin/env bash
# PR 前のローカル自己チェックを 1 回で実行する。
#
# 処理順:
#   1. cmake 構成と build（警告 0 を確認）
#   2. ctest
#   3. python3 tools/check_docs.py docs
#   4. python3 tools/check_links.py（変更のあった docs/*.md のみ）
#   5. python3 -m unittest で tests/test_learning_*.py を実行（無ければ省略）
#   6. pip 26.2.2 の一時 venv で tests/test_pip_trust_settings.py を実行（skip を残さないため）
#   7. python3 tools/check_unverified_index.py と tools/check_test_correspondence.py を実行
#   8. python3 -m unittest で tests/test_check_unverified_index.py と tests/test_check_test_correspondence.py を実行
#
# 失敗したら、その時点で終了コード 1 を返し、失敗した工程を 1 行で表示する。
# 全工程が通ったら終了コード 0 を返す。
#
# 環境変数:
#   KADOKA_PRECHECK_TMP  一時ファイルの置き場（既定: /tmp/claude-0/s/549143512286/scratchpad）
#   KADOKA_PRECHECK_BASE PR の比較元ブランチ（既定: origin/main。存在しなければ作業ツリーの差分のみ）

set -u

# 責務: 失敗工程を 1 行で表示し、終了コード 1 で終了する。
# 引数: $1 = 失敗した工程名
# 戻り値: なし（exit 1）
fail() {
    echo "[pre_pr_check] 失敗: $1"
    exit 1
}

# 責務: リポジトリルートへ移動し、一時ファイル置き場を準備する。
# 処理: スクリプトの 1 つ上をリポジトリルートとみなして cd し、一時ディレクトリを作る。
# 引数: なし
# 戻り値: なし（作成に失敗したら exit 1）
prepare() {
    ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)" || fail "初期化(リポジトリルート)"
    cd "$ROOT" || fail "初期化(cd)"
    TMP_DIR="${KADOKA_PRECHECK_TMP:-/tmp/claude-0/s/549143512286/scratchpad}"
    mkdir -p "$TMP_DIR" || fail "初期化(一時ディレクトリ)"
    BUILD_DIR="build-cpp"
    BASE_REF="${KADOKA_PRECHECK_BASE:-origin/main}"
}

# 責務: 変更のあった docs 配下の Markdown を列挙する。
# 処理: 作業ツリーの差分・未追跡ファイル・比較元からの差分を集め、docs/ 配下の .md だけを残す。
# 引数: なし
# 戻り値: 標準出力に 1 行 1 パス（重複なし、存在するファイルのみ）
changed_docs() {
    {
        git diff --name-only --diff-filter=ACMR HEAD 2>/dev/null
        git ls-files --others --exclude-standard 2>/dev/null
        if git rev-parse --verify --quiet "$BASE_REF" >/dev/null; then
            git diff --name-only --diff-filter=ACMR "$BASE_REF"...HEAD 2>/dev/null
        fi
    } | grep -E '^docs/.*\.md$' | sort -u | while read -r f; do
        [ -f "$f" ] && echo "$f"
    done
}

# 責務: 工程 1 と 2 を実行する（cmake 構成、build、警告 0 の確認、ctest）。
# 処理: cmake を構成し、build のログから warning を数え、0 件でなければ失敗にする。その後 ctest を実行する。
# 引数: なし
# 戻り値: なし（失敗時は fail で終了）
run_build_and_test() {
    local build_log="$TMP_DIR/pre_pr_build.log"
    local test_log="$TMP_DIR/pre_pr_ctest.log"

    echo "[pre_pr_check] 1/4 cmake 構成と build"
    cmake -S . -B "$BUILD_DIR" -DCMAKE_CXX_FLAGS="-Wall -Wextra" >"$build_log" 2>&1 \
        || fail "cmake 構成 (ログ: $build_log)"
    cmake --build "$BUILD_DIR" -j"$(nproc)" >>"$build_log" 2>&1 \
        || fail "build (ログ: $build_log)"
    local warnings
    warnings="$(grep -c 'warning:' "$build_log" || true)"
    if [ "$warnings" -ne 0 ]; then
        fail "build 警告 ${warnings} 件 (ログ: $build_log)"
    fi

    echo "[pre_pr_check] 2/4 ctest"
    ctest --test-dir "$BUILD_DIR" --output-on-failure -j"$(nproc)" >"$test_log" 2>&1 \
        || fail "ctest (ログ: $test_log)"
    tail -n 3 "$test_log"
}

# 責務: 工程 3 と 4 を実行する（docs 全体の検査、変更 docs のリンク検査）。
# 処理: check_docs.py を docs に対して実行する。変更のあった docs/*.md があれば check_links.py に渡す。
# 引数: なし
# 戻り値: なし（失敗時は fail で終了）
run_docs_checks() {
    echo "[pre_pr_check] 3/4 check_docs.py docs"
    python3 tools/check_docs.py docs || fail "check_docs.py docs"

    echo "[pre_pr_check] 4/4 check_links.py（変更のあった docs）"
    local targets
    targets="$(changed_docs)"
    if [ -z "$targets" ]; then
        echo "[pre_pr_check] 変更のある docs はありません。check_links.py は省略します。"
        return 0
    fi
    # shellcheck disable=SC2086
    python3 tools/check_links.py $targets >"$TMP_DIR/pre_pr_links.json" \
        || fail "check_links.py (結果: $TMP_DIR/pre_pr_links.json)"
}

# 責務: 学習のテスト（tests/test_learning_*.py）を unittest で実行する。
# 処理: tests/test_learning_*.py を集め、ファイルパスをモジュール名（tests.test_learning_*）に変換して python3 -m unittest に渡す。
#       該当ファイルが 1 つも無ければ、その旨を 1 行表示して成功扱いで戻る。
# 引数: なし
# 戻り値: なし（テスト失敗時は fail で終了）
run_learning_tests() {
    echo "[pre_pr_check] 5/5 学習のテスト（tests/test_learning_*.py）"
    local modules=()
    local path
    for path in tests/test_learning_*.py; do
        # glob が一致しない場合はリテラル文字列が残るため、実在確認で除外する
        [ -f "$path" ] || continue
        modules+=("${path%.py}")
    done
    if [ "${#modules[@]}" -eq 0 ]; then
        echo "[pre_pr_check] 学習のテストはありません。省略します。"
        return 0
    fi
    # パス区切りをモジュール区切りに変換する（tests/test_x.py → tests.test_x）
    local names=()
    local m
    for m in "${modules[@]}"; do
        names+=("${m//\//.}")
    done
    python3 -m unittest "${names[@]}" || fail "学習のテスト (unittest: ${names[*]})"
}

# 責務: pip 26.2.2 の一時 venv で pip 設定の信頼テストを全件実行する（pip 24.0 では 2 件が skip されるため）。
# 処理: 一時 venv を TMP_DIR 配下に作り（無ければ）、pip==26.2.2 を入れて PYTHONPATH=src の unittest を実行する。
#       venv は repo 外（TMP_DIR）にだけ作り、pip の設定値はログにも表示しない。
# 引数: なし
# 戻り値: なし（venv 作成・pip 取得・テスト失敗時は fail で終了）
run_pip_trust_tests() {
    echo "[pre_pr_check] 6/6 pip 26.2.2 の信頼テスト（tests/test_pip_trust_settings.py）"
    local venv="$TMP_DIR/pre_pr_pip_venv"
    local pip_log="$TMP_DIR/pre_pr_pip_install.log"
    if [ ! -x "$venv/bin/python" ]; then
        python3 -m venv "$venv" >"$pip_log" 2>&1 \
            || fail "venv 作成 (ログ: $pip_log)"
    fi
    "$venv/bin/python" -m pip install --quiet --disable-pip-version-check pip==26.2.2 >>"$pip_log" 2>&1 \
        || fail "pip 26.2.2 の取得 (ログ: $pip_log)"
    PYTHONPATH=src "$venv/bin/python" -m unittest tests.test_pip_trust_settings \
        || fail "pip 26.2.2 の信頼テスト (unittest: tests.test_pip_trust_settings)"
}

# 責務: 未検証の値の索引と、対応表のテスト名の検査を実行する。
# 処理: tools/check_unverified_index.py と tools/check_test_correspondence.py を順に実行し、どちらかが失敗すれば fail で終了する。
# 引数: なし
# 戻り値: なし（検査が失敗した時は fail で終了）
run_index_checks() {
    echo "[pre_pr_check] 7/7 検査（check_unverified_index.py と check_test_correspondence.py）"
    python3 tools/check_unverified_index.py || fail "check_unverified_index.py"
    python3 tools/check_test_correspondence.py || fail "check_test_correspondence.py"
}

# 責務: 上記 2 つの検査スクリプトのテストを unittest で実行する。
# 処理: tests.test_check_unverified_index と tests.test_check_test_correspondence を python3 -m unittest に渡す。
# 引数: なし
# 戻り値: なし（テスト失敗時は fail で終了）
run_index_check_tests() {
    echo "[pre_pr_check] 8/8 検査スクリプトのテスト（tests/test_check_unverified_index.py と tests/test_check_test_correspondence.py）"
    python3 -m unittest tests.test_check_unverified_index tests.test_check_test_correspondence \
        || fail "検査スクリプトのテスト (unittest: tests.test_check_unverified_index tests.test_check_test_correspondence)"
}

# 責務: 全工程を順に実行する。
# 処理: prepare、build と test、docs 検査、学習のテスト、pip 信頼テスト、検査スクリプト、検査スクリプトのテストの順に呼ぶ。途中で失敗すれば fail で終了する。
# 引数: なし
# 戻り値: 全工程が通れば終了コード 0
main() {
    prepare
    run_build_and_test
    run_docs_checks
    run_learning_tests
    run_pip_trust_tests
    run_index_checks
    run_index_check_tests
    echo "[pre_pr_check] 結果: 全工程が通りました"
    return 0
}

main "$@"
