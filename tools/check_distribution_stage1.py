"""配布入口の切替計画の段階 1 の完了条件を、Linux で確かめられる範囲で機械判定するスクリプト（標準ライブラリのみ・外部通信なし）。

使い方: python3 tools/check_distribution_stage1.py [--root リポジトリのパス] [--config-dir 設定ディレクトリ]
  --root を省略時はこのスクリプトのあるリポジトリを対象にする。
  --config-dir を省略時は、設定ファイルの中身（input.json / standard_cpu.json）を見ない。
判定の区分（行ごと）:
  満たす: Linux で確認でき、条件を満たす。
  満たさない: Linux で確認でき、条件を満たさない。
  未確認（実機）: Windows の実機や利用者の設定ファイルが必要で、Linux では判定しない。
機械判定する条件（段階 1 の完了条件を、ファイルと設定の存在、CMake の登録、設定ファイルの読込経路に分けたもの）:
  1.1 CMake に kadoka_tetris_sdl_app が SDL2 の検出つきで登録され、Windows の DLL 配置が適用される。
  1.2 CMake に kadoka_tetris_benchmark_cli が登録されている。
  2.1 resolve_data_root と config_dir が定義され、SDL アプリが使う。
  2.2 input.json の読込（load_player0_key_config）が SDL アプリから呼ばれる。
  2.3 standard_cpu.json を設定ディレクトリから読む経路が app/ と runtime/ にある。
  2.4 --config-dir を指定した時だけ、2 ファイルの構造（JSON・version が 1）を確かめる（C++ の解析器は通さない）。
実機で確認する項目（機械判定しない）:
  1.3 Windows で kadoka_tetris_sdl_app が起動し、盤面・操作・重力・HUD が動く。
  2.5 Windows で exe の隣の UserData/Config から両ファイルが読める。
終了コード: 0=満たさない行が無い / 1=満たさない行がある、またはオプションが不正。
"""

# モジュール: 段階 1 の完了条件を Linux で判定し、行ごとと完了条件ごとの結果を表示するCLIの入口。

import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MET = "満たす"
UNMET = "満たさない"
UNCONFIRMED = "未確認（実機）"
SDL_APP_HEADER = "runtime/include/kadoka/tetris/runtime/data_paths.hpp"
SDL_APP_SOURCE = "app/sdl/main_sdl.cpp"
INPUT_LOADER_SOURCE = "runtime/src/input_file_loader.cpp"
CMAKE_FILE = "CMakeLists.txt"
WINDOWS_COPY_CMAKE = "cmake/windows_runtime_copy.cmake"
CONFIG_FILES = ("input.json", "standard_cpu.json")
SUPPORTED_VERSION = 1
# 設定ファイル名の文字列リテラル（例: "standard_cpu.json" や "/standard_cpu.json"）
CPU_FILE_LITERAL_RE = re.compile(r'"(?:[^"\n/]*/)?standard_cpu\.json"')
SOURCE_SUFFIXES = (".cpp", ".hpp", ".h")
ITEMS = {
    1: "Windows で kadoka_tetris_sdl_app が起動し、盤面、操作、重力、残ライン数・レベル・得点の HUD が動くこと",
    2: "input.json と standard_cpu.json が、実行ファイルの隣の設定ディレクトリから読めること",
}


# {"責務":{"read_text":"リポジトリ内のファイルの全文を読む（無ければ None を返す）"},
#  "処理":["対象パスがファイルか確かめる","UTF-8 で全文を読む"],
#  "引数":{"root":"リポジトリのパス","rel":"root からの相対パス"},
#  "戻り値":{"text":"ファイルの全文。無い場合は None"}}
def read_text(root, rel):
    path = root / rel
    if not path.is_file():
        return None
    return path.read_text(encoding="utf-8")


