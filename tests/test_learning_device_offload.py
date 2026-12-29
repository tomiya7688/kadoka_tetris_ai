from __future__ import annotations

import unittest

from tools.learning.device import DevicePlan, select_device
from tools.learning.offload import plan_memory_relief

# bf16 を有効にする手順の名前（U3 の実装名と一致させること）。
PRECISION_STEP = "enable_bf16"


# {
#   責務: [DeviceSelectionTests: 学習デバイスの選択規則を検証する]
#   フィールド: [なし]
#   処理: [GPU優先、並列作業中のCPU、GPU不可時のCPUの組み合わせを確認する]
# }
class DeviceSelectionTests(unittest.TestCase):
    # {
    #   責務: [test_prefers_gpu_when_available: GPUが使え指定もあればcudaを選ぶ]
    #   処理: [cuda可用・GPU指定・並列なしでselect_deviceを呼び結果を比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_prefers_gpu_when_available(self) -> None:
        plan = select_device(
            cuda_available=True, prefer_gpu=True, parallel_work_running=False
        )
        self.assertIsInstance(plan, DevicePlan)
        self.assertEqual(plan.device, "cuda")
        self.assertEqual(plan.threads, 0)
        self.assertIsInstance(plan.reason, str)
        self.assertTrue(plan.reason)

    # {
    #   責務: [test_cpu_without_gpu_request: GPU指定がなければCPUをthreads=0で選ぶ]
    #   処理: [cuda可用だがprefer_gpu=False、並列なしで結果を比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_cpu_without_gpu_request(self) -> None:
        plan = select_device(
            cuda_available=True, prefer_gpu=False, parallel_work_running=False
        )
        self.assertEqual(plan.device, "cpu")
        self.assertEqual(plan.threads, 0)
        self.assertTrue(plan.reason)

    # {
    #   責務: [test_cpu_when_gpu_unavailable: GPUが使えない時はCPUをthreads=0で選ぶ]
    #   処理: [cuda不可・GPU指定ありで結果を比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_cpu_when_gpu_unavailable(self) -> None:
        plan = select_device(
            cuda_available=False, prefer_gpu=True, parallel_work_running=False
        )
        self.assertEqual(plan.device, "cpu")
        self.assertEqual(plan.threads, 0)
        self.assertTrue(plan.reason)

    # {
    #   責務: [test_cpu_limited_during_parallel_work: 並列作業中のCPUはthreads=1にする]
    #   処理: [cuda可用・GPU指定なし・並列作業ありでCPU選択の結果を比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_cpu_limited_during_parallel_work(self) -> None:
        plan = select_device(
            cuda_available=True, prefer_gpu=False, parallel_work_running=True
        )
        self.assertEqual(plan.device, "cpu")
        self.assertEqual(plan.threads, 1)
        self.assertTrue(plan.reason)


# {
#   責務: [MemoryReliefPlanTests: メモリ不足時の緩和手順の順序と入力検査を検証する]
#   フィールド: [なし]
#   処理: [足りる場合、全部無効、一部有効、不正値の結果を確認する]
# }
class MemoryReliefPlanTests(unittest.TestCase):
    # {
    #   責務: [test_no_action_when_memory_is_enough: 必要量が空き以下なら何もしない]
    #   処理: [required_mbがavailable_mb以下の条件で空listを確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_no_action_when_memory_is_enough(self) -> None:
        self.assertEqual(
            plan_memory_relief(
                required_mb=1000,
                available_mb=2000,
                bf16_supported=True,
                fp16_enabled=False,
                grad_accum_steps=1,
                checkpointing_enabled=False,
                cpu_offload_available=True,
            ),
            [],
        )

    # {
    #   責務: [test_all_relief_steps_when_nothing_enabled: 全部無効なら全手順を順序通り返す]
    #   処理: [全機能が無効な不足条件で手順listを比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_all_relief_steps_when_nothing_enabled(self) -> None:
        self.assertEqual(
            plan_memory_relief(
                required_mb=4000,
                available_mb=2000,
                bf16_supported=True,
                fp16_enabled=False,
                grad_accum_steps=1,
                checkpointing_enabled=False,
                cpu_offload_available=True,
            ),
            [
                PRECISION_STEP,
                "increase_grad_accum",
                "enable_grad_checkpointing",
                "offload_to_cpu",
                "offload_to_nvme",
            ],
        )

    # {
    #   責務: [test_enabled_steps_are_skipped_and_order_kept: 有効済みの手順を除き順序を保つ]
    #   処理: [fp16と勾配チェックポイントを有効にした不足条件で手順listを比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_enabled_steps_are_skipped_and_order_kept(self) -> None:
        self.assertEqual(
            plan_memory_relief(
                required_mb=4000,
                available_mb=2000,
                bf16_supported=True,
                fp16_enabled=True,
                grad_accum_steps=2,
                checkpointing_enabled=True,
                cpu_offload_available=True,
            ),
            ["offload_to_cpu", "offload_to_nvme"],
        )

    # {
    #   責務: [test_grad_accum_already_raised_is_still_order_kept: 勾配累積のみ済みでも残り手順の順序を保つ]
    #   処理: [勾配累積だけ増えた状態で残りの手順が順序通り並ぶことを比較する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_partial_enabled_keeps_remaining_order(self) -> None:
        plan = plan_memory_relief(
            required_mb=4000,
            available_mb=2000,
            bf16_supported=True,
            fp16_enabled=False,
            grad_accum_steps=4,
            checkpointing_enabled=False,
            cpu_offload_available=True,
        )
        self.assertEqual(
            plan,
            [
                PRECISION_STEP,
                "enable_grad_checkpointing",
                "offload_to_cpu",
                "offload_to_nvme",
            ],
        )

    # {
    #   責務: [test_invalid_values_raise: 負の値や勾配累積の不正値をValueErrorにする]
    #   処理: [不正な組み合わせごとにassertRaisesで例外を確認する]
    #   引数: [self: テストインスタンス]
    #   戻り値: [なし]
    # }
    def test_invalid_values_raise(self) -> None:
        valid = {
            "required_mb": 1000,
            "available_mb": 1000,
            "bf16_supported": True,
            "fp16_enabled": False,
            "grad_accum_steps": 1,
            "checkpointing_enabled": False,
            "cpu_offload_available": False,
        }
        invalid_cases = {
            "negative_required": {"required_mb": -1},
            "negative_available": {"available_mb": -1},
            "zero_grad_accum": {"grad_accum_steps": 0},
            "negative_grad_accum": {"grad_accum_steps": -3},
        }
        for name, override in invalid_cases.items():
            with self.subTest(case=name), self.assertRaises(ValueError):
                plan_memory_relief(**{**valid, **override})


if __name__ == "__main__":
    unittest.main()
