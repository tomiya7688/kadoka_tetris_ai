"""学習 Dataset Registry（登録・内容ハッシュ・解決時の再検証）。

設計: docs/機能説明/学習Dataset Registry.md の採用案。
標準ライブラリ（hashlib, json, pathlib）だけを使います。
"""

from __future__ import annotations

import hashlib
import json
from pathlib import Path
from typing import Any

# manifest の必須項目（設計書の表と一致させること）。
MANIFEST_REQUIRED_KEYS = (
    "dataset_id",
    "files",
    "rules",
    "observation_version",
    "seed",
    "episode_ids",
    "generator_version",
    "parent_artifacts",
)

# {
#   "責務": {
#     "MANIFEST_SCHEMA_VERSION": "manifest の形式の版を表す"
#   },
#   "処理": [
#     "manifest の schema_version として書き出す値と、読込時に受け付ける値を兼ねる"
#   ],
#   "フィールド": {
#     "MANIFEST_SCHEMA_VERSION": "整数 1 の固定値"
#   },
#   "副作用": {},
#   "補足": [
#     "内容ハッシュには含めない。版が変わっても内容が同じなら内容ハッシュは変わらない"
#   ]
# }
MANIFEST_SCHEMA_VERSION = 1

# 内容ハッシュの計算に使うファイル内容の読み取り単位（1 MiB）。
_CHUNK_SIZE = 1024 * 1024

# Registry ファイルの既定の保存形式の版。
REGISTRY_FORMAT_VERSION = 1


# {
#   "責務": {
#     "DatasetError": "Dataset Registry の失敗を表す基底例外"
#   },
#   "処理": [
#     "登録・解決で検出した失敗の共通の型を提供する"
#   ],
#   "フィールド": {},
#   "補足": [
#     "各失敗の種類は派生例外で区別する"
#   ]
# }
class DatasetError(Exception):
    pass


# {
#   "責務": {
#     "ManifestMissingError": "manifest ファイルが無いことを表す"
#   },
#   "処理": [
#     "読み取り時に manifest のパスが存在しないと送出する"
#   ],
#   "フィールド": {},
#   "エラー": {
#     "ManifestMissingError": "manifest が無い場合に送出する"
#   }
# }
class ManifestMissingError(DatasetError):
    pass


# {
#   "責務": {
#     "ManifestValidationError": "manifest の形式や必須項目の不備を表す"
#   },
#   "処理": [
#     "必須項目の欠落、不正なパス、浮動小数点の値などを検出する"
#   ],
#   "フィールド": {},
#   "エラー": {
#     "ManifestValidationError": "manifest が設計の規則に合わない場合に送出する"
#   }
# }
class ManifestValidationError(DatasetError):
    pass


# {
#   "責務": {
#     "ManifestSchemaVersionError": "manifest の schema_version が無い、または対応外であることを表す"
#   },
#   "処理": [
#     "版が無い場合と MANIFEST_SCHEMA_VERSION 以外の場合に送出する"
#   ],
#   "フィールド": {},
#   "エラー": {
#     "ManifestSchemaVersionError": "読込と書き出しの両方で、版が合わない manifest を拒否する"
#   },
#   "補足": [
#     "ValueError でもあるため、値の不正として捕まえる呼び出し元にも対応する"
#   ]
# }
class ManifestSchemaVersionError(ManifestValidationError, ValueError):
    pass


# {
#   "責務": {
#     "UnknownDatasetError": "Registry に無い Dataset ID を表す"
#   },
#   "処理": [
#     "解決時に ID を引けなかったことを示す"
#   ],
#   "フィールド": {},
#   "エラー": {
#     "UnknownDatasetError": "Registry に ID が無い、または Registry が無い場合に送出する"
#   }
# }
class UnknownDatasetError(DatasetError):
    pass


