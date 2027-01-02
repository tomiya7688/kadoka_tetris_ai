"""tools/check_versus_response_spec.py が、仕様書の対戦結果の例を正しく読み、例の変化で失敗することを確かめるテスト。"""

from pathlib import Path

import pytest

from tools.check_versus_response_spec import (
    DEFAULT_SPEC,
    EXIT_MISMATCH,
    EXIT_OK,
    EXIT_READ_ERROR,
    SpecReadError,
    check_shape,
    check_spec,
    extract_example_text,
    main,
    parse_example,
)

REPO_ROOT = Path(__file__).resolve().parents[1]
REAL_SPEC = REPO_ROOT / DEFAULT_SPEC
EXAMPLE_LINE = '{"ok":true,"winner":0,"draw":false}'


def spec_with_example(example: str) -> str:
    """テスト用の仕様書の本文を、対戦結果の節の例だけ差し替えて作る。"""
    return (
        "# JSONL API 仕様\n\n"
        "## 既存の節\n\n本文\n\n"
        "## 対戦結果\n\n"
        "### 利用者向けの例（応答の形）\n\n"
        "```json\n"
        f"{example}\n"
        "```\n\n"
        "## 既知の不一致\n\n本文\n"
    )


def write_spec(tmp_path: Path, text: str) -> Path:
    """テスト用の仕様書を一時フォルダに書き出し、そのパスを返す。"""
    path = tmp_path / "spec.md"
    path.write_text(text, encoding="utf-8")
    return path


def test_実際の仕様書の例は一致する():
    assert check_spec(REAL_SPEC) == []


def test_実際の仕様書の例は1行のJSONとして読める():
    example = extract_example_text(REAL_SPEC.read_text(encoding="utf-8"))
    assert example == EXAMPLE_LINE
    assert parse_example(example) == {"ok": True, "winner": 0, "draw": False}


def test_main_は一致で0を返す(capsys):
    assert main([str(REAL_SPEC)]) == EXIT_OK
    assert "一致" in capsys.readouterr().out


@pytest.mark.parametrize(
    "example",
    [
        '{"ok":true,"winner":1,"draw":false}',
        '{"ok":true,"winner":null,"draw":true}',
    ],
)
def test_正しい別の例は一致する(tmp_path, example):
    assert check_spec(write_spec(tmp_path, spec_with_example(example))) == []


@pytest.mark.parametrize(
    ("example", "fragment"),
    [
        # キーの並びが変わった
        ('{"winner":0,"ok":true,"draw":false}', "キーの並び"),
        # 項目が増えた（ticks_used を載せない仕様）
        ('{"ok":true,"winner":0,"draw":false,"ticks_used":10}', "キーの並び"),
        # 項目が足りない
        ('{"ok":true,"winner":0}', "キーの並び"),
        # ok が true でない
        ('{"ok":false,"winner":0,"draw":false}', "ok"),
        # winner が文字列
        ('{"ok":true,"winner":"0","draw":false}', "winner"),
        # winner が真偽値（整数扱いしない）
        ('{"ok":true,"winner":true,"draw":false}', "winner"),
        # winner が範囲外
        ('{"ok":true,"winner":2,"draw":false}', "winner"),
        # draw が文字列
        ('{"ok":true,"winner":0,"draw":"false"}', "draw"),
        # draw が true なのに winner が入っている
        ('{"ok":true,"winner":0,"draw":true}', "draw が true"),
        # draw が false なのに winner が null
        ('{"ok":true,"winner":null,"draw":false}', "draw が false"),
        # 改行を含む（応答は1行）
        ('{"ok":true,\n"winner":0,"draw":false}', "1行"),
    ],
)
def test_例が変わると食い違いを返す(tmp_path, example, fragment):
    problems = check_spec(write_spec(tmp_path, spec_with_example(example)))
    assert problems, f"食い違いを検出しなかった: {example}"
    assert any(fragment in problem for problem in problems)


def test_main_は食い違いで1を返す(tmp_path, capsys):
    path = write_spec(tmp_path, spec_with_example('{"ok":true,"winner":0}'))
    assert main([str(path)]) == EXIT_MISMATCH
    assert "食い違い" in capsys.readouterr().out


def test_重複したキーは読み取りで失敗する(tmp_path):
    path = write_spec(tmp_path, spec_with_example('{"ok":true,"ok":true,"winner":0,"draw":false}'))
    with pytest.raises(SpecReadError):
        check_spec(path)


def test_節が無い仕様書は読めないとして2を返す(tmp_path, capsys):
    path = write_spec(tmp_path, "# 別の仕様\n\n## 何か\n\n本文\n")
    assert main([str(path)]) == EXIT_READ_ERROR
    assert "節が見つかりません" in capsys.readouterr().err


def test_例のフェンスが無いと読めない(tmp_path):
    text = "## 対戦結果\n\n### 利用者向けの例（応答の形）\n\n本文だけ\n\n## 次\n"
    with pytest.raises(SpecReadError):
        extract_example_text(text)


def test_例がJSONでないと読めない(tmp_path):
    with pytest.raises(SpecReadError):
        parse_example("{ok:true}")


def test_check_shape_は型の検査だけで食い違いを返す():
    obj = {"ok": True, "winner": None, "draw": True}
    assert check_shape('{"ok":true,"winner":null,"draw":true}', obj) == []
    assert check_shape('{"ok":true,"winner":null,"draw":true}', {"ok": True}) != []


def test_存在しないパスは読めないとして2を返す(tmp_path):
    assert main([str(tmp_path / "無い.md")]) == EXIT_READ_ERROR
