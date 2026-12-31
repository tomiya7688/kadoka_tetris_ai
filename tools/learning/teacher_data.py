"""候補配置の教師データ（regret と複数 planner の合意度）を作る。

設計: docs/機能説明/候補配置の教師regret.md の採用案C。
regret と順位の定義は core/include/kadoka/tetris/placement_regret.hpp と一致させる。
標準ライブラリ（json, math, dataclasses, pathlib）だけを使い、CPU 1 コアで動く。
入力は観測ごとの候補スコアを並べた JSON Lines、出力は候補ごとの regret と順位の JSON Lines。
"""

from __future__ import annotations

import json
import math
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from tools.learning.dataset_registry import (
    MANIFEST_SCHEMA_VERSION,
    build_file_entries,
    register_dataset,
    write_manifest,
)

# 教師レコードを書き出すファイル名（Dataset の基準ディレクトリからの相対パス）。
RECORDS_FILENAME = "regret_records.jsonl"

# 同じ dataset ディレクトリに置く manifest のファイル名。
MANIFEST_FILENAME = "manifest.json"


# {
#   "責務": ["TeacherDataError: 教師データの入力・検査の失敗を表す"],
#   "処理": ["入力行の形式不正や評価値の不備を、行番号つきの例外として呼び出し元へ渡す"],
#   "エラー": ["候補数・スコア数・座標の型などが規則に合わない場合に送出する"],
#   "補足": ["ValueError でもあるため、値の不正として捕まえる呼び出し元にも対応する"]
# }
class TeacherDataError(ValueError):
    pass


# {
#   "責務": ["CandidateRegret: 候補ごとの最良との差と順位を保持する"],
#   "フィールド": [{"best_index": "最良候補の添字（同点は列挙順で先のもの）", "regret": "各候補の最良値との差（0以上）", "rank": "各候補の順位（1始まり、同点は列挙順）"}],
#   "処理": ["candidate_regret の計算結果を不変の値として呼び出し元へ渡す"],
#   "副作用": ["なし"],
#   "補足": ["C++ の CandidateRegret と同じ意味。rank は列挙順に依存する"]
# }
@dataclass(frozen=True)
class CandidateRegret:
    best_index: int
    regret: tuple[float, ...]
    rank: tuple[int, ...]


# {
#   "責務": ["_is_finite_number: 値が bool を除く有限の数値かを確かめる"],
#   "処理": ["bool を拒否し、int と float のうち有限の値だけを真とする"],
#   "引数": [{"value": "検査する値"}],
#   "戻り値": ["有限の数値なら True、それ以外は False"],
#   "副作用": ["なし"],
#   "エラー": ["なし"],
#   "補足": ["JSON の true を数値として通さないために bool を先に除く"]
# }
def _is_finite_number(value: Any) -> bool:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return False
    return math.isfinite(float(value))


# {
#   "責務": ["candidate_regret: 候補の評価値から最良候補との差と順位を求める"],
#   "処理": ["1: 評価値の最大値に最初に達した添字を最良とする 2: 各候補の regret を最大値との差として求める 3: 評価値の降順・同点は列挙順で並べ、その位置から1始まりの順位を求める"],
#   "引数": [{"scores": "候補ごとの評価値（大きいほど良い）。候補の列挙順に並べる"}],
#   "戻り値": ["CandidateRegret（best_index・regret・rank）。regret は 0 以上で最良候補は 0"],
#   "副作用": ["入力を変更しない"],
#   "エラー": ["scores が空の場合、または有限でない要素を含む場合は TeacherDataError を送出する"],
#   "補足": ["placement_regret.hpp の candidate_regret と同じ規則。計算量は候補数 n に対して O(n log n)"]
# }
def candidate_regret(scores: list[float]) -> CandidateRegret:
    if len(scores) == 0:
        raise TeacherDataError("scores は1件以上にしてください")
    for value in scores:
        if not _is_finite_number(value):
            raise TeacherDataError(f"評価値は有限の数値にしてください: {value!r}")

    values = [float(value) for value in scores]
    count = len(values)
    # 最大値に最初に達した添字を最良とする（同点は列挙順で先のもの）。
    best_value = max(values)
    best_index = values.index(best_value)
    regret = tuple(best_value - value for value in values)

    # 評価値の降順に並べ、同点は列挙順にして、並び位置を1始まりの順位にする。
    order = sorted(range(count), key=lambda index: (-values[index], index))
    rank = [0] * count
    for position, index in enumerate(order, start=1):
        rank[index] = position
    return CandidateRegret(best_index=best_index, regret=regret, rank=tuple(rank))