# {
#   "責務": {
#     "DatasetIntegrityError": "ファイルや内容ハッシュの不一致を表す"
#   },
#   "処理": [
#     "欠損ファイル、SHA-256 不一致、内容ハッシュ不一致を検出する"
#   ],
#   "フィールド": {},
#   "エラー": {
#     "DatasetIntegrityError": "改ざんや欠損を検出した場合に送出する"
#   }
# }
class DatasetIntegrityError(DatasetError):
    pass


# {
#   "責務": {
#     "DatasetConflictError": "同じ ID で内容の違う登録を表す"
#   },
#   "処理": [
#     "既存の登録と内容ハッシュが違う場合に送出し、上書きしない"
#   ],
#   "フィールド": {},
#   "エラー": {
#     "DatasetConflictError": "同じ Dataset ID で内容ハッシュが異なる場合に送出する"
#   }
# }
class DatasetConflictError(DatasetError):
    pass


# {
#   "責務": {
#     "DatasetResolution": "解決に成功した Dataset の内容を保持する"
#   },
#   "処理": [
#     "解決が成功した後に、呼び出し元へ検証済みの情報を渡す"
#   ],
#   "フィールド": {
#     "dataset_id": "Dataset ID",
#     "content_hash": "検証済みの内容ハッシュ",
#     "manifest": "読み込んだ manifest",
#     "root": "個別ファイルの基準ディレクトリ"
#   },
#   "副作用": {},
#   "補足": [
#     "この値を作るのは resolve_dataset だけとする"
#   ]
# }
class DatasetResolution:
    def __init__(
        self,
        dataset_id: str,
        content_hash: str,
        manifest: dict[str, Any],
        root: Path,
    ) -> None:
        # 各フィールドを保持する。
        self.dataset_id = dataset_id
        self.content_hash = content_hash
        self.manifest = manifest
        self.root = root


# {
#   "責務": {
#     "sha256_file": "ファイルの SHA-256 とバイト数を計算する"
#   },
#   "処理": [
#     "ファイルを一定サイズずつ読む",
#     "ハッシュとサイズを更新する"
#   ],
#   "引数": {
#     "path": "読み取るファイルのパス"
#   },
#   "戻り値": {
#     "sha256/bytes": "小文字16進数の SHA-256 と バイト数の整数を持つ dict"
#   },
#   "副作用": {
#     "path のファイル": "読み取るだけで、変更はしない"
#   },
#   "エラー": {
#     "OSError": "ファイルが無い場合に送出する"
#   },
#   "補足": [
#     "大容量ファイルでもメモリを使い切らないよう分割して読む"
#   ]
# }
def sha256_file(path: Path) -> dict[str, Any]:
    digest = hashlib.sha256()
    size = 0
    with path.open("rb") as handle:
        while True:
            chunk = handle.read(_CHUNK_SIZE)
            if not chunk:
                break
            digest.update(chunk)
            size += len(chunk)
    return {"sha256": digest.hexdigest(), "bytes": size}


# {
#   "責務": {
#     "canonical_json_bytes": "同じ値から必ず同じバイト列を作る"
#   },
#   "処理": [
#     "キーを昇順、空白なし、UTF-8 の JSON にエンコードする"
#   ],
#   "引数": {
#     "value": "JSON 化する値（dict・list・str・int・bool・None のみ）"
#   },
#   "戻り値": {
#     "bytes": "正規化 JSON の UTF-8 バイト列"
#   },
#   "副作用": {},
#   "エラー": {
#     "ValueError / TypeError": "浮動小数点など JSON 化の規則外の値の場合に送出する"
#   },
#   "補足": [
#     "内容ハッシュと Recipe ハッシュの共通の正規化に使う"
#   ]
# }
def canonical_json_bytes(value: Any) -> bytes:
    text = json.dumps(
        value,
        sort_keys=True,
        separators=(",", ":"),
        ensure_ascii=False,
        allow_nan=False,
    )
    return text.encode("utf-8")