# {"責務":{"check_cmake_sdl_app":"CMake に SDL アプリの登録と Windows の DLL 配置が書かれているかを確かめる"},
#  "処理":["SDL2 の検出、SDL アプリの登録、DLL 配置の include と適用の 4 点を CMakeLists.txt で探す","DLL 配置のファイルが存在するかを確かめる","不足が無ければ満たす、あれば満たさないとする"],
#  "引数":{"root":"リポジトリのパス","config_dir":"使わない（全判定関数で引数を揃えるため）"},
#  "戻り値":{"result":"(判定, 詳細) の組"}}
def check_cmake_sdl_app(root, config_dir):
    text = read_text(root, CMAKE_FILE) or ""
    checks = [
        ("SDL2 の検出", r"find_package\(SDL2\b"),
        ("SDL アプリの登録", r"add_executable\(kadoka_tetris_sdl_app\s"),
        ("DLL 配置の include", r"include\(cmake/windows_runtime_copy\.cmake\)"),
        ("DLL 配置の適用", r"kadoka_copy_sdl2_runtime\(kadoka_tetris_sdl_app\)"),
    ]
    missing = [name for name, pattern in checks if not re.search(pattern, text)]
    if not (root / WINDOWS_COPY_CMAKE).is_file():
        missing.append("DLL 配置のファイル")
    if missing:
        return UNMET, "不足: " + "、".join(missing)
    return MET, "SDL2 の検出、登録、DLL 配置の 4 点を確認"


# {"責務":{"check_cmake_benchmark_cli":"CMake に kadoka_tetris_benchmark_cli が登録されているかを確かめる"},
#  "処理":["CMakeLists.txt から登録の行を探す","見つかれば満たす、無ければ満たさないとする"],
#  "引数":{"root":"リポジトリのパス","config_dir":"使わない（全判定関数で引数を揃えるため）"},
#  "戻り値":{"result":"(判定, 詳細) の組"}}
def check_cmake_benchmark_cli(root, config_dir):
    text = read_text(root, CMAKE_FILE) or ""
    if re.search(r"add_executable\(kadoka_tetris_benchmark_cli\s", text):
        return MET, "add_executable で登録されている"
    return UNMET, "add_executable(kadoka_tetris_benchmark_cli ...) が見つからない"


# {"責務":{"check_data_root":"設定ディレクトリを決める resolve_data_root と config_dir が定義され、SDL アプリが使っているかを確かめる"},
#  "処理":["ヘッダに両関数の宣言があるかを確かめる","SDL アプリのソースで両関数が呼ばれているかを確かめる","不足が無ければ満たす、あれば満たさないとする"],
#  "引数":{"root":"リポジトリのパス","config_dir":"使わない（全判定関数で引数を揃えるため）"},
#  "戻り値":{"result":"(判定, 詳細) の組"}}
def check_data_root(root, config_dir):
    header = read_text(root, SDL_APP_HEADER) or ""
    source = read_text(root, SDL_APP_SOURCE) or ""
    missing = []
    if "resolve_data_root(" not in header:
        missing.append("ヘッダの resolve_data_root")
    if "config_dir(" not in header:
        missing.append("ヘッダの config_dir")
    if "resolve_data_root(" not in source:
        missing.append("SDL アプリの resolve_data_root 呼出し")
    if "config_dir(" not in source:
        missing.append("SDL アプリの config_dir 呼出し")
    if missing:
        return UNMET, "不足: " + "、".join(missing)
    return MET, "resolve_data_root と config_dir が定義され、SDL アプリが使う"


# {"責務":{"check_input_loader":"input.json の読込関数が定義され、SDL アプリから呼ばれているかを確かめる"},
#  "処理":["読込関数の定義があるソースを確かめる","SDL アプリのソースで読込関数が呼ばれているかを確かめる","両方あれば満たす、無ければ満たさないとする"],
#  "引数":{"root":"リポジトリのパス","config_dir":"使わない（全判定関数で引数を揃えるため）"},
#  "戻り値":{"result":"(判定, 詳細) の組"}}
def check_input_loader(root, config_dir):
    loader = read_text(root, INPUT_LOADER_SOURCE) or ""
    source = read_text(root, SDL_APP_SOURCE) or ""
    missing = []
    if "load_player0_key_config(" not in loader:
        missing.append("読込関数の定義")
    if "load_player0_key_config(" not in source:
        missing.append("SDL アプリからの呼出し")
    if missing:
        return UNMET, "不足: " + "、".join(missing)
    return MET, "load_player0_key_config が定義され、SDL アプリから呼ばれる"


