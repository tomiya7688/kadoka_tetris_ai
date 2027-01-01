import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from tools.check_distribution_stage1 import (
    MET,
    UNCONFIRMED,
    UNMET,
    evaluate,
    item_verdicts,
    main,
)

CMAKE_TEXT = """\
find_package(SDL2 QUIET)
if(SDL2_FOUND)
    add_executable(kadoka_tetris_sdl_app app/sdl/main_sdl.cpp)
    include(cmake/windows_runtime_copy.cmake)
    kadoka_copy_sdl2_runtime(kadoka_tetris_sdl_app)
endif()
add_executable(kadoka_tetris_benchmark_cli app/benchmark/main_benchmark.cpp)
"""

HEADER_TEXT = """\
std::string resolve_data_root(std::optional<std::string> env);
std::string config_dir(const std::string& root);
"""

SDL_TEXT = """\
auto root = rt::resolve_data_root(std::nullopt, false, std::string{}, cwd);
auto loaded = rt::load_player0_key_config(rt::config_dir(root));
"""

LOADER_TEXT = (
    "InputFileLoadResult load_player0_key_config(const std::string& config_dir);\n"
)

CPU_LOADER_TEXT = """\
const char* kName = "standard_cpu.json";
auto text = read_text_file(config_dir(root) + "/" + kName);
"""


# {"責務":{"make_repo":"段階 1 の判定に必要なファイルを揃えた最小のリポジトリを作る"},
#  "処理":["CMakeLists.txt と DLL 配置のファイルを書く","データ保存先・入力・CPU 読込の各ソースを書く","with_cpu_loader が偽なら standard_cpu.json の読込を書かない"],
#  "引数":{"root":"作成先のディレクトリ","with_cpu_loader":"standard_cpu.json の読込経路を含めるか"},
#  "戻り値":{"root":"作成したリポジトリのパス"}}
def make_repo(root, with_cpu_loader=True):
    files = {
        "CMakeLists.txt": CMAKE_TEXT,
        "cmake/windows_runtime_copy.cmake": "# 空の配置定義\n",
        "runtime/include/kadoka/tetris/runtime/data_paths.hpp": HEADER_TEXT,
        "runtime/src/input_file_loader.cpp": LOADER_TEXT,
        "app/sdl/main_sdl.cpp": SDL_TEXT,
    }
    if with_cpu_loader:
        files["runtime/src/cpu_config_file.cpp"] = CPU_LOADER_TEXT
    for rel, text in files.items():
        path = root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
    return root


# {"責務":{"make_config_dir":"設定ディレクトリに input.json と standard_cpu.json を書く"},
#  "処理":["設定ディレクトリを作る","version を指定した値で 2 ファイルを書く"],
#  "引数":{"base":"作成先のディレクトリ","version":"両ファイルの version の値"},
#  "戻り値":{"config_dir":"作成した設定ディレクトリのパス"}}
def make_config_dir(base, version=1):
    config_dir = base / "UserData" / "Config"
    config_dir.mkdir(parents=True)
    (config_dir / "input.json").write_text(
        json.dumps({"version": version}), encoding="utf-8"
    )
    (config_dir / "standard_cpu.json").write_text(
        json.dumps({"version": version, "weights": {}}), encoding="utf-8"
    )
    return config_dir


class DistributionStage1Tests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.base = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def status_of(self, rows, row_id):
        return next(r[3] for r in rows if r[0] == row_id)

    def test_met_unmet_and_unconfirmed_are_all_reported(self):
        root = make_repo(self.base / "ok")
        rows = evaluate(root)
        # 満たす: Linux で確かめられる行（CMake 登録、設定ディレクトリの解決、入力の読込経路）
        for row_id in ("1.1", "1.2", "2.1", "2.2", "2.3"):
            self.assertEqual(self.status_of(rows, row_id), MET, row_id)
        # 未確認（実機）: 実機の行と、実データを指定しなかった行
        for row_id in ("1.3", "2.4", "2.5"):
            self.assertEqual(self.status_of(rows, row_id), UNCONFIRMED, row_id)
        self.assertNotIn(UNMET, [r[3] for r in rows])

    def test_unmet_when_standard_cpu_loader_is_missing(self):
        root = make_repo(self.base / "no_cpu", with_cpu_loader=False)
        rows = evaluate(root)
        self.assertEqual(self.status_of(rows, "2.3"), UNMET)
        self.assertEqual(item_verdicts(rows)[2], UNMET)
        code = main(["--root", str(root)])
        self.assertEqual(code, 1)

    def test_unmet_when_sdl_app_is_not_registered_in_cmake(self):
        root = make_repo(self.base / "no_sdl")
        (root / "CMakeLists.txt").write_text(
            CMAKE_TEXT.replace(
                "add_executable(kadoka_tetris_sdl_app", "add_library(other"
            ),
            encoding="utf-8",
        )
        rows = evaluate(root)
        self.assertEqual(self.status_of(rows, "1.1"), UNMET)
        self.assertEqual(item_verdicts(rows)[1], UNMET)

    def test_missing_cmake_file_is_unmet_without_crashing(self):
        root = make_repo(self.base / "no_cmake")
        (root / "CMakeLists.txt").unlink()
        rows = evaluate(root)
        self.assertEqual(self.status_of(rows, "1.1"), UNMET)
        self.assertEqual(self.status_of(rows, "1.2"), UNMET)

    def test_config_dir_with_valid_files_is_met(self):
        root = make_repo(self.base / "cfg_ok")
        config_dir = make_config_dir(self.base / "cfg_ok_data")
        rows = evaluate(root, config_dir)
        self.assertEqual(self.status_of(rows, "2.4"), MET)

    def test_config_dir_with_wrong_version_is_unmet(self):
        root = make_repo(self.base / "cfg_bad")
        config_dir = make_config_dir(self.base / "cfg_bad_data", version=2)
        rows = evaluate(root, config_dir)
        self.assertEqual(self.status_of(rows, "2.4"), UNMET)
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = main(["--root", str(root), "--config-dir", str(config_dir)])
        self.assertEqual(code, 1)
        self.assertIn("version が整数の 1 でない", buf.getvalue())

    def test_config_dir_missing_file_is_unmet(self):
        root = make_repo(self.base / "cfg_missing")
        config_dir = make_config_dir(self.base / "cfg_missing_data")
        (config_dir / "standard_cpu.json").unlink()
        rows = evaluate(root, config_dir)
        self.assertEqual(self.status_of(rows, "2.4"), UNMET)

    def test_main_exit_code_is_zero_when_only_met_and_unconfirmed(self):
        root = make_repo(self.base / "main_ok")
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = main(["--root", str(root)])
        self.assertEqual(code, 0)
        out = buf.getvalue()
        self.assertIn("満たさない 0 件", out)
        self.assertIn("未確認（実機） 3 件", out)


if __name__ == "__main__":
    unittest.main()