# {
#   "責務": {
#     "content_hash": "Dataset の内容を表す内容ハッシュを求める"
#   },
#   "処理": [
#     "ファイル一覧を相対パス昇順に並べる",
#     "必須項目（dataset_id と files を除く）と合わせて正規化 JSON にする",
#     "正規化 JSON の SHA-256 を求める"
#   ],
#   "引数": {
#     "manifest": "検証済みの manifest の dict"
#   },
#   "戻り値": {
#     "content_hash": "小文字16進数の SHA-256 文字列"
#   },
#   "副作用": {},
#   "エラー": {
#     "ManifestValidationError": "manifest の files が不正な場合に送出する"
#   },
#   "補足": [
#     "登録時刻や登録者は含めない。dataset_id は ID と内容を分けるため含めない"
#   ]
# }
def content_hash(manifest: dict[str, Any]) -> str:
    files = _normalized_file_entries(manifest.get("files"))
    fields = {
        key: manifest[key]
        for key in MANIFEST_REQUIRED_KEYS
        if key not in ("dataset_id", "files")
    }
    # ファイル一覧と必須項目を1つの値にまとめて正規化する。
    value = {"files": files, "fields": fields}
    return hashlib.sha256(canonical_json_bytes(value)).hexdigest()


# {
#   "責務": {
#     "read_manifest": "manifest を読み、形式を検査して返す"
#   },
#   "処理": [
#     "JSON を読む",
#     "必須項目とファイル一覧と数値の型を検査する"
#   ],
#   "引数": {
#     "manifest_path": "manifest ファイルのパス"
#   },
#   "戻り値": {
#     "manifest": "検査済みの manifest の dict"
#   },
#   "副作用": {
#     "manifest_path のファイル": "読み取るだけで、変更はしない"
#   },
#   "エラー": {
#     "ManifestMissingError": "ファイルが無い場合に送出する",
#     "ManifestValidationError": "形式不正の場合に送出する",
#     "ManifestSchemaVersionError": "版が無い・対応外の場合に送出する（ValueError でもある）"
#   },
#   "補足": [
#     "個別ファイルの実在確認は行わない。それは登録と解決の役目"
#   ]
# }
def read_manifest(manifest_path: Path) -> dict[str, Any]:
    if not manifest_path.is_file():
        raise ManifestMissingError(f"manifest が見つかりません: {manifest_path}")
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        raise ManifestValidationError(
            f"manifest の JSON が不正です: {error}"
        ) from error
    _validate_manifest(manifest)
    return manifest


# {
#   "責務": {
#     "write_manifest": "検査済みの manifest を正規化 JSON として書き出す"
#   },
#   "処理": [
#     "形式を検査する",
#     "キー昇順で整形して UTF-8 で保存する"
#   ],
#   "引数": {
#     "manifest_path": "書き出し先のパス",
#     "manifest": "書き出す manifest の dict"
#   },
#   "戻り値": [],
#   "副作用": {
#     "manifest_path のファイル": "作成または上書きする"
#   },
#   "エラー": {
#     "ManifestValidationError": "形式不正の場合に送出し、ファイルは書かない（版の不一致は ManifestSchemaVersionError）"
#   },
#   "補足": [
#     "files の sha256 と bytes は build_file_entries で作ったものを渡す"
#   ]
# }
def write_manifest(manifest_path: Path, manifest: dict[str, Any]) -> None:
    _validate_manifest(manifest)
    text = json.dumps(manifest, sort_keys=True, ensure_ascii=False, indent=2)
    manifest_path.parent.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(text + "\n", encoding="utf-8")


