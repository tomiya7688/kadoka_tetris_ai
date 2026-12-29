"""tools.learning.bridge の JSONL 投入と例外の検査を行う unittest。

共有ライブラリは KADOKA_TETRIS_BRIDGE_LIB、無ければ build-cpp の既定ファイルを使う。
どちらも無い環境では実ライブラリを使うテストを skip する。
"""

import os
import unittest
from pathlib import Path
from unittest import mock

from tools.learning.bridge import (
    JSONL_MIN_RESPONSE_CAPACITY,
    KT_OK,
    KT_OUT_OF_RANGE,
    LIBRARY_ENV_VAR,
    BridgeError,
    BridgeLibraryNotSpecifiedError,
    NativeJsonlBridge,
    load_library,
)

# {
#   "責務": "リポジトリ内の既定の共有ライブラリのパスを保持する",
#   "補足": "既存の build-cpp の成果物を使う。無ければ None 扱いで skip する"
# }
REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_LIBRARY = REPO_ROOT / "build-cpp" / "libkadoka_tetris_bridge.so"


# {
#   "責務": "実ライブラリを使うテストに使える共有ライブラリのパスを探す",
#   "処理": [
#     "環境変数 KADOKA_TETRIS_BRIDGE_LIB のファイルがあれば、そのパスを返す",
#     "無ければ build-cpp の既定ファイルがあれば、そのパスを返す",
#     "どちらも無ければ None を返す"
#   ],
#   "引数": "なし",
#   "戻り値": "共有ライブラリのパス（文字列）。見つからなければ None",
#   "副作用": "なし",
#   "エラー": "なし"
# }
def _available_library_path():
    # 環境変数で指定されたファイルを優先する
    env_path = os.environ.get(LIBRARY_ENV_VAR)
    if env_path and os.path.isfile(env_path):
        return env_path
    # 既存の build-cpp の成果物を使う
    if DEFAULT_LIBRARY.is_file():
        return str(DEFAULT_LIBRARY)
    return None


LIBRARY_PATH = _available_library_path()
SKIP_REASON = (
    "共有ライブラリが無いため skip します。"
    f"{LIBRARY_ENV_VAR} を指定するか、{DEFAULT_LIBRARY} を用意してください"
)


class LibraryNotSpecifiedTest(unittest.TestCase):
    # {
    #   "責務": "ライブラリ未指定時に分かりやすい例外が出ることを確認する",
    #   "処理": [
    #     "環境変数を取り除いた状態で、引数無しの load_library を呼ぶ",
    #     "BridgeLibraryNotSpecifiedError が出て、環境変数名が例外文に含まれることを確認する",
    #     "NativeJsonlBridge も同じ例外になることを確認する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし（失敗時は unittest が例外を報告する）",
    #   "副作用": "環境変数を一時的に変更し、テスト後に元へ戻す",
    #   "エラー": "期待と異なる例外は失敗として報告する"
    # }
    def test_missing_library_raises_clear_error(self):
        with mock.patch.dict(os.environ):
            os.environ.pop(LIBRARY_ENV_VAR, None)
            with self.assertRaises(BridgeLibraryNotSpecifiedError) as context:
                load_library()
            self.assertIn(LIBRARY_ENV_VAR, str(context.exception))
            with self.assertRaises(BridgeLibraryNotSpecifiedError):
                NativeJsonlBridge([1])

    # {
    #   "責務": "存在しないパスを指定したときに BridgeError が出ることを確認する",
    #   "処理": [
    #     "存在しないファイルのパスで load_library を呼ぶ",
    #     "BridgeError が出ることを確認する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "期待と異なる例外は失敗として報告する"
    # }
    def test_nonexistent_library_path_raises_bridge_error(self):
        with self.assertRaises(BridgeError):
            load_library("/nonexistent/libkadoka_tetris_bridge.so")

    # {
    #   "責務": "seed の件数が範囲外なら、ライブラリを読まずに BridgeError が出ることを確認する",
    #   "処理": [
    #     "空の seed 列と 65 件の seed 列で NativeJsonlBridge を作る",
    #     "どちらも BridgeError になることを確認する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "期待と異なる例外は失敗として報告する"
    # }
    def test_seed_count_out_of_range_raises(self):
        with self.assertRaises(BridgeError):
            NativeJsonlBridge([])
        with self.assertRaises(BridgeError):
            NativeJsonlBridge(list(range(65)))


