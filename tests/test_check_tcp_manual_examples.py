import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from tools.check_tcp_manual_examples import (
    check_manual,
    extract_section_lines,
    find_examples,
    main,
)

TITLE = "## TCP 待ち受けの確認（段階 2）"
REQUEST = '{"player":0,"action":"move_left"}'
SUCCESS = '{"ok":true,"queued":true}'


def manual_text(*lines):
    """テスト用の確認手順の本文を作る。節の中の行は引数で渡す。"""
    body = "# 人間対CPU確認手順\n\n## 前の節\n\n{\"player\":7}\n\n" + TITLE + "\n\n"
    body += "\n".join(lines) + "\n\n## 次の節\n\n{\"player\":9,\"action\":\"jump\"}\n"
    return body


class CheckTcpManualExamplesTests(unittest.TestCase):
    def test_section_stops_at_next_heading(self):
        lines = extract_section_lines(manual_text("本文"))
        texts = [text for _, text in lines]
        self.assertIn("本文", texts)
        self.assertFalse(any("次の節" in text for text in texts))

    def test_missing_section_is_reported(self):
        problems, checked, skipped = check_manual("# 文書\n\n## 別の節\n")
        self.assertEqual(len(problems), 1)
        self.assertEqual((checked, skipped), (0, 0))

    def test_examples_outside_section_are_ignored(self):
        problems, checked, _ = check_manual(manual_text(f"`{REQUEST}`", f"`{SUCCESS}`"))
        self.assertEqual(problems, [])
        self.assertEqual(checked, 2)

    def test_ellipsis_fragment_is_skipped(self):
        lines = extract_section_lines(manual_text('`{"ok":false,...}`'))
        examples, skipped = find_examples(lines)
        self.assertEqual(examples, [])
        self.assertEqual(skipped, 1)

    def test_valid_examples_pass(self):
        text = manual_text(
            f"`{REQUEST}`",
            f"`{SUCCESS}`",
            '`{"ok":false,"error":"unknown action"}`',
            '`{"ok":false,"error":"player が範囲外です"}`',
            '`{"ok":false,"error":"unknown input action fields: x"}`',
        )
        problems, checked, _ = check_manual(text)
        self.assertEqual(problems, [])
        self.assertEqual(checked, 5)

    def test_broken_json_is_reported(self):
        problems, _, _ = check_manual(manual_text(f"`{REQUEST}`", '`{"player":0,}`'))
        self.assertTrue(any("JSON として読めない" in p for p in problems))

    def test_request_missing_action_is_reported(self):
        problems, _, _ = check_manual(manual_text(f"`{REQUEST}`", '`{"player":0}`'))
        self.assertTrue(any("action" in p for p in problems))

    def test_request_extra_field_is_reported(self):
        text = manual_text(f"`{REQUEST}`", '`{"player":0,"action":"hold","op":"x"}`')
        problems, _, _ = check_manual(text)
        self.assertTrue(any("op" in p for p in problems))

    def test_request_bad_player_is_reported(self):
        for bad in ('"player":-1', '"player":true', '"player":"0"', '"player":2147483648'):
            text = manual_text(f"`{REQUEST}`", "`{" + bad + ',"action":"hold"}`')
            problems, _, _ = check_manual(text)
            self.assertTrue(problems, bad)

    def test_request_unknown_action_is_reported(self):
        problems, _, _ = check_manual(manual_text(f"`{REQUEST}`", '`{"player":0,"action":"jump"}`'))
        self.assertTrue(any("jump" in p for p in problems))

    def test_response_wrong_shape_is_reported(self):
        text = manual_text(f"`{REQUEST}`", '`{"ok":true,"queued":false}`', '`{"ok":"yes"}`')
        problems, _, _ = check_manual(text)
        self.assertEqual(len(problems), 2)

    def test_response_unknown_error_is_reported(self):
        text = manual_text(f"`{REQUEST}`", '`{"ok":false,"error":"bogus"}`')
        problems, _, _ = check_manual(text)
        self.assertTrue(any("bogus" in p for p in problems))

    def test_manual_without_request_is_reported(self):
        problems, _, _ = check_manual(manual_text(f"`{SUCCESS}`"))
        self.assertTrue(any("要求の例" in p for p in problems))

    def test_main_returns_zero_for_matching_manual(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "manual.md"
            path.write_text(manual_text(f"`{REQUEST}`", f"`{SUCCESS}`"), encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(main(["--manual", str(path)]), 0)

    def test_main_returns_one_for_mismatch(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "manual.md"
            path.write_text(manual_text(f"`{REQUEST}`", '`{"player":0}`'), encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(main(["--manual", str(path)]), 1)

    def test_main_returns_one_for_unreadable_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(main(["--manual", str(Path(tmp) / "none.md")]), 1)


if __name__ == "__main__":
    unittest.main()
