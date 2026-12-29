"""Authenticode 署名の有無を判定する（標準ライブラリのみ・外部通信なし）。

使い方:
  python3 tools/check_authenticode.py --decide
      署名用 secret が揃っているかを判定し、GITHUB_OUTPUT 形式（enabled=true|false）を表示する。
  python3 tools/check_authenticode.py --dir dist/KadokaTetrisAI [--require-signed]
      ディレクトリ配下の *.exe・*.dll・*.pyd の署名の有無を表示する。
      --require-signed を付けると、未署名のファイルや対象ファイルが無い場合に 1 を返す。
終了コード: 0=問題なし / 1=未署名または対象なし（--require-signed 時）/ 2=使い方の誤り
"""

# モジュール: PE ファイルの証明書テーブルの有無と、署名用 secret の揃い具合を判定するCLI。

import argparse
import os
import struct
import sys

SIGN_ENV_NAMES = ("WINDOWS_SIGN_PFX_BASE64", "WINDOWS_SIGN_PFX_PASSWORD")
PE_SUFFIXES = (".exe", ".dll", ".pyd")
PE32_MAGIC = 0x10B
PE32_PLUS_MAGIC = 0x20B
SECURITY_DIRECTORY_INDEX = 4


# {"責務":{"pe_has_certificate_table":"PE ファイルの証明書テーブル（Authenticode の署名領域）が指定されているかを判定する"},
#  "処理":["MZ と PE シグネチャを確かめる","Optional Header の magic から PE32 か PE32+ かを決める","データディレクトリの 5 番目（Security）の RVA とサイズが非ゼロかを見る"],
#  "引数":{"data":"PE ファイルの先頭からの内容（bytes）"},
#  "戻り値":{"has_signature":"証明書テーブルが指定されていれば True"},
#  "エラー":"PE 形式でない、または途中で切れている場合は ValueError"}
def pe_has_certificate_table(data):
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ValueError("MZ ヘッダーが無いため PE ファイルではありません")
    try:
        e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
        if data[e_lfanew : e_lfanew + 4] != b"PE\x00\x00":
            raise ValueError("PE シグネチャが無いため PE ファイルではありません")
        optional = e_lfanew + 4 + 20
        magic = struct.unpack_from("<H", data, optional)[0]
        if magic == PE32_MAGIC:
            count_offset, directory_start = optional + 92, optional + 96
        elif magic == PE32_PLUS_MAGIC:
            count_offset, directory_start = optional + 108, optional + 112
        else:
            raise ValueError("Optional Header の magic が不明です")
        count = struct.unpack_from("<I", data, count_offset)[0]
        if count <= SECURITY_DIRECTORY_INDEX:
            return False
        entry = directory_start + SECURITY_DIRECTORY_INDEX * 8
        address, size = struct.unpack_from("<II", data, entry)
    except struct.error as error:
        raise ValueError("PE ファイルが途中で切れています") from error
    return address != 0 and size != 0


# {"責務":{"signing_enabled":"署名用の secret が両方そろっているかを判定する"},
#  "処理":["環境変数の 2 つの名前の値を取り出す","前後の空白を除いて空でないかを確かめる","両方とも空でなければ署名を有効にする"],
#  "引数":{"env":"環境変数の対応表（通常は os.environ）。値そのものは表示しない"},
#  "戻り値":{"enabled":"両方の secret が空でなければ True"}}
def signing_enabled(env):
    return all(env.get(name, "").strip() for name in SIGN_ENV_NAMES)


# {"責務":{"find_pe_files":"署名対象の PE ファイルを再帰的に集める"},
#  "処理":["ディレクトリ配下を再帰的に歩く","拡張子が exe・dll・pyd のファイルを集める","パスの順に並べて返す"],
#  "引数":{"root":"検索するディレクトリのパス"},
#  "戻り値":{"paths":"見つかったファイルのパスの並び（無ければ空）"}}
def find_pe_files(root):
    found = []
    for current, _dirs, files in os.walk(root):
        for name in files:
            if name.lower().endswith(PE_SUFFIXES):
                found.append(os.path.join(current, name))
    return sorted(found)


# {"責務":{"check_files":"各 PE ファイルの署名の有無を読み取る"},
#  "処理":["各ファイルを読み込む","証明書テーブルの有無を判定する","パスと判定結果の組を返す"],
#  "引数":{"paths":"調べるファイルのパスの並び"},
#  "戻り値":{"results":"(パス, 署名ありか) の並び。PE として読めないファイルは ValueError を送出する"}}
def check_files(paths):
    results = []
    for path in paths:
        with open(path, "rb") as handle:
            results.append((path, pe_has_certificate_table(handle.read())))
    return results


# {"責務":{"main":"署名の判定を行い、CI から使える終了コードを返す"},
#  "処理":["引数を解釈する","--decide なら secret の揃い具合を表示する","--dir なら配下の署名の有無を表示し、--require-signed の時は未署名を失敗にする"],
#  "引数":{"argv":"コマンドライン引数の並び（None なら sys.argv）"},
#  "戻り値":{"code":"終了コード（0 問題なし、1 未署名または対象なし、2 使い方の誤り）"}}
def main(argv=None):
    parser = argparse.ArgumentParser(description="Authenticode 署名の有無を判定する")
    parser.add_argument(
        "--decide", action="store_true", help="署名用 secret が揃っているかを表示する"
    )
    parser.add_argument("--dir", help="署名を調べるディレクトリ")
    parser.add_argument(
        "--require-signed", action="store_true", help="未署名があれば失敗にする"
    )
    args = parser.parse_args(argv)
    if args.decide == (args.dir is not None):
        parser.error("--decide か --dir のどちらか一方を指定してください")

    if args.decide:
        enabled = signing_enabled(os.environ)
        print(f"enabled={'true' if enabled else 'false'}")
        return 0

    try:
        results = check_files(find_pe_files(args.dir))
    except (OSError, ValueError) as error:
        print(f"ERROR: {error}", file=sys.stderr)
        return 1
    for path, signed in results:
        print(f"{'signed' if signed else 'unsigned'}: {path}")
    if not args.require_signed:
        return 0
    if not results:
        print("ERROR: 署名対象の PE ファイルが見つかりません", file=sys.stderr)
        return 1
    unsigned = [path for path, signed in results if not signed]
    if unsigned:
        print(f"ERROR: 未署名のファイルがあります: {len(unsigned)} 件", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
