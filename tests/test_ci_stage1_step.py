from __future__ import annotations

from pathlib import Path
import unittest

try:
    import yaml
except ImportError:  # PyYAML が無い環境では YAML の読込テストを飛ばす
    yaml = None

ROOT = Path(__file__).resolve().parents[1]
CI_FILE = ROOT / ".github" / "workflows" / "ci.yml"
STEP_NAME = "Report distribution stage 1 unmet rows (non-blocking)"
STEP_COMMAND = "python3 tools/check_distribution_stage1.py"


# {
#   責務: [load_ci: ci.yml を YAML として読み、辞書にする]
#   処理: [ファイルを UTF-8 で読み、yaml.safe_load で解析する]
#   引数: [なし]
#   戻り値: [ci.yml の内容の辞書]
# }
def load_ci() -> dict:
    return yaml.safe_load(CI_FILE.read_text(encoding="utf-8"))


# {
#   責務: [CiStage1StepTests: ci.yml に段階 1 判定の工程があり、YAML として読めることを確かめる]
#   フィールド: [なし]
#   処理: [工程の存在、コマンドの包含、YAML としての読込、既存の quality 工程の維持を検証する]
# }
@unittest.skipIf(yaml is None, "PyYAML が無いため ci.yml の YAML 読込を確かめられない")
class CiStage1StepTests(unittest.TestCase):
    # {
    #   責務: [test_ci_file_parses_as_yaml: ci.yml が YAML として読めて jobs を持つことを確認する]
    #   処理: [safe_load の結果が辞書で、jobs に quality があることを検証する]
    #   引数: [なし]
    #   戻り値: [なし（失敗時は AssertionError）]
    # }
    def test_ci_file_parses_as_yaml(self) -> None:
        data = load_ci()
        self.assertIsInstance(data, dict)
        self.assertIn("quality", data["jobs"])

    # {
    #   責務: [test_stage1_step_exists_in_quality_job: 段階 1 判定の工程が quality ジョブにあることを確認する]
    #   処理: [工程名が一意に 1 件だけ存在し、quality ジョブの steps にあることを検証する]
    #   引数: [なし]
    #   戻り値: [なし（失敗時は AssertionError）]
    # }
    def test_stage1_step_exists_in_quality_job(self) -> None:
        steps = load_ci()["jobs"]["quality"]["steps"]
        matched = [step for step in steps if step.get("name") == STEP_NAME]
        self.assertEqual(len(matched), 1)

    # {
    #   責務: [test_stage1_step_runs_checker: 工程が判定スクリプトを実行することを確認する]
    #   処理: [工程の run に判定スクリプトのコマンドが含まれることを検証する]
    #   引数: [なし]
    #   戻り値: [なし（失敗時は AssertionError）]
    # }
    def test_stage1_step_runs_checker(self) -> None:
        steps = load_ci()["jobs"]["quality"]["steps"]
        step = next(step for step in steps if step.get("name") == STEP_NAME)
        self.assertIn(STEP_COMMAND, step["run"])

    # {
    #   責務: [test_stage1_step_is_non_blocking: 既定で失敗させない扱いが工程の記述に残っていることを確認する]
    #   処理: [工程の run に終了コード 1 を警告に変える分岐があることを検証する]
    #   引数: [なし]
    #   戻り値: [なし（失敗時は AssertionError）]
    # }
    def test_stage1_step_is_non_blocking(self) -> None:
        steps = load_ci()["jobs"]["quality"]["steps"]
        step = next(step for step in steps if step.get("name") == STEP_NAME)
        self.assertIn("::warning::", step["run"])
        self.assertNotIn("continue-on-error", step)

    # {
    #   責務: [test_existing_quality_steps_kept: 既存の quality 工程が消えていないことを確認する]
    #   処理: [既存の代表的な工程名が quality ジョブに残っていることを検証する]
    #   引数: [なし]
    #   戻り値: [なし（失敗時は AssertionError）]
    # }
    def test_existing_quality_steps_kept(self) -> None:
        names = {step.get("name") for step in load_ci()["jobs"]["quality"]["steps"]}
        for required in (
            "Run Python unit tests",
            "Validate family model metadata",
            "Configure C++ core",
        ):
            self.assertIn(required, names)


if __name__ == "__main__":
    unittest.main()
