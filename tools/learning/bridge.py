"""C++ Tetris Runtime の共有ライブラリを ctypes から呼び、JSONL 1行を投入する bridge。

設計の正本は docs/機能説明/Python学習bridge.md（採用案A: in-process C ABI と ctypes、暫定）。
"""

import ctypes
import os
from typing import Optional, Sequence, Tuple

# {
#   "責務": "共有ライブラリのパスを指定する環境変数名を保持する",
#   "補足": "引数 library_path が無いときだけ参照する"
# }
LIBRARY_ENV_VAR = "KADOKA_TETRIS_BRIDGE_LIB"

# {
#   "責務": "kt_submit_jsonl_line が要求する最小の応答バッファ容量（NUL を含む）を保持する",
#   "補足": "成功応答 {\"ok\":true,\"queued\":true} は 25 バイトなので、NUL を含めて 26 バイト"
# }
JSONL_MIN_RESPONSE_CAPACITY = 26

# {
#   "責務": "C ABI の status 値（enum kt_status）を名前付きで保持する",
#   "補足": "c_api.h の enum kt_status と同じ値"
# }
KT_OK = 0
KT_INVALID_ARGUMENT = 1
KT_OUT_OF_RANGE = 2

# {
#   "責務": "C ABI の ABI バージョンとして照合する値を保持する",
#   "補足": "c_api.h の kt_abi_version が返す v1 と一致させる"
# }
EXPECTED_ABI_VERSION = 1


# {
#   "責務": "bridge の利用時に発生する例外の基底クラスを提供する",
#   "補足": "ライブラリ未指定・読込失敗・ABI 不一致・C ABI の失敗を区別して捕捉できるようにする"
# }
class BridgeError(RuntimeError):
    pass


# {
#   "責務": "共有ライブラリのパスが指定されていないことを知らせる",
#   "補足": "引数と環境変数の両方が無いときに送出する。環境変数名を例外文に含める"
# }
class BridgeLibraryNotSpecifiedError(BridgeError):
    pass


# {
#   "責務": "C ABI の呼び出しが失敗した（status が KT_OK 以外）ことを知らせる",
#   "フィールド": {
#     "function": "失敗した C 関数名",
#     "status": "C ABI が返した status 値"
#   }
# }
class BridgeCallError(BridgeError):
    def __init__(self, function: str, status: int) -> None:
        super().__init__(f"{function} が status {status} を返しました")
        self.function = function
        self.status = status


# {
#   "責務": "共有ライブラリを読み込み、必要な関数の型を設定して返す",
#   "処理": [
#     "library_path が None なら環境変数 KADOKA_TETRIS_BRIDGE_LIB を見る",
#     "どちらも無ければ BridgeLibraryNotSpecifiedError を送出する",
#     "パスのファイルが無ければ BridgeError を送出する",
#     "ctypes.CDLL で読み込み、kt_abi_version が期待値と一致するか確認する",
#     "一致しなければ BridgeError を送出する"
#   ],
#   "引数": {
#     "library_path": "共有ライブラリのパス。None なら環境変数を使う"
#   },
#   "戻り値": "関数の型を設定済みの ctypes.CDLL",
#   "副作用": "共有ライブラリを読み込む（プロセス内に常駐する）",
#   "エラー": "BridgeLibraryNotSpecifiedError / BridgeError"
# }
def load_library(library_path: Optional[str] = None) -> ctypes.CDLL:
    # 引数が無ければ環境変数を見る
    path = library_path if library_path is not None else os.environ.get(LIBRARY_ENV_VAR)
    if not path:
        raise BridgeLibraryNotSpecifiedError(
            f"共有ライブラリのパスが未指定です。引数 library_path か環境変数 {LIBRARY_ENV_VAR} で指定してください"
        )
    if not os.path.isfile(path):
        raise BridgeError(f"共有ライブラリが見つかりません: {path}")

    library = ctypes.CDLL(path)
    _configure_signatures(library)

    # ABI バージョンが一致しない共有ライブラリは使わない
    version = library.kt_abi_version()
    if version != EXPECTED_ABI_VERSION:
        raise BridgeError(
            f"ABI バージョンが一致しません: 期待 {EXPECTED_ABI_VERSION}, 実際 {version}"
        )
    return library


