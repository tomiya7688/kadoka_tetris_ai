"""学習に使う計算デバイス（GPU / CPU）と CPU スレッド数を決めるモジュール。"""

from dataclasses import dataclass


# {
#   "責務": "選択された計算デバイスと CPU スレッド数、その理由を保持する",
#   "フィールド": {
#     "device": "\"cuda\" または \"cpu\"",
#     "threads": "CPU のとき 1 か 0（0 はライブラリ既定）。cuda のとき 0",
#     "reason": "選択理由の日本語文"
#   },
#   "副作用": "なし（イミュータブル）",
#   "補足": "frozen=True のため生成後の変更はできない"
# }
@dataclass(frozen=True)
class DevicePlan:
    # デバイス名。"cuda" か "cpu"
    device: str
    # CPU スレッド数。CPU のとき 1（並列作業中）か 0（ライブラリ既定）、cuda のとき 0
    threads: int
    # 選択理由の説明文
    reason: str


# {
#   "責務": "GPU 利用可否・指定・並列作業の有無から学習デバイスを決める",
#   "処理": [
#     "GPU を使う指定があり、CUDA が利用可能なら cuda を選ぶ",
#     "それ以外は cpu を選ぶ。並列作業中なら CPU 1 コア、そうでなければ既定スレッド",
#     "CPU 選択時の理由は GPU 不可か、GPU を使わない指定かで文言を分ける"
#   ],
#   "引数": {
#     "cuda_available": "CUDA が利用可能なら True",
#     "prefer_gpu": "GPU を使う指定なら True",
#     "parallel_work_running": "同じ環境で他の並列作業が走っていれば True"
#   },
#   "戻り値": "DevicePlan（device, threads, reason を持つイミュータブルな値）",
#   "副作用": "なし",
#   "エラー": "引数の型はチェックしない。bool として解釈する",
#   "補足": "CPU 1 コアは並列作業中の検証・学習での規定。GPU 優先の方針は呼び出し側が prefer_gpu で指定する"
# }
def select_device(
    cuda_available: bool, prefer_gpu: bool, parallel_work_running: bool
) -> DevicePlan:
    # GPU 利用の指定があり、かつ CUDA が使えるなら GPU を選ぶ
    if prefer_gpu and cuda_available:
        return DevicePlan(device="cuda", threads=0, reason="GPU を使用")

    # 以下は CPU を選ぶ場合
    # 並列作業中は他の作業と競合しないよう CPU を 1 コアに絞る
    if parallel_work_running:
        return DevicePlan(
            device="cpu",
            threads=1,
            reason="並列作業中のため CPU 1 コア",
        )

    # 並列作業がなければ、CPU の理由を GPU 不可か GPU 不使用の指定かで分ける
    if not cuda_available:
        reason = "GPU が使えないため CPU"
    else:
        reason = "GPU を使わない指定のため CPU"
    return DevicePlan(device="cpu", threads=0, reason=reason)