# {
#   "責務": {
#     "build_file_entries": "基準ディレクトリ内のファイルから files 項目を作る"
#   },
#   "処理": [
#     "相対パスごとに SHA-256 とバイト数を計算する",
#     "パス順に並べる"
#   ],
#   "引数": {
#     "root": "個別ファイルの基準ディレクトリ",
#     "relative_paths": "基準ディレクトリからの相対パスの一覧"
#   },
#   "戻り値": {
#     "entries": "path・sha256・bytes を持つ dict の一覧（パス昇順）"
#   },
#   "副作用": {
#     "root のファイル": "読み取るだけで、変更はしない"
#   },
#   "エラー": {
#     "DatasetIntegrityError": "ファイルが無い場合に送出する",
#     "ManifestValidationError": "パスが不正な場合に送出する"
#   },
#   "補足": [
#     "manifest の作成補助。生成物の場所は呼び出し元が決める"
#   ]
# }
def build_file_entries(root: Path, relative_paths: list[str]) -> list[dict[str, Any]]:
    entries = []
    for relative in relative_paths:
        _check_relative_path(relative)
        target = root / relative
        if not target.is_file():
            raise DatasetIntegrityError(f"ファイルが見つかりません: {relative}")
        info = sha256_file(target)
        entries.append(
            {"path": relative, "sha256": info["sha256"], "bytes": info["bytes"]}
        )
    return _normalized_file_entries(entries)


# {
#   "責務": {
#     "register_dataset": "manifest と個別ファイルを Registry に登録する"
#   },
#   "処理": [
#     "manifest を検査する",
#     "各ファイルの SHA-256 を照合する",
#     "内容ハッシュを求める",
#     "同じ ID が無ければ Registry に追記して保存する"
#   ],
#   "引数": {
#     "registry_path": "Registry ファイルのパス",
#     "manifest_path": "登録する manifest のパス"
#   },
#   "戻り値": {
#     "dataset_id": "登録された ID",
#     "content_hash": "内容ハッシュ",
#     "manifest": "Registry からの manifest の相対パス"
#   },
#   "副作用": {
#     "registry_path のファイル": "同じ ID が無い場合に追記して保存する"
#   },
#   "エラー": {
#     "DatasetIntegrityError": "ファイル欠損・ハッシュ不一致の場合に送出する",
#     "DatasetConflictError": "同じ ID で内容が違う場合に送出する"
#   },
#   "補足": [
#     "同じ ID で同じ内容ハッシュなら何も変えず既存の登録を返す（冪等）"
#   ]
# }
def register_dataset(registry_path: Path, manifest_path: Path) -> dict[str, Any]:
    manifest = read_manifest(manifest_path)
    root = manifest_path.parent
    # 登録時にファイルの実体を照合し、記録値と違えば登録を失敗させる。
    verify_files(root, manifest["files"])
    digest = content_hash(manifest)

    registry = load_registry(registry_path)
    dataset_id = manifest["dataset_id"]
    existing = registry["datasets"].get(dataset_id)
    if existing is not None:
        if existing["content_hash"] != digest:
            raise DatasetConflictError(
                f"同じ ID で内容が違います: {dataset_id} "
                f"期待={existing['content_hash']} 実際={digest}"
            )
        return {"dataset_id": dataset_id, **existing}

    entry = {
        "content_hash": digest,
        "manifest": _relative_to_registry(registry_path, manifest_path),
    }
    registry["datasets"][dataset_id] = entry
    _save_registry(registry_path, registry)
    return {"dataset_id": dataset_id, **entry}