# {
#   "責務": "bridge が使う C ABI 関数の引数型と戻り値型を設定する",
#   "処理": [
#     "kt_abi_version、kt_create、kt_destroy、kt_submit_jsonl_line の型を設定する"
#   ],
#   "引数": {
#     "library": "関数の型を設定する ctypes.CDLL"
#   },
#   "戻り値": "なし",
#   "副作用": "library の関数オブジェクトの argtypes と restype を書き換える",
#   "エラー": "必要な関数が無い共有ライブラリでは AttributeError が送出される"
# }
def _configure_signatures(library: ctypes.CDLL) -> None:
    library.kt_abi_version.argtypes = []
    library.kt_abi_version.restype = ctypes.c_uint32

    library.kt_create.argtypes = [
        ctypes.POINTER(ctypes.c_uint64),
        ctypes.c_uint32,
        ctypes.POINTER(ctypes.c_void_p),
    ]
    library.kt_create.restype = ctypes.c_int32

    library.kt_destroy.argtypes = [ctypes.c_void_p]
    library.kt_destroy.restype = None

    library.kt_submit_jsonl_line.argtypes = [
        ctypes.c_void_p,
        ctypes.c_char_p,
        ctypes.c_uint32,
        ctypes.POINTER(ctypes.c_uint64),
        ctypes.c_char_p,
        ctypes.c_uint32,
        ctypes.POINTER(ctypes.c_uint32),
    ]
    library.kt_submit_jsonl_line.restype = ctypes.c_int32


