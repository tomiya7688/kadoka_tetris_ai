import contextlib
import io
import os
import re
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.check_authenticode import main

WORKFLOW_PATH = (
    Path(__file__).resolve().parents[1] / ".github" / "workflows" / "release-attestation.yml"
)
SECRET_NAMES = ("WINDOWS_SIGN_PFX_BASE64", "WINDOWS_SIGN_PFX_PASSWORD")
FAKE_VALUE = "dry-run-placeholder-value"
STEP_PATTERN = re.compile(r"^      - name: (.+)$")
IF_PATTERN = re.compile(r"^        if: (.+)$")
JOB_LEVEL_PATTERN = re.compile(r"^  \S")


# {"責務":{"read_workflow_text":"リリース用ワークフローの内容を読み取る"},
#  "処理":["ワークフローのファイルを UTF-8 で読む"],
#  "引数":{},
#  "戻り値":{"text":"ワークフローの全文（str）"}}
def read_workflow_text():
    return WORKFLOW_PATH.read_text(encoding="utf-8")


# {"責務":{"parse_steps":"ワークフローの build ジョブの step を名前と if 条件の組にする（依存を増やさない簡易解析）"},
#  "処理":["step の開始行（name:）を探す","次の step か job の行までを 1 つの塊とする","塊の中の if: 行を取り出す（無ければ空文字）"],
#  "引数":{"text":"ワークフローの全文（str）"},
#  "戻り値":{"steps":"(step 名, if 条件) の辞書の並び"}}
def parse_steps(text):
    steps = []
    current = None
    for line in text.splitlines():
        match = STEP_PATTERN.match(line)
        if match:
            current = {"name": match.group(1).strip(), "if": ""}
            steps.append(current)
            continue
        if JOB_LEVEL_PATTERN.match(line):
            current = None
            continue
        if current is not None and not current["if"]:
            condition = IF_PATTERN.match(line)
            if condition:
                current["if"] = condition.group(1).strip()
    return steps


# {"責務":{"find_step":"指定した名前を含む step を 1 つ取り出す"},
#  "処理":["名前に部分一致する step を探す","見つからなければ AssertionError にする"],
#  "引数":{"steps":"parse_steps の戻り値","keyword":"step 名に含まれる語"},
#  "戻り値":{"step":"見つかった step の辞書"}}
def find_step(steps, keyword):
    for step in steps:
        if keyword in step["name"]:
            return step
    raise AssertionError(f"step が見つかりません: {keyword}")


# {"責務":{"TestDecideWithoutSecrets":"鍵が無い時に --decide が未署名扱い（enabled=false）を返すことを確かめる"},
#  "処理":["環境変数から署名用の名前を外した状態で --decide を実行する","出力が enabled=false で終了コード 0 になることを確かめる","一部だけ設定された時も無効のままになることを確かめる"],
#  "引数":{},
#  "戻り値":{}}
class TestDecideWithoutSecrets(unittest.TestCase):
    def run_decide(self, env):
        output = io.StringIO()
        with patch.dict(os.environ, env, clear=True):
            with contextlib.redirect_stdout(output):
                code = main(["--decide"])
        return code, output.getvalue()

    def test_no_secrets_is_reported_as_unsigned_with_exit_zero(self):
        code, out = self.run_decide({})
        self.assertEqual(code, 0)
        self.assertEqual(out.strip(), "enabled=false")

    def test_only_one_secret_is_still_disabled(self):
        code, out = self.run_decide({SECRET_NAMES[0]: FAKE_VALUE})
        self.assertEqual(code, 0)
        self.assertEqual(out.strip(), "enabled=false")

    def test_decide_output_never_contains_secret_values(self):
        env = {SECRET_NAMES[0]: FAKE_VALUE, SECRET_NAMES[1]: FAKE_VALUE}
        code, out = self.run_decide(env)
        self.assertEqual(code, 0)
        self.assertEqual(out.strip(), "enabled=true")
        self.assertNotIn(FAKE_VALUE, out)


