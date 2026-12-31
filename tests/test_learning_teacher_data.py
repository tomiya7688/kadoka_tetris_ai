from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

from tools.learning.dataset_registry import (
    DatasetIntegrityError,
    resolve_dataset,
)
from tools.learning.teacher_data import (
    RECORDS_FILENAME,
    TeacherDataError,
    build_record,
    candidate_regret,
    export_records,
    planner_agreement,
    read_observations,
    register_teacher_dataset,
    write_records,
)

# 期待値の正本となる fixture（C++ 側の tests_cpp/data 配下に置く）。
FIXTURE_PATH = (
    Path(__file__).resolve().parent.parent
    / "tests_cpp"
    / "data"
    / "candidate_regret_fixture.jsonl"
)

# 登録に使う既定の manifest 項目。
_META = {
    "rules": {"name": "regret-v1"},
    "observation_version": 2,
    "seed": 20261224,
    "episode_ids": [1, 2],
    "generator_version": 1,
    "parent_artifacts": [],
}


# 責務: 候補の評価値から候補の観測（入力1行分）を作る補助。
# 処理: 候補の座標を列挙順に作り、scores と planners を入れた dict を返す。
# 引数:
#   observation_id: 観測 ID。
#   scores: 候補ごとの評価値。
#   planners: planner 名と評価値一覧の dict（省略可）。
# 戻り値: 入力1観測の dict。
def _observation(
    observation_id: str, scores: list[float], planners: dict | None = None
) -> dict:
    candidates = [{"x": index, "y": 0, "rotation": 0} for index in range(len(scores))]
    observation = {
        "observation_id": observation_id,
        "candidates": candidates,
        "scores": scores,
    }
    if planners is not None:
        observation["planners"] = planners
    return observation