# {
#   "責務": {
#     "resolve_dataset": "Registry の Dataset を再検証して解決する"
#   },
#   "処理": [
#     "ID を引く",
#     "manifest を読む",
#     "各ファイルの SHA-256 を再計算する",
#     "内容ハッシュを照合する"
#   ],
#   "引数": {
#     "registry_path": "Registry ファイルのパス",
#     "dataset_id": "解決する Dataset ID"
#   },
#   "戻り値": {
#     "resolution": "検証済みの DatasetResolution"
#   },
#   "副作用": {
#     "registry_path のファイル": "読み取るだけで、Registry は変更しない"
#   },
#   "エラー": {
#     "UnknownDatasetError": "未知の ID の場合に送出する",
#     "ManifestMissingError": "manifest 欠損の場合に送出する",
#     "DatasetIntegrityError": "改ざんや欠損の場合に送出する"
#   },
#   "補足": [
#     "1つでも失敗したら結果を返さない。代替データで続行しない"
#   ]
# }
def resolve_dataset(registry_path: Path, dataset_id: str) -> DatasetResolution:
    registry = load_registry(registry_path)
    entry = registry["datasets"].get(dataset_id)
    if entry is None:
        raise UnknownDatasetError(f"未知の Dataset ID です: {dataset_id}")

    manifest_path = registry_path.parent / _check_relative_path(entry["manifest"])
    manifest = read_manifest(manifest_path)
    root = manifest_path.parent
    # 個別ファイルを再計算して記録値と照合する。
    verify_files(root, manifest["files"])
    digest = content_hash(manifest)
    if digest != entry["content_hash"]:
        raise DatasetIntegrityError(
            f"内容ハッシュが一致しません: {dataset_id} "
            f"期待={entry['content_hash']} 実際={digest}"
        )
    return DatasetResolution(dataset_id, digest, manifest, root)


# {
#   "責務": {
#     "verify_files": "記録された files の SHA-256 とバイト数を実ファイルと照合する"
#   },
#   "処理": [
#     "各エントリについて欠損を確かめる",
#     "SHA-256 とバイト数を再計算して比べる"
#   ],
#   "引数": {
#     "root": "個別ファイルの基準ディレクトリ",
#     "files": "照合する files の一覧"
#   },
#   "戻り値": [],
#   "副作用": {
#     "root のファイル": "読み取るだけで、変更はしない"
#   },
#   "エラー": {
#     "DatasetIntegrityError": "欠損や不一致の場合に送出し、どのファイルが違うかをメッセージに含める"
#   },
#   "補足": [
#     "最初の不一致で止める。全件の結果は返さない"
#   ]
# }
def verify_files(root: Path, files: list[dict[str, Any]]) -> None:
    for entry in files:
        target = root / entry["path"]
        if not target.is_file():
            raise DatasetIntegrityError(f"ファイルが欠損しています: {entry['path']}")
        actual = sha256_file(target)
        if actual["sha256"] != entry["sha256"] or actual["bytes"] != entry["bytes"]:
            raise DatasetIntegrityError(
                f"ファイルが改変されています: {entry['path']} "
                f"期待={entry['sha256']} 実際={actual['sha256']}"
            )


# {
#   "責務": {
#     "load_registry": "Registry を読み込み、無ければ空の Registry を返す"
#   },
#   "処理": [
#     "ファイルが無ければ空の構造を作る",
#     "あれば JSON を読んで datasets の存在を確かめる"
#   ],
#   "引数": {
#     "registry_path": "Registry ファイルのパス"
#   },
#   "戻り値": {
#     "registry": "version と datasets を持つ Registry の dict"
#   },
#   "副作用": {
#     "registry_path のファイル": "読み取るだけで、作成はしない"
#   },
#   "エラー": {
#     "ManifestValidationError": "JSON が不正な場合や datasets が無い場合に送出する"
#   },
#   "補足": [
#     "形式は単一 JSON とする。設計書の未解決事項を参照"
#   ]
# }
def load_registry(registry_path: Path) -> dict[str, Any]:
    if not registry_path.is_file():
        return {"version": REGISTRY_FORMAT_VERSION, "datasets": {}}
    try:
        registry = json.loads(registry_path.read_text(encoding="utf-8"))
    except json.JSONDecodeError as error:
        raise ManifestValidationError(
            f"Registry の JSON が不正です: {error}"
        ) from error
    if not isinstance(registry.get("datasets"), dict):
        raise ManifestValidationError("Registry に datasets がありません")
    return registry


