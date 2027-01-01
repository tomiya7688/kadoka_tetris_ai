import contextlib
import io
import os
import re
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.check_authenticode import SIGN_ENV_NAMES, main

WORKFLOW_PATH = (
    Path(__file__).resolve().parents[1] / ".github" / "workflows" / "release-attestation.yml"
)
CHECK_SCRIPT_NAME = "check_authenticode.py"
FAKE_VALUE = "consistency-placeholder-value"
STEP_PATTERN = re.compile(r"^      - name: (.+)$")
JOB_LEVEL_PATTERN = re.compile(r"^  \S")
FLAG_PATTERN = re.compile(r"--[a-z][a-z-]*")
SECRET_REFERENCE_PATTERN = re.compile(r"secrets\.(WINDOWS_SIGN_[A-Z0-9_]+)")
ENV_ASSIGNMENT_PATTERN = re.compile(r"^\s*(WINDOWS_SIGN_PFX_[A-Z_]+):\s*(.*)$")


# {"責務":{"read_workflow_text":"リリース用ワークフローの内容を読み取る"},
#  "処理":["ワークフローのファイルを UTF-8 で読む"],
#  "引数":{},
#  "戻り値":{"text":"ワークフローの全文（str）"}}
def read_workflow_text():
    return WORKFLOW_PATH.read_text(encoding="utf-8")


# {"責務":{"split_steps":"ワークフローの step を、名前から次の step・job の行までの塊にする"},
#  "処理":["step の開始行（name:）で塊を作る","job の直下の行（2 桁インデント）で塊を閉じる","各塊を 1 つの文字列にまとめる"],
#  "引数":{"text":"ワークフローの全文（str）"},
#  "戻り値":{"blocks":"step ごとの塊（str）の並び"}}
def split_steps(text):
    blocks = []
    current = None
    for line in text.splitlines():
        if STEP_PATTERN.match(line):
            current = [line]
            blocks.append(current)
        elif JOB_LEVEL_PATTERN.match(line):
            current = None
        elif current is not None:
            current.append(line)
    return ["\n".join(block) for block in blocks]


# {"責務":{"find_single_block":"指定した文字列を含む step の塊をちょうど 1 つ取り出す"},
#  "処理":["token を含む塊を集める","件数が 1 でなければ AssertionError にする"],
#  "引数":{"blocks":"split_steps の戻り値","token":"塊に含まれるべき文字列"},
#  "戻り値":{"block":"見つかった step の塊（str）"}}
def find_single_block(blocks, token):
    matched = [block for block in blocks if token in block]
    if len(matched) != 1:
        raise AssertionError(f"step が 1 つに決まりません: {token} ({len(matched)} 件)")
    return matched[0]


# {"責務":{"script_flags_in_workflow":"ワークフロー中の check_authenticode.py 呼び出しが使う引数名を集める"},
#  "処理":["スクリプト名を含む行を探す","行から -- で始まる引数名を取り出す"],
#  "引数":{"text":"ワークフローの全文（str）"},
#  "戻り値":{"flags":"呼び出しで使われている引数名の集合"}}
def script_flags_in_workflow(text):
    flags = set()
    for line in text.splitlines():
        if CHECK_SCRIPT_NAME in line:
            flags.update(FLAG_PATTERN.findall(line))
    return flags


# {"責務":{"help_text_of_script":"check_authenticode.py のコマンドライン引数の説明文を取得する"},
#  "処理":["--help で main を呼び、標準出力を捕まえる","argparse の終了例外（SystemExit）を受けて出力を返す"],
#  "引数":{},
#  "戻り値":{"help":"ヘルプ文（str）"}}
def help_text_of_script():
    buffer = io.StringIO()
    with contextlib.redirect_stdout(buffer):
        try:
            main(["--help"])
        except SystemExit:
            pass
    return buffer.getvalue()


# {"責務":{"run_decide":"署名用 secret の環境変数を与えて --decide の出力を得る"},
#  "処理":["与えた値で環境変数を一時的に置き換える","main(['--decide']) を実行し標準出力を捕まえる","環境変数は with 終了時に元へ戻る"],
#  "引数":{"values":"環境変数名と値の対応（値は表示しない）"},
#  "戻り値":{"output":"--decide の標準出力（str）"}}
def run_decide(values):
    buffer = io.StringIO()
    env = {name: value for name, value in values.items()}
    with patch.dict(os.environ, env, clear=False):
        for name in SIGN_ENV_NAMES:
            if name not in values:
                os.environ.pop(name, None)
        with contextlib.redirect_stdout(buffer):
            main(["--decide"])
    return buffer.getvalue()