# {
#   "責務": ["planner_agreement: 同じ観測を見た planner の選択がどれだけ一致するかを求める"],
#   "処理": ["1: planner の組 i<j を全て列挙する 2: 選んだ候補が同じ組の数を数える 3: 一致した組数に 2/(n(n-1)) を掛ける"],
#   "引数": [{"choices": "planner ごとに選んだ候補の添字。要素数は planner の数 n（2以上）"}],
#   "戻り値": ["合意度 A(o)。0 以上 1 以下で、全 planner 一致のとき 1"],
#   "副作用": ["入力を変更しない"],
#   "エラー": ["choices の要素数が 2 未満の場合は TeacherDataError を送出する"],
#   "補足": ["n=1 の合意度は定義しない。C++ の planner_agreement と同じ式"]
# }
def planner_agreement(choices: list[int]) -> float:
    count = len(choices)
    if count < 2:
        raise TeacherDataError("合意度は planner が2つ以上の場合だけ定義します")
    same = 0
    for i in range(count):
        for j in range(i + 1, count):
            if choices[i] == choices[j]:
                same += 1
    return 2.0 * same / (count * (count - 1))


# {
#   "責務": ["_validate_observation: 入力の1観測が教師データの規則に合うかを確かめる"],
#   "処理": ["観測 ID、候補の座標、スコアの数と有限性、planner のスコアの数を検査する"],
#   "引数": [{"observation": "検査する1観測の dict"}, {"line_no": "エラー表示用の行番号（任意）"}],
#   "戻り値": ["なし"],
#   "副作用": ["なし"],
#   "エラー": ["規則に合わない場合は TeacherDataError を送出する"],
#   "補足": ["expected は検証用の値なので、ここでは形式を見ない"]
# }
def _validate_observation(observation: Any, line_no: int | None = None) -> None:
    where = f"{line_no} 行目: " if line_no is not None else ""
    if not isinstance(observation, dict):
        raise TeacherDataError(f"{where}観測は JSON オブジェクトにしてください")
    observation_id = observation.get("observation_id")
    if not isinstance(observation_id, str) or observation_id == "":
        raise TeacherDataError(f"{where}observation_id は空でない文字列にしてください")

    candidates = observation.get("candidates")
    if not isinstance(candidates, list) or len(candidates) == 0:
        raise TeacherDataError(f"{where}candidates は1件以上の一覧にしてください")
    for candidate in candidates:
        if not isinstance(candidate, dict):
            raise TeacherDataError(f"{where}candidates の各要素は dict にしてください")
        for key in ("x", "y", "rotation"):
            value = candidate.get(key)
            if isinstance(value, bool) or not isinstance(value, int):
                raise TeacherDataError(f"{where}{key} は整数にしてください")

    count = len(candidates)
    scores = observation.get("scores")
    if not isinstance(scores, list) or len(scores) != count:
        raise TeacherDataError(f"{where}scores は candidates と同じ件数にしてください")
    for value in scores:
        if not _is_finite_number(value):
            raise TeacherDataError(
                f"{where}評価値は有限の数値にしてください: {value!r}"
            )

    planners = observation.get("planners")
    if planners is None:
        return
    if not isinstance(planners, dict):
        raise TeacherDataError(
            f"{where}planners は名前から評価値一覧への dict にしてください"
        )
    for name, planner_scores in planners.items():
        if not isinstance(planner_scores, list) or len(planner_scores) != count:
            raise TeacherDataError(
                f"{where}planner {name} の評価値は candidates と同じ件数にしてください"
            )
        for value in planner_scores:
            if not _is_finite_number(value):
                raise TeacherDataError(
                    f"{where}planner {name} の評価値は有限の数値にしてください: {value!r}"
                )


