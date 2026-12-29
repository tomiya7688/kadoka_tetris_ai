import contextlib
import io
import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.check_authenticode import (
    check_files,
    find_pe_files,
    main,
    pe_has_certificate_table,
    signing_enabled,
)


# {"責務":{"build_pe":"証明書テーブルの有無を指定できる最小の PE ファイルの内容を作る"},
#  "処理":["MZ ヘッダーと PE シグネチャを置く","COFF ヘッダーと Optional Header の magic を置く","データディレクトリの 5 番目（Security）に証明書テーブルを置くかを決める"],
#  "引数":{"magic":"0x10b（PE32）または 0x20b（PE32+）","signed":"証明書テーブルを指定するか"},
#  "戻り値":{"data":"PE ファイルの内容（bytes）"}}
def build_pe(magic=0x20B, signed=True):
    e_lfanew = 0x80
    buffer = bytearray(0x200)
    buffer[0:2] = b"MZ"
    struct.pack_into("<I", buffer, 0x3C, e_lfanew)
    buffer[e_lfanew : e_lfanew + 4] = b"PE\x00\x00"
    optional = e_lfanew + 4 + 20
    struct.pack_into("<H", buffer, e_lfanew + 4 + 16, 0xF0)
    struct.pack_into("<H", buffer, optional, magic)
    if magic == 0x10B:
        count_offset, directory_start = optional + 92, optional + 96
    else:
        count_offset, directory_start = optional + 108, optional + 112
    struct.pack_into("<I", buffer, count_offset, 16)
    if signed:
        struct.pack_into("<II", buffer, directory_start + 4 * 8, 0x400, 0x100)
    return bytes(buffer)


# {"責務":{"TestPeCertificateTable":"PE の証明書テーブルの有無を正しく判定できることを確かめる"},
#  "処理":["PE32+ と PE32 の署名あり・なしを判定する","MZ でない内容は ValueError になることを確かめる"],
#  "引数":{},
#  "戻り値":{}}
class TestPeCertificateTable(unittest.TestCase):
    def test_pe32_plus_with_certificate_table_is_signed(self):
        self.assertTrue(pe_has_certificate_table(build_pe(0x20B, signed=True)))

    def test_pe32_plus_without_certificate_table_is_unsigned(self):
        self.assertFalse(pe_has_certificate_table(build_pe(0x20B, signed=False)))

    def test_pe32_with_and_without_certificate_table(self):
        self.assertTrue(pe_has_certificate_table(build_pe(0x10B, signed=True)))
        self.assertFalse(pe_has_certificate_table(build_pe(0x10B, signed=False)))

    def test_non_pe_content_raises_value_error(self):
        with self.assertRaises(ValueError):
            pe_has_certificate_table(b"not a portable executable" * 10)


# {"責務":{"TestSigningEnabled":"署名用 secret の揃い具合で署名の有効・無効が決まることを確かめる"},
#  "処理":["両方の名前が非空なら有効になることを確かめる","どちらかが無い・空白だけの時は無効になることを確かめる"],
#  "引数":{},
#  "戻り値":{}}
class TestSigningEnabled(unittest.TestCase):
    def test_enabled_when_both_secrets_present(self):
        env = {"WINDOWS_SIGN_PFX_BASE64": "AAAA", "WINDOWS_SIGN_PFX_PASSWORD": "x"}
        self.assertTrue(signing_enabled(env))

    def test_disabled_when_a_secret_is_missing_or_blank(self):
        self.assertFalse(signing_enabled({"WINDOWS_SIGN_PFX_BASE64": "AAAA"}))
        self.assertFalse(
            signing_enabled(
                {"WINDOWS_SIGN_PFX_BASE64": "AAAA", "WINDOWS_SIGN_PFX_PASSWORD": "  "}
            )
        )
        self.assertFalse(signing_enabled({}))


# {"責務":{"TestMainAndFiles":"ディレクトリ単位の検査と --decide の出力、終了コードを確かめる"},
#  "処理":["未署名の exe があれば --require-signed が 1 を返すことを確かめる","署名済みだけなら 0 を返すことを確かめる","--decide の表示と secret 名の扱いを確かめる"],
#  "引数":{},
#  "戻り値":{}}
class TestMainAndFiles(unittest.TestCase):
    def test_require_signed_fails_when_an_exe_is_unsigned(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "app.exe").write_bytes(build_pe(signed=True))
            (root / "sub").mkdir()
            (root / "sub" / "lib.dll").write_bytes(build_pe(signed=False))
            (root / "readme.txt").write_text("not a PE", encoding="utf-8")
            self.assertEqual(len(find_pe_files(tmp)), 2)
            with (
                contextlib.redirect_stdout(io.StringIO()),
                contextlib.redirect_stderr(io.StringIO()),
            ):
                self.assertEqual(main(["--dir", tmp, "--require-signed"]), 1)
            results = dict(
                (Path(p).name, s) for p, s in check_files(find_pe_files(tmp))
            )
            self.assertEqual(results, {"app.exe": True, "lib.dll": False})

    def test_require_signed_passes_when_all_pe_files_are_signed(self):
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "app.exe").write_bytes(build_pe(signed=True))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(main(["--dir", tmp, "--require-signed"]), 0)

    def test_decide_prints_enabled_flag_without_secret_values(self):
        env = {
            "WINDOWS_SIGN_PFX_BASE64": "SECRET-VALUE",
            "WINDOWS_SIGN_PFX_PASSWORD": "PASS-VALUE",
        }
        out = io.StringIO()
        with patch.dict("os.environ", env, clear=True), contextlib.redirect_stdout(out):
            self.assertEqual(main(["--decide"]), 0)
        self.assertEqual(out.getvalue(), "enabled=true\n")
        self.assertNotIn("SECRET-VALUE", out.getvalue())


if __name__ == "__main__":
    unittest.main()