# {"責務":{"build_pe_file":"証明書テーブルの有無を指定した最小の PE64 ファイルを作る"},
#  "処理":["MZ・PE シグネチャ・PE32+ の Optional Header を並べる","Security（5 番目）のデータディレクトリを指定された値にする"],
#  "引数":{"signed":"True なら証明書テーブルを指定する"},
#  "戻り値":{"data":"PE ファイルの内容（bytes）"}}
def build_pe_file(signed):
    e_lfanew = 0x40
    optional = e_lfanew + 4 + 20
    data = bytearray(optional + 112 + 16 * 8)
    data[0:2] = b"MZ"
    struct.pack_into("<I", data, 0x3C, e_lfanew)
    data[e_lfanew : e_lfanew + 4] = b"PE\x00\x00"
    struct.pack_into("<H", data, optional, 0x20B)
    struct.pack_into("<I", data, optional + 108, 16)
    if signed:
        entry = optional + 112 + 4 * 8
        struct.pack_into("<II", data, entry, 0x1000, 0x200)
    return bytes(data)


class AuthenticodeWorkflowConsistencyTest(unittest.TestCase):
    # {"責務":{"test_workflow_flags_exist_in_script":"ワークフローが使う判定の引数名が、スクリプトの引数として存在することを確かめる"},
    #  "処理":["ワークフローの呼び出しから引数名を集める","スクリプトのヘルプに同じ引数名があるかを確かめる"],
    #  "引数":{},
    #  "戻り値":{},
    #  "エラー":"引数名が無ければ AssertionError"}
    def test_workflow_flags_exist_in_script(self):
        flags = script_flags_in_workflow(read_workflow_text())
        self.assertTrue({"--decide", "--dir", "--require-signed"} <= flags, flags)
        help_text = help_text_of_script()
        for flag in sorted(flags):
            self.assertIn(flag, help_text, f"引数がスクリプトにありません: {flag}")

    # {"責務":{"test_workflow_secret_names_match_script":"ワークフローの署名用 secret の名前が、スクリプトの判定で使う名前と一致することを確かめる"},
    #  "処理":["ワークフロー中の WINDOWS_SIGN_ 系の secret 参照を集める","スクリプトの SIGN_ENV_NAMES と比べる","env の代入行が secret 参照だけであることを確かめる"],
    #  "引数":{},
    #  "戻り値":{},
    #  "エラー":"名前が食い違う、または値の直書きがあれば AssertionError"}
    def test_workflow_secret_names_match_script(self):
        text = read_workflow_text()
        referenced = set(SECRET_REFERENCE_PATTERN.findall(text))
        self.assertEqual(referenced, set(SIGN_ENV_NAMES))
        for line in text.splitlines():
            assignment = ENV_ASSIGNMENT_PATTERN.match(line)
            if assignment:
                self.assertTrue(
                    assignment.group(2).startswith("${{ secrets."),
                    f"秘密の値が直接書かれています: {assignment.group(1)}",
                )

    # {"責務":{"test_decide_output_matches_workflow_condition":"--decide の出力キーと、ワークフローの参照・条件が一致することを確かめる"},
    #  "処理":["判定の step に id: authenticode があることを確かめる","両方の secret があれば enabled=true、片方でも欠ければ false になることを確かめる","後続の if 条件が steps.authenticode.outputs.enabled を参照することを確かめる"],
    #  "引数":{},
    #  "戻り値":{},
    #  "エラー":"食い違いがあれば AssertionError"}
    def test_decide_output_matches_workflow_condition(self):
        text = read_workflow_text()
        blocks = split_steps(text)
        decide_block = find_single_block(blocks, "--decide")
        self.assertIn("id: authenticode", decide_block)
        self.assertIn("steps.authenticode.outputs.enabled", text)

        both = {name: FAKE_VALUE for name in SIGN_ENV_NAMES}
        self.assertEqual(run_decide(both), "enabled=true\n")
        for missing in SIGN_ENV_NAMES:
            partial = {name: FAKE_VALUE for name in SIGN_ENV_NAMES if name != missing}
            self.assertEqual(run_decide(partial), "enabled=false\n", missing)

    # {"責務":{"test_verify_step_is_gated_and_fails_on_unsigned":"署名検証の工程が有効時だけ動き、未署名を失敗にするスクリプトと対応することを確かめる"},
    #  "処理":["--require-signed を含む step の if 条件を確かめる","署名済みの PE は成功し、未署名の PE は終了コード 1 になることを確かめる"],
    #  "引数":{},
    #  "戻り値":{},
    #  "エラー":"食い違いがあれば AssertionError"}
    def test_verify_step_is_gated_and_fails_on_unsigned(self):
        blocks = split_steps(read_workflow_text())
        verify_block = find_single_block(blocks, "--require-signed")
        self.assertIn("if: steps.authenticode.outputs.enabled == 'true'", verify_block)

        with tempfile.TemporaryDirectory() as root:
            signed_path = os.path.join(root, "signed.exe")
            unsigned_path = os.path.join(root, "unsigned.dll")
            with open(signed_path, "wb") as handle:
                handle.write(build_pe_file(signed=True))
            with open(unsigned_path, "wb") as handle:
                handle.write(build_pe_file(signed=False))

            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(
                io.StringIO()
            ):
                self.assertEqual(main(["--dir", root, "--require-signed"]), 1)
                os.remove(unsigned_path)
                self.assertEqual(main(["--dir", root, "--require-signed"]), 0)


if __name__ == "__main__":
    unittest.main()