# {"責務":{"check_cpu_loader":"standard_cpu.json を設定ディレクトリから読む経路が app/ と runtime/ にあるかを確かめる"},
#  "処理":["app/ と runtime/ の C++ ソースを順に読む","ファイル名の文字列リテラルと config_dir・read_text_file の呼出しが同じファイルにあるかを確かめる","見つかれば満たす（最初のファイルを詳細に書く）、無ければ満たさないとする"],
#  "引数":{"root":"リポジトリのパス","config_dir":"使わない（全判定関数で引数を揃えるため）"},
#  "戻り値":{"result":"(判定, 詳細) の組"}}
def check_cpu_loader(root, config_dir):
    for top in ("app", "runtime"):
        base = root / top
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if not path.is_file() or path.suffix not in SOURCE_SUFFIXES:
                continue
            text = path.read_text(encoding="utf-8")
            if (
                CPU_FILE_LITERAL_RE.search(text)
                and "config_dir(" in text
                and "read_text_file(" in text
            ):
                return (
                    MET,
                    f"設定ディレクトリから読む経路がある: {path.relative_to(root).as_posix()}",
                )
    return (
        UNMET,
        "standard_cpu.json を設定ディレクトリから読む経路が app/ と runtime/ に無い",
    )


# {"責務":{"check_config_data":"指定された設定ディレクトリの 2 ファイルの構造を確かめる（実データの指定時だけ）"},
#  "処理":["設定ディレクトリが未指定なら未確認とする","2 ファイルの存在と JSON としての読込を確かめる","version が整数の 1 か、standard_cpu.json に weights のオブジェクトがあるかを確かめる"],
#  "引数":{"root":"使わない（全判定関数で引数を揃えるため）","config_dir":"利用者の設定ディレクトリのパス。None なら判定しない"},
#  "戻り値":{"result":"(判定, 詳細) の組"}}
def check_config_data(root, config_dir):
    if config_dir is None:
        return (
            UNCONFIRMED,
            "--config-dir 未指定のため実データを見ていない（実機の UserData/Config で確認）",
        )
    base = Path(config_dir)
    problems = []
    for name in CONFIG_FILES:
        path = base / name
        if not path.is_file():
            problems.append(f"{name} が無い")
            continue
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            problems.append(f"{name} を JSON として読めない")
            continue
        if not isinstance(data, dict):
            problems.append(f"{name} のルートがオブジェクトでない")
            continue
        version = data.get("version")
        if type(version) is not int or version != SUPPORTED_VERSION:
            problems.append(f"{name} の version が整数の 1 でない")
        if name == "standard_cpu.json" and not isinstance(data.get("weights"), dict):
            problems.append("standard_cpu.json の weights がオブジェクトでない")
    if problems:
        return UNMET, "; ".join(problems)
    return MET, "2 ファイルの構造は正しい（C++ の解析器は通していない）"


# 実機が要る行は判定関数を持たない（None）。判定関数は (root, config_dir) を受け取る。
ROWS = [
    (
        "1.1",
        1,
        "CMake に kadoka_tetris_sdl_app が SDL2 の検出つきで登録され、Windows の DLL 配置が適用される",
        check_cmake_sdl_app,
    ),
    (
        "1.2",
        1,
        "CMake に kadoka_tetris_benchmark_cli が登録されている",
        check_cmake_benchmark_cli,
    ),
    (
        "1.3",
        1,
        "Windows で kadoka_tetris_sdl_app が起動し、盤面・操作・重力・HUD が動く",
        None,
    ),
    (
        "2.1",
        2,
        "resolve_data_root と config_dir が定義され、SDL アプリが使う",
        check_data_root,
    ),
    (
        "2.2",
        2,
        "input.json の読込（load_player0_key_config）が SDL アプリから呼ばれる",
        check_input_loader,
    ),
    (
        "2.3",
        2,
        "standard_cpu.json を設定ディレクトリから読む経路が app/ と runtime/ にある",
        check_cpu_loader,
    ),
    (
        "2.4",
        2,
        "設定ディレクトリの 2 ファイルの構造が正しい（--config-dir 指定時だけ）",
        check_config_data,
    ),
    ("2.5", 2, "Windows で exe の隣の UserData/Config から両ファイルが読める", None),
]