# {"責務":{"TestWorkflowWarnsWithoutSecrets":"鍵が無い時にワークフローが警告のみで通る分岐になっていることを確かめる"},
#  "処理":["decide step が enabled を出すことを確かめる","署名と検証の step が enabled == 'true' の時だけ動くことを確かめる","未署名の警告 step が enabled != 'true' の時だけ動くことを確かめる"],
#  "引数":{},
#  "戻り値":{}}
class TestWorkflowWarnsWithoutSecrets(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.steps = parse_steps(read_workflow_text())

    def test_decide_step_runs_check_and_writes_github_output(self):
        step = find_step(self.steps, "Decide Authenticode signing")
        self.assertEqual(step["if"], "")
        text = read_workflow_text()
        self.assertIn("python tools/check_authenticode.py --decide", text)
        self.assertIn("-FilePath $env:GITHUB_OUTPUT", text)

    def test_warning_step_runs_only_when_signing_is_disabled(self):
        step = find_step(self.steps, "Warn when Authenticode signing is skipped")
        self.assertEqual(step["if"], "steps.authenticode.outputs.enabled != 'true'")

    def test_sign_and_verify_steps_run_only_when_signing_is_enabled(self):
        for keyword in ("Sign PE files with Authenticode", "Verify Authenticode signatures"):
            with self.subTest(step=keyword):
                step = find_step(self.steps, keyword)
                self.assertEqual(step["if"], "steps.authenticode.outputs.enabled == 'true'")

    def test_warning_step_does_not_fail_the_job(self):
        step_names = [step["name"] for step in self.steps]
        warn_index = step_names.index("Warn when Authenticode signing is skipped")
        text = read_workflow_text()
        warn_block = text.split("- name: Warn when Authenticode signing is skipped", 1)[1]
        warn_block = warn_block.split("- name: Sign PE files with Authenticode", 1)[0]
        self.assertNotIn("exit 1", warn_block)
        self.assertNotIn("throw", warn_block)
        self.assertIn("::warning title=Authenticode::", warn_block)
        self.assertGreater(warn_index, step_names.index("Decide Authenticode signing"))


# {"責務":{"TestWorkflowDoesNotExposeSecretValues":"ワークフローが署名の値を書き出さず、名前だけを参照していることを確かめる"},
#  "処理":["secrets. の参照が署名用の 2 つの名前だけであることを確かめる","署名用の名前の代入先が secrets 参照だけであることを確かめる","run の中で secrets を表示していないことを確かめる","base64 らしい長い文字列が直書きされていないことを確かめる"],
#  "引数":{},
#  "戻り値":{}}
class TestWorkflowDoesNotExposeSecretValues(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = read_workflow_text()
        cls.lines = cls.text.splitlines()

    def test_secrets_are_referenced_only_by_the_signing_names(self):
        references = re.findall(r"secrets\.([A-Za-z0-9_]+)", self.text)
        self.assertTrue(references)
        self.assertEqual(set(references), set(SECRET_NAMES))

    def test_secret_env_assignments_are_only_secret_references(self):
        for line in self.lines:
            stripped = line.strip()
            for name in SECRET_NAMES:
                if stripped.startswith(f"{name}:"):
                    value = stripped.split(":", 1)[1].strip()
                    self.assertEqual(
                        value,
                        f"${{{{ secrets.{name} }}}}",
                        f"{name} の代入先が secrets 参照ではありません",
                    )

    def test_run_blocks_never_print_secrets(self):
        for line in self.lines:
            stripped = line.strip()
            if stripped.startswith(("Write-Host", "echo", "Write-Output", "Write-Error")):
                self.assertNotIn("secrets.", stripped)
                for name in SECRET_NAMES:
                    self.assertNotIn(f"$env:{name}", stripped)

    def test_no_long_base64_like_literal_is_written_into_the_workflow(self):
        literal = re.compile(r"[A-Za-z0-9+/]{60,}={0,2}")
        self.assertIsNone(literal.search(self.text))


if __name__ == "__main__":
    unittest.main()