# {
#   "責務": ["build_record: 1観測から教師レコード（候補ごとの regret と順位、合意度）を作る"],
#   "処理": ["1: 観測を検査する 2: scores から regret と順位を求める 3: planners があれば各 planner の選択を求め、2件以上なら合意度を求める 4: 候補ごとの値と合わせて1レコードにする"],
#   "引数": [{"observation": "入力の1観測（observation_id・candidates・scores・任意で planners）"}],
#   "戻り値": ["observation_id・candidate_count・best_index・agreement・planner_choices・candidates を持つ dict"],
#   "副作用": ["入力を変更しない"],
#   "エラー": ["入力が規則に合わない場合は TeacherDataError を送出する"],
#   "補足": ["planner が1件以下、または無い場合は agreement を None にする（n=1 は未定義のため）"]
# }
def build_record(observation: dict[str, Any]) -> dict[str, Any]:
    _validate_observation(observation)
    scores = observation["scores"]
    primary = candidate_regret(scores)

    planner_choices: dict[str, int] = {}
    planners = observation.get("planners") or {}
    for name in sorted(planners):
        planner_choices[name] = candidate_regret(planners[name]).best_index
    agreement = None
    if len(planner_choices) >= 2:
        agreement = planner_agreement(
            [planner_choices[name] for name in sorted(planner_choices)]
        )

    candidates = []
    for index, candidate in enumerate(observation["candidates"]):
        candidates.append(
            {
                "x": candidate["x"],
                "y": candidate["y"],
                "rotation": candidate["rotation"],
                "score": float(scores[index]),
                "regret": primary.regret[index],
                "rank": primary.rank[index],
            }
        )
    return {
        "observation_id": observation["observation_id"],
        "candidate_count": len(candidates),
        "best_index": primary.best_index,
        "agreement": agreement,
        "planner_choices": planner_choices,
        "candidates": candidates,
    }


# {
#   "責務": ["read_observations: JSON Lines の入力を読み、観測の一覧にする"],
#   "処理": ["空行を飛ばし、1行ずつ JSON として読み、観測の検査を通したものを順に返す"],
#   "引数": [{"input_path": "入力 JSON Lines のパス"}],
#   "戻り値": ["観測 dict の一覧（入力の行順）"],
#   "副作用": ["ファイルを読み取るだけで、変更はしない"],
#   "エラー": ["JSON の形式不正や規則違反は行番号つきの TeacherDataError を送出する"],
#   "補足": ["expected などの検証用の項目は読み飛ばさず、そのまま観測に残す"]
# }
def read_observations(input_path: Path) -> list[dict[str, Any]]:
    observations = []
    with input_path.open("r", encoding="utf-8") as handle:
        for line_no, line in enumerate(handle, start=1):
            text = line.strip()
            if text == "":
                continue
            try:
                observation = json.loads(text)
            except json.JSONDecodeError as error:
                raise TeacherDataError(
                    f"{line_no} 行目の JSON が不正です: {error}"
                ) from error
            _validate_observation(observation, line_no)
            observations.append(observation)
    return observations


