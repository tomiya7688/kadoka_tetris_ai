import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.check_build_bat_cutover import AFTER, DEFAULT_BAT, EXIT_AFTER, has_pyinstaller_call, main

ROOT = Path(__file__).resolve().parents[1]
PATCH_PATH = ROOT / "tools" / "distribution" / "build_cpp_switch.patch"
LEGACY_LABEL = ":legacy"
LEGACY_LABEL_LINE = "\r\n" + LEGACY_LABEL + "\r\n"
PYINSTALLER_BLOCK = (
    '"%PYTHON%" -m PyInstaller ^\r\n'
    "    --noconfirm ^\r\n"
    "    --clean ^\r\n"
    "    --onedir ^\r\n"
    "    --windowed ^\r\n"
    "    --name KadokaTetrisAI ^\r\n"
    "    --paths src ^\r\n"
    "    src\\tetris\\main.py\r\n"
)


# {"責務":"単一ファイルの unified diff を、元のテキストへ適用した結果を返す（適用せず文字列だけを作る）",
#  "処理":["ハンクの見出しを読む","文脈行と削除行が元のテキストと一致するかを確かめる","追加行と文脈行で新しいテキストを組み立てる"],
#  "引数":{"original":"元のテキスト（改行を保持する）","patch":"unified diff のテキスト（改行を保持する）"},
#  "戻り値":{"patched":"適用後のテキスト"},
#  "エラー":"文脈または削除行が一致しない場合は ValueError"}
def apply_unified_diff(original, patch):
    src = original.splitlines(keepends=True)
    out = []
    pos = 0
    lines = patch.splitlines(keepends=True)
    i = 0
    while i < len(lines) and not lines[i].startswith("@@"):
        i += 1
    while i < len(lines):
        header = lines[i]
        if not header.startswith("@@"):
            raise ValueError(f"unexpected line: {header!r}")
        old_start = int(header.split()[1][1:].split(",")[0]) - 1
        out.extend(src[pos:old_start])
        pos = old_start
        i += 1
        while i < len(lines) and not lines[i].startswith("@@"):
            tag, body = lines[i][:1], lines[i][1:]
            if tag in (" ", "-"):
                if pos >= len(src) or src[pos] != body:
                    raise ValueError(f"mismatch at line {pos + 1}: {body!r}")
                if tag == " ":
                    out.append(body)
                pos += 1
            elif tag == "+":
                out.append(body)
            elif tag == "\\":
                pass
            else:
                raise ValueError(f"bad hunk line: {lines[i]!r}")
            i += 1
    out.extend(src[pos:])
    return "".join(out)


class BuildCppSwitchPatchTest(unittest.TestCase):
    def setUp(self):
        self.original = DEFAULT_BAT.read_bytes().decode("utf-8")
        self.patch = PATCH_PATH.read_bytes().decode("utf-8")
        self.patched = apply_unified_diff(self.original, self.patch)

    def test_patch_targets_build_bat_only(self):
        headers = [line for line in self.patch.splitlines() if line.startswith(("--- ", "+++ "))]
        self.assertEqual(headers, ["--- a/build.bat", "+++ b/build.bat"])

    def test_patch_applies_to_current_build_bat(self):
        self.assertNotEqual(self.patched, self.original)

    def test_added_lines_are_ascii(self):
        # cmd.exe の既定の文字コードで読めるよう、build.bat に追加する行は ASCII のみにする
        for line in self.patch.splitlines():
            if line.startswith("+") and not line.startswith("+++"):
                self.assertTrue(line.encode("utf-8").isascii(), line)

    def test_default_path_has_no_pyinstaller_call_after_patch(self):
        self.assertFalse(has_pyinstaller_call(self.patched))

    def test_default_path_runs_cmake_build_after_patch(self):
        default_path = self.patched.split(LEGACY_LABEL_LINE)[0]
        self.assertIn("cmake -S . -B build-cpp-dist -DCMAKE_BUILD_TYPE=Release", default_path)
        self.assertIn("--target kadoka_tetris_sdl_app", default_path)
        self.assertIn('if /i "%~1"=="legacy" goto :legacy', default_path)

    def test_legacy_block_keeps_original_pyinstaller_call(self):
        legacy = self.patched.split(LEGACY_LABEL_LINE, 1)[1]
        self.assertIn(PYINSTALLER_BLOCK, legacy)
        self.assertIn("tools\\distribution\\smoke_test.py dist\\KadokaTetrisAI", legacy)

    def test_patched_build_bat_is_judged_after_by_checker(self):
        with tempfile.TemporaryDirectory() as tmp:
            bat = Path(tmp) / "build.bat"
            bat.write_bytes(self.patched.encode("utf-8"))
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = main(["--bat", str(bat)])
        self.assertEqual(code, EXIT_AFTER)
        self.assertEqual(out.getvalue().strip(), AFTER)

    def test_patch_rejects_changed_base(self):
        changed = self.original.replace('"%PYTHON%" -m unittest discover -s tests', '"%PYTHON%" -m unittest discover -s test', 1)
        with self.assertRaises(ValueError):
            apply_unified_diff(changed, self.patch)

    def test_build_bat_itself_is_unchanged(self):
        self.assertTrue(has_pyinstaller_call(self.original))
        self.assertIn("-m PyInstaller", self.original)
        self.assertNotIn(LEGACY_LABEL, self.original)


if __name__ == "__main__":
    unittest.main()