# {"責務":{"evaluate":"段階 1 の各行を判定し、行ごとの結果の一覧を作る"},
#  "処理":["各行の判定関数を呼ぶ（実機の行は未確認とする）","行番号・完了条件の番号・文言・判定・詳細を並べる"],
#  "引数":{"root":"リポジトリのパス","config_dir":"利用者の設定ディレクトリのパス。None なら実データを見ない"},
#  "戻り値":{"rows":"(行の番号, 完了条件の番号, 文言, 判定, 詳細) の配列"}}
def evaluate(root, config_dir=None):
    rows = []
    for row_id, item_no, label, fn in ROWS:
        if fn is None:
            status, detail = (
                UNCONFIRMED,
                "Windows の実機で確認する（Linux では判定しない）",
            )
        else:
            status, detail = fn(root, config_dir)
        rows.append((row_id, item_no, label, status, detail))
    return rows


# {"責務":{"item_verdicts":"完了条件ごとの判定を、含まれる行の判定から決める"},
#  "処理":["完了条件ごとに行を集める","満たさない行が1つでもあれば満たさないとする","無ければ未確認（実機）の行があれば未確認（実機）とする","どちらも無ければ満たすとする"],
#  "引数":{"rows":"evaluate の結果"},
#  "戻り値":{"verdicts":"完了条件の番号から判定への辞書"}}
def item_verdicts(rows):
    verdicts = {}
    for item_no in ITEMS:
        statuses = [r[3] for r in rows if r[1] == item_no]
        if UNMET in statuses:
            verdicts[item_no] = UNMET
        elif UNCONFIRMED in statuses:
            verdicts[item_no] = UNCONFIRMED
        else:
            verdicts[item_no] = MET
    return verdicts


# {"責務":{"render":"行ごとと完了条件ごとの判定、件数を表示用の文字列にまとめる"},
#  "処理":["行ごとの判定を並べる","完了条件ごとの判定を並べる","判定の区分ごとの件数を並べる"],
#  "引数":{"rows":"evaluate の結果"},
#  "戻り値":{"report":"表示用の文字列"}}
def render(rows):
    out = ["== 行ごとの判定"]
    for row_id, _, label, status, detail in rows:
        line = f"  {status}  {row_id} {label}"
        if detail:
            line += f" / {detail}"
        out.append(line)
    out.append("== 完了条件ごとの判定")
    for item_no, verdict in item_verdicts(rows).items():
        out.append(f"  {item_no}. {ITEMS[item_no]}: {verdict}")
    out.append("== 件数")
    counts = {s: sum(1 for r in rows if r[3] == s) for s in (MET, UNMET, UNCONFIRMED)}
    out.append(
        f"  満たす {counts[MET]} 件 / 満たさない {counts[UNMET]} 件 / 未確認（実機） {counts[UNCONFIRMED]} 件"
    )
    return "\n".join(out)


# {"責務":{"main":"段階 1 の完了条件を判定して表示するCLIの入口"},
#  "処理":["引数の --root と --config-dir を読む","判定して表示する","満たさない行があれば終了コードを 1 にする"],
#  "引数":{"argv":"コマンドライン引数（--root と --config-dir を任意で指定）"},
#  "戻り値":{"exit_code":"0=満たさない行が無い / 1=満たさない行がある"}}
def main(argv=None):
    parser = argparse.ArgumentParser(
        description="配布入口の切替計画の段階 1 の完了条件を判定する"
    )
    parser.add_argument("--root", default=str(ROOT), help="判定対象のリポジトリのパス")
    parser.add_argument(
        "--config-dir",
        default=None,
        help="実データの設定ディレクトリ（UserData/Config）のパス",
    )
    args = parser.parse_args(argv)
    rows = evaluate(Path(args.root), args.config_dir)
    print(render(rows))
    return 1 if any(r[3] == UNMET for r in rows) else 0


if __name__ == "__main__":
    sys.exit(main())