@unittest.skipUnless(LIBRARY_PATH, SKIP_REASON)
class NativeJsonlBridgeTest(unittest.TestCase):
    # {
    #   "責務": "実ライブラリで Runtime を1つ作り、各テストで使う",
    #   "処理": [
    #     "既定の seed 1件で NativeJsonlBridge を作る",
    #     "テスト後に close する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "Runtime を作成し、tearDown で解放する",
    #   "エラー": "ライブラリの読込に失敗すれば、テストは失敗として報告する"
    # }
    def setUp(self):
        self.bridge = NativeJsonlBridge([5], library_path=LIBRARY_PATH)

    # {
    #   "責務": "テストで作った Runtime を解放する",
    #   "処理": ["close を呼ぶ（close 済みでも安全）"],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "Runtime を解放する",
    #   "エラー": "なし"
    # }
    def tearDown(self):
        self.bridge.close()

    # {
    #   "責務": "正常な行の成功応答が 25 バイトで、容量 26 が最小であることを確認する",
    #   "処理": [
    #     "容量 25 では KT_OUT_OF_RANGE になり、必要長 26 が返り、sequence が変わらないことを確認する",
    #     "容量 26 では成功応答 {\"ok\":true,\"queued\":true} が返り、応答長が 25 であることを確認する",
    #     "成功時だけ sequence が1進むことを確認する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "Runtime へ move_left を1件投入する",
    #   "エラー": "期待と異なる値は失敗として報告する"
    # }
    def test_valid_line_success_response_length(self):
        line = '{"player":0,"action":"move_left"}'
        self.assertEqual(JSONL_MIN_RESPONSE_CAPACITY, 26)

        status, text, needed = self.bridge.submit_line_with_capacity(line, 25)
        self.assertEqual(status, KT_OUT_OF_RANGE)
        self.assertEqual(needed, 26)
        self.assertEqual(self.bridge.next_sequence, 0)

        status, text, length = self.bridge.submit_line_with_capacity(line, 26)
        self.assertEqual(status, KT_OK)
        self.assertEqual(length, 25)
        self.assertEqual(text, '{"ok":true,"queued":true}')
        self.assertEqual(self.bridge.next_sequence, 1)

    # {
    #   "責務": "submit_line が成功応答を文字列で返すことを確認する",
    #   "処理": [
    #     "正常な move_left を submit_line で投入する",
    #     "応答が成功応答と一致し、sequence が1進むことを確認する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "Runtime へ move_left を1件投入する",
    #   "エラー": "期待と異なる値は失敗として報告する"
    # }
    def test_submit_line_returns_success_response(self):
        response = self.bridge.submit_line('{"player":0,"action":"move_left"}')
        self.assertEqual(response, '{"ok":true,"queued":true}')
        self.assertEqual(self.bridge.next_sequence, 1)

    # {
    #   "責務": "不正な JSON 行がエラー応答になり、状態が変わらないことを確認する",
    #   "処理": [
    #     "途中で切れた JSON を submit_line に渡す",
    #     "応答が {\"ok\":false,...} で始まり、sequence が変わらないことを確認する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "エラー応答は Runtime の状態を変えない",
    #   "エラー": "期待と異なる応答は失敗として報告する"
    # }
    def test_invalid_json_returns_error_response(self):
        response = self.bridge.submit_line('{"player":0,"action":')
        self.assertTrue(response.startswith('{"ok":false,"error":"'), response)
        self.assertEqual(self.bridge.next_sequence, 0)

    # {
    #   "責務": "close 後の投入が BridgeError になり、二重 close が安全なことを確認する",
    #   "処理": [
    #     "close を2回呼ぶ",
    #     "close 後に submit_line を呼び、BridgeError になることを確認する"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "Runtime を解放する",
    #   "エラー": "期待と異なる動作は失敗として報告する"
    # }
    def test_close_is_idempotent_and_blocks_submit(self):
        self.bridge.close()
        self.bridge.close()
        with self.assertRaises(BridgeError):
            self.bridge.submit_line('{"player":0,"action":"move_left"}')


if __name__ == "__main__":
    unittest.main()