# {
#   "責務": {
#     "_save_registry": "Registry を一時ファイル経由で安全に保存する"
#   },
#   "処理": [
#     "同じディレクトリに一時ファイルを書く",
#     "一時ファイルで元のファイルを置き換える"
#   ],
#   "引数": {
#     "registry_path": "保存先のパス",
#     "registry": "保存する Registry の dict"
#   },
#   "戻り値": [],
#   "副作用": {
#     "registry_path のファイル": "置き換えて差し替える"
#   },
#   "エラー": {
#     "OSError": "書き込みに失敗した場合に送出し、元のファイルは残す"
#   },
#   "補足": [
#     "途中で壊れた Registry を残さないため一時ファイルを使う"
#   ]
# }
def _save_registry(registry_path: Path, registry: dict[str, Any]) -> None:
    registry_path.parent.mkdir(parents=True, exist_ok=True)
    temporary = registry_path.with_name(registry_path.name + ".tmp")
    text = json.dumps(registry, sort_keys=True, ensure_ascii=False, indent=2)
    temporary.write_text(text + "\n", encoding="utf-8")
    temporary.replace(registry_path)


# {
#   "責務": {
#     "_relative_to_registry": "manifest の場所を Registry の場所からの相対パスにする"
#   },
#   "処理": [
#     "両方を絶対パスにする",
#     "Registry のディレクトリ配下かを確かめて相対化する"
#   ],
#   "引数": {
#     "registry_path": "Registry ファイルのパス",
#     "manifest_path": "manifest のパス"
#   },
#   "戻り値": {
#     "relative_path": "Registry のディレクトリからの / 区切りの相対パス文字列"
#   },
#   "副作用": {},
#   "エラー": {
#     "DatasetError": "Registry のディレクトリの外にある場合に送出する"
#   },
#   "補足": [
#     "外部パスを登録すると環境ごとに解決できなくなるため禁止する"
#   ]
# }
def _relative_to_registry(registry_path: Path, manifest_path: Path) -> str:
    base = registry_path.resolve().parent
    try:
        relative = manifest_path.resolve().relative_to(base)
    except ValueError as error:
        raise DatasetError(
            "manifest は Registry と同じディレクトリ配下に置いてください"
        ) from error
    return _check_relative_path(relative.as_posix())


# {
#   "責務": {
#     "_check_relative_path": "パスが安全な相対パスかを確かめる"
#   },
#   "処理": [
#     "空・絶対パス・.. を含むパスを拒否する",
#     "/ 区切りの文字列を返す"
#   ],
#   "引数": {
#     "path": "検査するパス（文字列）"
#   },
#   "戻り値": {
#     "path": "検査を通った / 区切りの相対パス文字列"
#   },
#   "副作用": {},
#   "エラー": {
#     "ManifestValidationError": "安全でないパスの場合に送出する"
#   },
#   "補足": [
#     "manifest の files と Registry の manifest 位置の両方で使う"
#   ]
# }
def _check_relative_path(path: str) -> str:
    if not isinstance(path, str) or path == "":
        raise ManifestValidationError("パスは空でない文字列にしてください")
    if path.startswith("/") or "\\" in path or ":" in path.split("/")[0]:
        raise ManifestValidationError(f"相対パスではありません: {path}")
    parts = path.split("/")
    if any(part in ("", ".", "..") for part in parts):
        raise ManifestValidationError(f"安全でないパスです: {path}")
    return "/".join(parts)