# {
#   "責務": "共有ライブラリの Runtime ハンドルを持ち、JSONL 1行の投入を行う",
#   "処理": [
#     "コンストラクタで kt_create を呼び、ハンドルを作る",
#     "submit_line で kt_submit_jsonl_line を呼ぶ。バッファ不足なら必要長で再試行する",
#     "close で kt_destroy を1回だけ呼ぶ"
#   ],
#   "フィールド": {
#     "_library": "読み込み済みの ctypes.CDLL",
#     "_handle": "kt_runtime へのポインタ（close 後は None）",
#     "next_sequence": "次に投入する sequence 番号。成功時だけ C ABI が1進める"
#   },
#   "副作用": "Runtime を作成し、close まで保持する。投入は Runtime の状態を変える",
#   "エラー": "BridgeError / BridgeCallError",
#   "補足": "同じハンドルへの呼び出しは直列にする。並列 worker は独立したインスタンスを使う"
# }
class NativeJsonlBridge:
    # {
    #   "責務": "共有ライブラリを読み込み、指定 seed で Runtime を作る",
    #   "処理": [
    #     "load_library で共有ライブラリを読み込む",
    #     "seeds の件数（1〜64）を確認してから kt_create を呼ぶ",
    #     "status が KT_OK でなければ BridgeCallError を送出する"
    #   ],
    #   "引数": {
    #     "seeds": "seed の列（1〜64 件）",
    #     "library_path": "共有ライブラリのパス。None なら環境変数を使う"
    #   },
    #   "戻り値": "なし（生成されたインスタンス）",
    #   "副作用": "kt_create によりハンドルを作る",
    #   "エラー": "BridgeLibraryNotSpecifiedError / BridgeError / BridgeCallError"
    # }
    def __init__(
        self, seeds: Sequence[int], library_path: Optional[str] = None
    ) -> None:
        if not 1 <= len(seeds) <= 64:
            raise BridgeError(f"seed は 1〜64 件です: {len(seeds)} 件")

        self._library = load_library(library_path)
        # 投入の sequence。C ABI が成功時だけ1進める
        self.next_sequence = 0
        self._handle: Optional[ctypes.c_void_p] = None

        seed_array = (ctypes.c_uint64 * len(seeds))(*seeds)
        handle = ctypes.c_void_p()
        status = self._library.kt_create(seed_array, len(seeds), ctypes.byref(handle))
        if status != KT_OK:
            raise BridgeCallError("kt_create", status)
        self._handle = handle

    # {
    #   "責務": "JSONL 1行を投入し、応答 JSON を文字列で返す",
    #   "処理": [
    #     "既定容量（26 バイト）のバッファで kt_submit_jsonl_line を呼ぶ",
    #     "KT_OUT_OF_RANGE なら response_length の必要長で同じ行を再試行する（状態は変わらない）",
    #     "KT_OK 以外の status は BridgeCallError にする"
    #   ],
    #   "引数": {
    #     "line": "改行を除いた1行の JSONL 要求（UTF-8 で C ABI へ渡す）"
    #   },
    #   "戻り値": "応答 JSON の文字列（NUL を除く）",
    #   "副作用": "成功時だけ Runtime へ1件投入し、next_sequence が1進む",
    #   "エラー": "ハンドルが無いとき BridgeError。C ABI の失敗は BridgeCallError",
    #   "補足": "不正な JSON は KT_OK のまま {\"ok\":false,...} が返るため、応答の中身を呼び出し側で判定する"
    # }
    def submit_line(self, line: str) -> str:
        status, response, needed = self.submit_line_with_capacity(
            line, JSONL_MIN_RESPONSE_CAPACITY
        )
        if status == KT_OUT_OF_RANGE:
            # 応答が長い場合は C ABI が返す必要長（NUL を含む）で再試行する（失敗時は副作用が無い）
            status, response, _ = self.submit_line_with_capacity(line, needed)
        if status != KT_OK:
            raise BridgeCallError("kt_submit_jsonl_line", status)
        return response

    # {
    #   "責務": "指定した容量のバッファで JSONL 1行を投入し、status・応答・必要長を返す",
    #   "処理": [
    #     "容量分の ctypes バッファを用意し、kt_submit_jsonl_line を呼ぶ",
    #     "応答長と必要長を読み、応答文字列を作る"
    #   ],
    #   "引数": {
    #     "line": "改行を除いた1行の JSONL 要求",
    #     "capacity": "応答バッファの容量（NUL を含む）"
    #   },
    #   "戻り値": "(status, 応答文字列, response_length) の tuple。KT_OUT_OF_RANGE 時の応答文字列は空",
    #   "副作用": "成功時だけ Runtime へ投入し、next_sequence が1進む",
    #   "エラー": "ハンドルが無いとき BridgeError",
    #   "補足": "検査用に容量を指定できる公開メソッド。通常は submit_line を使う"
    # }
    def submit_line_with_capacity(
        self, line: str, capacity: int
    ) -> Tuple[int, str, int]:
        if self._handle is None:
            raise BridgeError("Runtime は close 済みです")

        raw = line.encode("utf-8")
        line_buffer = ctypes.create_string_buffer(raw, len(raw))
        response_buffer = ctypes.create_string_buffer(capacity)
        sequence = ctypes.c_uint64(self.next_sequence)
        response_length = ctypes.c_uint32(0)

        status = self._library.kt_submit_jsonl_line(
            self._handle,
            line_buffer,
            len(raw),
            ctypes.byref(sequence),
            response_buffer,
            capacity,
            ctypes.byref(response_length),
        )

        # 成功時だけ sequence が進むので、その時だけ反映する。応答文字列は成功時だけ作る
        text = ""
        if status == KT_OK:
            self.next_sequence = sequence.value
            text = response_buffer.value.decode("utf-8")

        # 成功時は応答長（NUL を除く）、KT_OUT_OF_RANGE 時は必要長（NUL を含む）が入る
        return status, text, response_length.value

    # {
    #   "責務": "Runtime ハンドルを解放する",
    #   "処理": [
    #     "ハンドルが残っていれば kt_destroy を1回呼び、ハンドルを捨てる",
    #     "2回目以降の呼び出しは何もしない"
    #   ],
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "Runtime を解放する",
    #   "エラー": "なし"
    # }
    def close(self) -> None:
        if self._handle is not None:
            self._library.kt_destroy(self._handle)
            self._handle = None

    # {
    #   "責務": "with 文の開始時に自身を返す",
    #   "引数": "なし",
    #   "戻り値": "自身"
    # }
    def __enter__(self) -> "NativeJsonlBridge":
        return self

    # {
    #   "責務": "with 文の終了時に Runtime を解放する",
    #   "引数": {
    #     "exc_type": "例外の型（未使用）",
    #     "exc": "例外（未使用）",
    #     "tb": "トレースバック（未使用）"
    #   },
    #   "戻り値": "None（例外を握りつぶさない）",
    #   "副作用": "close を呼ぶ"
    # }
    def __exit__(self, exc_type, exc, tb) -> None:
        self.close()
