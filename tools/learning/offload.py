# -*- coding: utf-8 -*-
"""メモリ不足時の緩和策を順番に計画する。

責務: 学習時のメモリ不足に対して、有効にすべき緩和策の候補を優先順に返す。
GPU 上のメモリ確保は行わない。判定と候補列挙のみを行う純粋関数。
"""

# 候補の固定順序（優先度の高いものから）。
# 各候補の判定条件は plan_memory_relief 内に記述する。


# 責務: 必要メモリと利用可能メモリを比較し、不足時に緩和策の候補を優先順で返す。
# 処理: 足りていれば空リストを返す。不足なら bf16/fp16、勾配累積、勾配チェックポイント、
#       CPU オフロード、NVMe オフロードの順に、未有効のものだけを追加する。
# 引数:
#   required_mb: 必要メモリ量 (MB)。0 以上。
#   available_mb: 利用可能メモリ量 (MB)。0 以上。
#   bf16_supported: bf16 が使えるか。
#   fp16_enabled: fp16 が有効か。
#   grad_accum_steps: 現在の勾配累積ステップ数。1 以上。
#   checkpointing_enabled: 勾配チェックポイントが有効か。
#   cpu_offload_available: CPU オフロードが利用可能か。
# 戻り値: 追加すべき緩和策名のリスト。足りている場合は []。
# 例外: required_mb < 0、available_mb < 0、grad_accum_steps < 1 の場合 ValueError。
# 補足: "offload_to_nvme" は最終手段として常に末尾に含める。
def plan_memory_relief(
    required_mb: int,
    available_mb: int,
    bf16_supported: bool,
    fp16_enabled: bool,
    grad_accum_steps: int,
    checkpointing_enabled: bool,
    cpu_offload_available: bool,
) -> list[str]:
    # 引数の検査
    if required_mb < 0 or available_mb < 0:
        raise ValueError("required_mb と available_mb は 0 以上である必要があります")
    if grad_accum_steps < 1:
        raise ValueError("grad_accum_steps は 1 以上である必要があります")

    # 足りている場合は緩和策不要
    if required_mb <= available_mb:
        return []

    candidates: list[str] = []

    # 1. 精度の切り替え（bf16 優先、bf16 が使えず fp16 も無効なら fp16）
    if bf16_supported and not fp16_enabled:
        candidates.append("enable_bf16")
    elif not bf16_supported and not fp16_enabled:
        candidates.append("enable_fp16")

    # 2. 勾配累積ステップの増加（2 以上なら追加しない）
    if grad_accum_steps < 2:
        candidates.append("increase_grad_accum")

    # 3. 勾配チェックポイント
    if not checkpointing_enabled:
        candidates.append("enable_grad_checkpointing")

    # 4. CPU オフロード
    if cpu_offload_available:
        candidates.append("offload_to_cpu")

    # 5. NVMe オフロード（最終手段、必ず含める）
    candidates.append("offload_to_nvme")

    return candidates