# {
#   "責務": ["write_records: 教師レコードを JSON Lines として書き出す"],
#   "処理": ["1レコードを1行にキー昇順・空白なし・UTF-8 で書き、親ディレクトリを作る"],
#   "引数": [{"output_path": "書き出し先のパス"}, {"records": "build_record で作ったレコードの一覧"}],
#   "戻り値": ["書き出した行数"],
#   "副作用": ["output_path のファイルを作成または上書きする"],
#   "エラー": ["NaN や無限大を含む値は ValueError を送出する"],
#   "補足": ["同じ入力からは必ず同じバイト列になる（内容ハッシュの安定のため）"]
# }
def write_records(output_path: Path, records: list[dict[str, Any]]) -> int:
    output_path.parent.mkdir(parents=True, exist_ok=True)
    with output_path.open("w", encoding="utf-8", newline="\n") as handle:
        for record in records:
            text = json.dumps(
                record,
                sort_keys=True,
                separators=(",", ":"),
                ensure_ascii=False,
                allow_nan=False,
            )
            handle.write(text + "\n")
    return len(records)


# {
#   "責務": ["export_records: 入力の JSON Lines から教師レコードの JSON Lines を作る"],
#   "処理": ["観測を読み、各観測からレコードを作り、出力先へ書き出す"],
#   "引数": [{"input_path": "入力 JSON Lines のパス"}, {"output_path": "出力 JSON Lines のパス"}],
#   "戻り値": ["書き出した観測（レコード）の件数"],
#   "副作用": ["output_path のファイルを作成または上書きする"],
#   "エラー": ["入力の不備は TeacherDataError を送出する"],
#   "補足": ["1観測ずつ変換するが、全件を読んでから書くため途中の失敗で出力を残さない"]
# }
def export_records(input_path: Path, output_path: Path) -> int:
    records = [
        build_record(observation) for observation in read_observations(input_path)
    ]
    return write_records(output_path, records)


# {
#   "責務": ["register_teacher_dataset: 教師レコードの Dataset を manifest 経由で Registry に登録する"],
#   "処理": ["dataset_dir の RECORDS_FILENAME から files を作り、manifest を書き、dataset_registry.register_dataset で登録する"],
#   "引数": [{"registry_path": "Registry ファイルのパス"}, {"dataset_dir": "レコードと manifest を置くディレクトリ（Registry と同じ配下にする）"}, {"dataset_id": "登録する Dataset ID"}, {"rules": "判定規則の識別（整数・文字列・dict など。浮動小数点は不可）"}, {"observation_version": "観測の版（整数）"}, {"seed": "乱数 seed（整数）"}, {"episode_ids": "元にしたエピソード ID の整数一覧"}, {"generator_version": "生成器の版（整数）"}, {"parent_artifacts": "元にした成果物の一覧"}],
#   "戻り値": ["register_dataset の戻り値（dataset_id・content_hash・manifest）"],
#   "副作用": ["dataset_dir の manifest.json を書き、Registry に追記する"],
#   "エラー": ["ファイル欠損は DatasetIntegrityError、同じ ID で内容が違う場合は DatasetConflictError を送出する"],
#   "補足": ["manifest に浮動小数点を入れない規則は dataset_registry 側で検査される"]
# }
def register_teacher_dataset(
    registry_path: Path,
    dataset_dir: Path,
    dataset_id: str,
    *,
    rules: Any,
    observation_version: int,
    seed: int,
    episode_ids: list[int],
    generator_version: int,
    parent_artifacts: list[Any],
) -> dict[str, Any]:
    manifest = {
        "schema_version": MANIFEST_SCHEMA_VERSION,
        "dataset_id": dataset_id,
        "files": build_file_entries(dataset_dir, [RECORDS_FILENAME]),
        "rules": rules,
        "observation_version": observation_version,
        "seed": seed,
        "episode_ids": episode_ids,
        "generator_version": generator_version,
        "parent_artifacts": parent_artifacts,
    }
    manifest_path = dataset_dir / MANIFEST_FILENAME
    write_manifest(manifest_path, manifest)
    return register_dataset(registry_path, manifest_path)
