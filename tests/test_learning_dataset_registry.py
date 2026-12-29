from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

from tools.learning.dataset_registry import (
    MANIFEST_SCHEMA_VERSION,
    DatasetIntegrityError,
    ManifestMissingError,
    ManifestSchemaVersionError,
    build_file_entries,
    content_hash,
    read_manifest,
    register_dataset,
    resolve_dataset,
    write_manifest,
    UnknownDatasetError,
)

# テストで使うファイル名（基準ディレクトリからの相対パス）。
DATA_FILES = ["episodes/ep1.jsonl", "episodes/ep2.jsonl"]


# 責務: 一時ディレクトリに Dataset の manifest と個別ファイルを作る補助。
# 処理: 個別ファイルを書き、files 項目を計算し、manifest を書き出す。
# 引数:
#   root: 作業用の基準ディレクトリ。
#   dataset_id: 登録する Dataset ID。
#   payload: 各ファイルに書く内容（バイト列）。
# 戻り値: manifest のパス。
def _make_dataset(
    root: Path, dataset_id: str = "ds-001", payload: bytes = b"line1\n"
) -> Path:
    for relative in DATA_FILES:
        target = root / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(payload)
    manifest = {
        "schema_version": MANIFEST_SCHEMA_VERSION,
        "dataset_id": dataset_id,
        "files": build_file_entries(root, DATA_FILES),
        "rules": 3,
        "observation_version": 2,
        "seed": 12345,
        "episode_ids": [1, 2],
        "generator_version": 7,
        "parent_artifacts": [],
    }
    manifest_path = root / "manifest.json"
    write_manifest(manifest_path, manifest)
    return manifest_path


# 責務: Dataset Registry の登録・内容ハッシュ・解決を検証する。
# 処理: 一時ディレクトリで manifest とファイルを作り、各操作の成否を確かめる。
class DatasetRegistryTests(unittest.TestCase):
    # 責務: 一時ディレクトリを用意し、テスト後に片付ける。
    # 処理: TemporaryDirectory を作り、その Path を self.root に保持する。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self._tmp.cleanup)
        self.root = Path(self._tmp.name)
        self.registry_path = self.root / "registry.json"

    # 責務: 登録した Dataset を解決すると、同じ ID と内容ハッシュが得られることを確かめる。
    # 処理: manifest を登録し、解決結果の ID・内容ハッシュ・manifest を登録値と比べる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_register_then_resolve_round_trip(self) -> None:
        manifest_path = _make_dataset(self.root)
        entry = register_dataset(self.registry_path, manifest_path)
        resolution = resolve_dataset(self.registry_path, "ds-001")
        self.assertEqual(entry["dataset_id"], "ds-001")
        self.assertEqual(resolution.dataset_id, "ds-001")
        self.assertEqual(resolution.content_hash, entry["content_hash"])
        self.assertEqual(resolution.manifest["seed"], 12345)
        self.assertEqual(resolution.root, manifest_path.parent)

    # 責務: 個別ファイルの内容を1バイト変えると、解決が改ざんとして失敗することを確かめる。
    # 処理: 登録後にファイルを書き換え、resolve_dataset が DatasetIntegrityError を送出するか確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_tampered_file_raises_integrity_error(self) -> None:
        manifest_path = _make_dataset(self.root)
        register_dataset(self.registry_path, manifest_path)
        target = self.root / DATA_FILES[0]
        target.write_bytes(b"line2\n")
        with self.assertRaises(DatasetIntegrityError):
            resolve_dataset(self.registry_path, "ds-001")

    # 責務: manifest が無い場合に解決が例外で失敗することを確かめる。
    # 処理: 登録後に manifest を削除し、resolve_dataset が ManifestMissingError を送出するか確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_missing_manifest_raises(self) -> None:
        manifest_path = _make_dataset(self.root)
        register_dataset(self.registry_path, manifest_path)
        manifest_path.unlink()
        with self.assertRaises(ManifestMissingError):
            resolve_dataset(self.registry_path, "ds-001")

    # 責務: 同じ内容のファイルと manifest からは同じ内容ハッシュが得られることを確かめる。
    # 処理: 別々のディレクトリに同じ内容の Dataset を作り、内容ハッシュを比べる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_same_content_gives_same_hash(self) -> None:
        first_dir = self.root / "a"
        second_dir = self.root / "b"
        first = read_manifest(_make_dataset(first_dir))
        second = read_manifest(_make_dataset(second_dir))
        self.assertEqual(content_hash(first), content_hash(second))

    # 責務: 内容が違えば内容ハッシュも違うことを確かめる。
    # 処理: ファイル内容だけを変えた manifest の内容ハッシュが元と異なるか確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_different_content_gives_different_hash(self) -> None:
        first = read_manifest(_make_dataset(self.root / "a", payload=b"x\n"))
        second = read_manifest(_make_dataset(self.root / "b", payload=b"y\n"))
        self.assertNotEqual(content_hash(first), content_hash(second))

    # 責務: 書き出した manifest に schema_version: 1 が入ることを確かめる。
    # 処理: manifest を書き出し、JSON の schema_version が MANIFEST_SCHEMA_VERSION（1）と一致するか確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_written_manifest_has_schema_version_1(self) -> None:
        manifest_path = _make_dataset(self.root)
        written = json.loads(manifest_path.read_text(encoding="utf-8"))
        self.assertEqual(written["schema_version"], 1)
        self.assertEqual(MANIFEST_SCHEMA_VERSION, 1)

    # 責務: 1 以外の版と版が無い manifest を、読込時に ValueError として拒否することを確かめる。
    # 処理: 版を 2、True、版無しに変えた manifest を読み、ManifestSchemaVersionError（ValueError）が出るか確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_unsupported_or_missing_schema_version_is_rejected(self) -> None:
        manifest_path = _make_dataset(self.root)
        base = json.loads(manifest_path.read_text(encoding="utf-8"))
        cases = {
            "version2": {**base, "schema_version": 2},
            "bool_true": {**base, "schema_version": True},
            "missing": {k: v for k, v in base.items() if k != "schema_version"},
        }
        for name, broken in cases.items():
            with self.subTest(case=name):
                manifest_path.write_text(json.dumps(broken), encoding="utf-8")
                with self.assertRaises(ValueError):
                    read_manifest(manifest_path)
                with self.assertRaises(ManifestSchemaVersionError):
                    read_manifest(manifest_path)

    # 責務: 版が無い manifest は書き出しも拒否し、ファイルを作らないことを確かめる。
    # 処理: schema_version を外した manifest を write_manifest に渡し、ManifestSchemaVersionError と未作成を確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_write_without_schema_version_is_rejected(self) -> None:
        manifest_path = _make_dataset(self.root)
        base = json.loads(manifest_path.read_text(encoding="utf-8"))
        del base["schema_version"]
        target = self.root / "no_version.json"
        with self.assertRaises(ManifestSchemaVersionError):
            write_manifest(target, base)
        self.assertFalse(target.exists())

    # 責務: 未登録の Dataset ID で解決が失敗することを確かめる。
    # 処理: 登録していない ID で resolve_dataset を呼び、UnknownDatasetError を確かめる。
    # 引数: self: テストインスタンス。
    # 戻り値: なし。
    def test_unknown_id_raises(self) -> None:
        _make_dataset(self.root)
        with self.assertRaises(UnknownDatasetError):
            resolve_dataset(self.registry_path, "missing")


if __name__ == "__main__":
    unittest.main()