# {
#   "責務": {
#     "_normalized_file_entries": "files 一覧を検査し、パス昇順の正規形にする"
#   },
#   "処理": [
#     "各エントリの型と値を検査する",
#     "重複パスを拒否する",
#     "パス順に並べる"
#   ],
#   "引数": {
#     "files": "検査する files の一覧"
#   },
#   "戻り値": {
#     "entries": "path・sha256・bytes だけを持つ dict の一覧（パス昇順）"
#   },
#   "副作用": {},
#   "エラー": {
#     "ManifestValidationError": "形式不正や重複の場合に送出する"
#   },
#   "補足": [
#     "sha256 は小文字16進数64桁、bytes は 0 以上の整数に限る"
#   ]
# }
def _normalized_file_entries(files: Any) -> list[dict[str, Any]]:
    if not isinstance(files, list) or not files:
        raise ManifestValidationError("files は1件以上の一覧にしてください")
    normalized = []
    seen: set[str] = set()
    for item in files:
        if not isinstance(item, dict):
            raise ManifestValidationError("files の各要素は dict にしてください")
        path = _check_relative_path(item.get("path"))
        digest = item.get("sha256")
        size = item.get("bytes")
        if (
            not isinstance(digest, str)
            or len(digest) != 64
            or any(c not in "0123456789abcdef" for c in digest)
        ):
            raise ManifestValidationError(f"sha256 の形式が不正です: {path}")
        if not isinstance(size, int) or isinstance(size, bool) or size < 0:
            raise ManifestValidationError(f"bytes は0以上の整数にしてください: {path}")
        if path in seen:
            raise ManifestValidationError(f"パスが重複しています: {path}")
        seen.add(path)
        normalized.append({"path": path, "sha256": digest, "bytes": size})
    normalized.sort(key=lambda entry: entry["path"])
    return normalized


# {
#   "責務": {
#     "_validate_manifest": "manifest の必須項目と値の型を検査する"
#   },
#   "処理": [
#     "schema_version を確かめる",
#     "必須キーの欠落を確かめる",
#     "files を検査する",
#     "浮動小数点を含まないことを確かめる"
#   ],
#   "引数": {
#     "manifest": "検査する manifest"
#   },
#   "戻り値": [],
#   "副作用": {},
#   "エラー": {
#     "ManifestSchemaVersionError": "版が無い・対応外の場合に送出する",
#     "ManifestValidationError": "その他の不備の場合に送出する"
#   },
#   "補足": [
#     "内容ハッシュを安定させるため、浮動小数点の値は JSON に入れない"
#   ]
# }
def _validate_manifest(manifest: Any) -> None:
    if not isinstance(manifest, dict):
        raise ManifestValidationError("manifest は JSON オブジェクトにしてください")
    # 版が無い、または対応外の値の manifest は読まない（bool の True は 1 として扱わない）。
    if "schema_version" not in manifest:
        raise ManifestSchemaVersionError("schema_version が無い manifest は読めません")
    version = manifest["schema_version"]
    if (
        isinstance(version, bool)
        or not isinstance(version, int)
        or version != MANIFEST_SCHEMA_VERSION
    ):
        raise ManifestSchemaVersionError(
            f"未対応の schema_version です: {version!r}（対応は {MANIFEST_SCHEMA_VERSION} のみ）"
        )
    missing = [key for key in MANIFEST_REQUIRED_KEYS if key not in manifest]
    if missing:
        raise ManifestValidationError(f"必須項目が不足しています: {', '.join(missing)}")
    if not isinstance(manifest["dataset_id"], str) or manifest["dataset_id"] == "":
        raise ManifestValidationError("dataset_id は空でない文字列にしてください")
    _normalized_file_entries(manifest["files"])
    _reject_floats(manifest)


# {
#   "責務": {
#     "_reject_floats": "値の中に浮動小数点が無いことを確かめる"
#   },
#   "処理": [
#     "dict と list を再帰的にたどる",
#     "float が見つかれば失敗させる"
#   ],
#   "引数": {
#     "value": "検査する値"
#   },
#   "戻り値": [],
#   "副作用": {},
#   "エラー": {
#     "ManifestValidationError": "float が見つかった場合に送出する"
#   },
#   "補足": [
#     "数値は整数だけにする、という設計書の規則を守るため"
#   ]
# }
def _reject_floats(value: Any) -> None:
    if isinstance(value, float):
        raise ManifestValidationError("浮動小数点の値は manifest に入れられません")
    if isinstance(value, dict):
        for item in value.values():
            _reject_floats(item)
    elif isinstance(value, list):
        for item in value:
            _reject_floats(item)
