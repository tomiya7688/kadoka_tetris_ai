import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.check_build_bat_cutover import (
    AFTER,
    BEFORE,
    DEFAULT_BAT,
    EXIT_AFTER,
    EXIT_BEFORE,
    EXIT_ERROR,
    has_pyinstaller_call,
    main,
)

BEFORE_TEXT = """\
@echo off
"%PYTHON%" -m PyInstaller ^
    --noconfirm ^
    src\\tetris\\main.py
"""

AFTER_TEXT = """\
@echo off
"%PYTHON%" -m unittest discover -s tests
rem PyInstaller は旧配布の説明としてのみ残す
"""


class HasPyinstallerCallTest(unittest.TestCase):
    def test_pyinstaller_call_is_before(self):
        self.assertTrue(has_pyinstaller_call(BEFORE_TEXT))

    def test_comment_only_mention_is_after(self):
        self.assertFalse(has_pyinstaller_call(AFTER_TEXT))

    def test_colon_colon_comment_is_ignored(self):
        self.assertFalse(has_pyinstaller_call(":: -m PyInstaller\n"))

    def test_pyinstaller_only_after_legacy_label_is_after(self):
        text = "@echo off\ngoto :legacy\nexit /b 0\n:legacy\n\"%PYTHON%\" -m PyInstaller\n"
        self.assertFalse(has_pyinstaller_call(text))

    def test_case_insensitive_call_is_before(self):
        self.assertTrue(has_pyinstaller_call("python -m pyinstaller --onedir\n"))

    def test_current_build_bat_is_before(self):
        text = DEFAULT_BAT.read_text(encoding="utf-8")
        self.assertTrue(has_pyinstaller_call(text))


class MainTest(unittest.TestCase):
    def _run(self, text):
        with tempfile.TemporaryDirectory() as tmp:
            bat = Path(tmp) / "build.bat"
            bat.write_text(text, encoding="utf-8")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                code = main(["--bat", str(bat)])
        return code, out.getvalue().strip()

    def test_before_prints_and_exits_zero(self):
        self.assertEqual(self._run(BEFORE_TEXT), (EXIT_BEFORE, BEFORE))

    def test_after_prints_and_exits_one(self):
        self.assertEqual(self._run(AFTER_TEXT), (EXIT_AFTER, AFTER))

    def test_missing_file_exits_two(self):
        with tempfile.TemporaryDirectory() as tmp:
            missing = Path(tmp) / "none.bat"
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                code = main(["--bat", str(missing)])
        self.assertEqual(code, EXIT_ERROR)

    def test_invalid_option_exits_two(self):
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(main(["--no-such-option"]), EXIT_ERROR)


if __name__ == "__main__":
    unittest.main()