# 責務: candidate_regret・planner_agreement・教師レコードの規則を検証する。
# 処理: 固定の評価値と fixture で期待値との一致を確かめ、不正入力の拒否と登録の往復を確かめる。
class TeacherDataTests(unittest.TestCase):
    # 責務: 一時ディレクトリを用意し、テスト後に片付ける。
    # 処理: TemporaryDirectory を作り、その Path を self.root に保持する。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.root = Path(self._tmp.name)

    # 責務: 一時ディレクトリを片付ける。
    # 処理: TemporaryDirectory の cleanup を呼ぶ。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def tearDown(self) -> None:
        self._tmp.cleanup()

    # 責務: 最良との差と順位が C++ の定義どおりに出ることを確かめる。
    # 処理: 同点を含む評価値で、best_index・regret・rank を比べる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_candidate_regret_matches_definition_with_ties(self) -> None:
        result = candidate_regret([1.0, 3.0, 2.0, 3.0])
        self.assertEqual(result.best_index, 1)
        self.assertEqual(result.regret, (2.0, 0.0, 1.0, 0.0))
        self.assertEqual(result.rank, (4, 1, 3, 2))

    # 責務: 負の評価値でも最大値基準で regret が作られることを確かめる。
    # 処理: 全部が負の評価値で best_index と regret を比べる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_candidate_regret_with_negative_scores(self) -> None:
        result = candidate_regret([-4.0, -2.0, -2.0])
        self.assertEqual(result.best_index, 1)
        self.assertEqual(result.regret, (2.0, 0.0, 0.0))
        self.assertEqual(result.rank, (3, 1, 2))

    # 責務: 入力の評価値が変更されないことを確かめる。
    # 処理: 呼び出し前後の list を比べる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_candidate_regret_does_not_mutate_input(self) -> None:
        scores = [0.5, 2.5, 2.5]
        candidate_regret(scores)
        self.assertEqual(scores, [0.5, 2.5, 2.5])

    # 責務: 空・非有限・bool の評価値を拒否することを確かめる。
    # 処理: 不正な入力ごとに TeacherDataError が送出されることを確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_candidate_regret_rejects_invalid_scores(self) -> None:
        for bad in ([], [1.0, float("nan")], [float("inf")], [True, 0.0]):
            with self.subTest(scores=bad):
                with self.assertRaises(TeacherDataError):
                    candidate_regret(bad)

    # 責務: 合意度が組の一致数の比になることを確かめる。
    # 処理: 全一致、一部一致、全不一致の3つの選択で値を比べる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_planner_agreement_values(self) -> None:
        self.assertAlmostEqual(planner_agreement([0, 0, 0]), 1.0)
        self.assertAlmostEqual(planner_agreement([0, 0, 1]), 1.0 / 3.0)
        self.assertAlmostEqual(planner_agreement([0, 1, 2]), 0.0)

    # 責務: planner が1件の合意度は定義しないことを確かめる。
    # 処理: 要素数1のリストで TeacherDataError が送出されることを確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_planner_agreement_rejects_single_planner(self) -> None:
        with self.assertRaises(TeacherDataError):
            planner_agreement([0])

    # 責務: fixture の期待値（best_index・regret・rank・agreement）と一致することを確かめる。
    # 処理: fixture の各行から build_record を作り、expected と比べる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_fixture_expected_values_match(self) -> None:
        observations = read_observations(FIXTURE_PATH)
        self.assertEqual(len(observations), 4)
        for observation in observations:
            with self.subTest(observation=observation["observation_id"]):
                expected = observation["expected"]
                record = build_record(observation)
                self.assertEqual(
                    record["candidate_count"], len(observation["candidates"])
                )
                self.assertEqual(record["best_index"], expected["best_index"])
                self.assertEqual(
                    [c["rank"] for c in record["candidates"]], expected["rank"]
                )
                for candidate, value in zip(record["candidates"], expected["regret"]):
                    self.assertAlmostEqual(candidate["regret"], value, places=12)
                if expected["agreement"] is None:
                    self.assertIsNone(record["agreement"])
                else:
                    self.assertAlmostEqual(
                        record["agreement"], expected["agreement"], places=12
                    )

    # 責務: planner が無い観測では合意度が None になることを確かめる。
    # 処理: planners を省いた観測から作ったレコードの agreement と planner_choices を見る。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_record_without_planners_has_no_agreement(self) -> None:
        record = build_record(_observation("obs-x", [1.0, 2.0]))
        self.assertIsNone(record["agreement"])
        self.assertEqual(record["planner_choices"], {})

    # 責務: 入力の形式不正が行番号つきで拒否されることを確かめる。
    # 処理: 壊れた JSON と候補数が合わない行をそれぞれ書き、TeacherDataError を確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_invalid_input_lines_are_rejected(self) -> None:
        bad_json = self.root / "bad_json.jsonl"
        bad_json.write_text("{not json}\n", encoding="utf-8")
        with self.assertRaisesRegex(TeacherDataError, "1 行目"):
            read_observations(bad_json)

        mismatch = self.root / "mismatch.jsonl"
        row = _observation("obs-m", [1.0, 2.0])
        row["scores"] = [1.0]
        mismatch.write_text(json.dumps(row) + "\n", encoding="utf-8")
        with self.assertRaises(TeacherDataError):
            read_observations(mismatch)

    # 責務: 書き出した JSON Lines が同じ入力から同じバイト列になることを確かめる。
    # 処理: fixture から2回書き出し、内容が一致し、行数が観測数と一致することを見る。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_export_is_deterministic_and_counts_rows(self) -> None:
        first = self.root / "first.jsonl"
        second = self.root / "second.jsonl"
        self.assertEqual(export_records(FIXTURE_PATH, first), 4)
        self.assertEqual(export_records(FIXTURE_PATH, second), 4)
        self.assertEqual(first.read_bytes(), second.read_bytes())
        self.assertEqual(len(first.read_text(encoding="utf-8").splitlines()), 4)

    # 責務: 教師レコードの Dataset を Registry に登録し、解決で再検証できることを確かめる。
    # 処理: 一時ディレクトリに記録を書いて登録し、resolve で内容ハッシュを確かめ、改ざんを検出する。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_register_then_resolve_and_detects_tampering(self) -> None:
        registry = self.root / "registry" / "registry.json"
        dataset_dir = self.root / "registry" / "teacher-001"
        write_records(
            dataset_dir / RECORDS_FILENAME,
            [
                build_record(observation)
                for observation in read_observations(FIXTURE_PATH)
            ],
        )
        result = register_teacher_dataset(registry, dataset_dir, "teacher-001", **_META)
        self.assertEqual(result["dataset_id"], "teacher-001")

        resolved = resolve_dataset(registry, "teacher-001")
        self.assertEqual(resolved.content_hash, result["content_hash"])

        records_path = dataset_dir / RECORDS_FILENAME
        records_path.write_text(
            records_path.read_text(encoding="utf-8") + "\n", encoding="utf-8"
        )
        with self.assertRaises(DatasetIntegrityError):
            resolve_dataset(registry, "teacher-001")

    # 責務: 同じ ID で同じ内容を再登録しても結果が変わらないことを確かめる（冪等）。
    # 処理: 同じ入力で二度登録し、content_hash が一致することを見る。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_reregistration_with_same_content_is_idempotent(self) -> None:
        registry = self.root / "registry" / "registry.json"
        dataset_dir = self.root / "registry" / "teacher-002"
        export_records(FIXTURE_PATH, dataset_dir / RECORDS_FILENAME)
        first = register_teacher_dataset(registry, dataset_dir, "teacher-002", **_META)
        second = register_teacher_dataset(registry, dataset_dir, "teacher-002", **_META)
        self.assertEqual(first["content_hash"], second["content_hash"])


if __name__ == "__main__":
    unittest.main()
