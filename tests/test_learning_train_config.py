import unittest

from tools.learning.train_config import TrainConfig, PRECISIONS


# {
#   "責務": "TrainConfig の既定値、検証の正常系・異常系、PRECISIONS の中身を確認する",
#   "処理": "各テストが TrainConfig を生成し、validate(bf16_supported) の戻り値または ValueError を検査する",
#   "引数": "なし（unittest から呼ばれる）",
#   "戻り値": "なし",
#   "フィールド": "なし",
#   "副作用": "なし",
#   "エラー": "期待どおりに失敗しなければテストが失敗する",
#   "補足": "U4 の tools/learning/train_config.py に依存する"
# }
class TrainConfigTests(unittest.TestCase):
    # {
    #   "責務": "PRECISIONS が想定の精度名の組であることを確認する",
    #   "処理": "PRECISIONS をタプルとして比較する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "内容が異なれば AssertionError"
    # }
    def test_precisions_contents(self):
        self.assertEqual(PRECISIONS, ("fp32", "fp16", "bf16"))

    # {
    #   "責務": "fp32 の正常な設定が validate で None を返すことを確認する",
    #   "処理": "precision=fp32 の TrainConfig を検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出れば失敗"
    # }
    def test_fp32_is_valid(self):
        config = TrainConfig(batch_size=8, precision="fp32")
        self.assertIsNone(config.validate(bf16_supported=False))

    # {
    #   "責務": "fp16 の正常な設定が validate で None を返すことを確認する",
    #   "処理": "precision=fp16 の TrainConfig を検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出れば失敗"
    # }
    def test_fp16_is_valid(self):
        config = TrainConfig(batch_size=8, precision="fp16")
        self.assertIsNone(config.validate(bf16_supported=False))

    # {
    #   "責務": "bf16 が対応環境で正常に扱われることを確認する",
    #   "処理": "precision=bf16 の TrainConfig を bf16_supported=True で検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出れば失敗"
    # }
    def test_bf16_is_valid_when_supported(self):
        config = TrainConfig(batch_size=8, precision="bf16")
        self.assertIsNone(config.validate(bf16_supported=True))

    # {
    #   "責務": "既定値（grad_accum_steps=1, precision=fp32, grad_checkpointing=False）を確認する",
    #   "処理": "batch_size のみ指定して生成し、既定フィールドを比較する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "既定値が異なれば AssertionError"
    # }
    def test_defaults(self):
        config = TrainConfig(batch_size=4)
        self.assertEqual(config.grad_accum_steps, 1)
        self.assertEqual(config.precision, "fp32")
        self.assertFalse(config.grad_checkpointing)

    # {
    #   "責務": "batch_size=1 の境界が正常であることを確認する",
    #   "処理": "batch_size=1 を検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出れば失敗"
    # }
    def test_batch_size_one_is_valid(self):
        config = TrainConfig(batch_size=1)
        self.assertIsNone(config.validate(bf16_supported=False))

    # {
    #   "責務": "grad_accum_steps=1 の境界が正常であることを確認する",
    #   "処理": "grad_accum_steps=1 を検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出れば失敗"
    # }
    def test_grad_accum_steps_one_is_valid(self):
        config = TrainConfig(batch_size=1, grad_accum_steps=1)
        self.assertIsNone(config.validate(bf16_supported=False))

    # {
    #   "責務": "batch_size<1 が ValueError になることを確認する",
    #   "処理": "batch_size=0 と -1 を検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出なければ失敗"
    # }
    def test_batch_size_below_one_raises(self):
        for batch_size in (0, -1):
            with self.subTest(batch_size=batch_size):
                config = TrainConfig(batch_size=batch_size)
                with self.assertRaises(ValueError):
                    config.validate(bf16_supported=False)

    # {
    #   "責務": "grad_accum_steps<1 が ValueError になることを確認する",
    #   "処理": "grad_accum_steps=0 と -1 を検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出なければ失敗"
    # }
    def test_grad_accum_steps_below_one_raises(self):
        for steps in (0, -1):
            with self.subTest(grad_accum_steps=steps):
                config = TrainConfig(batch_size=1, grad_accum_steps=steps)
                with self.assertRaises(ValueError):
                    config.validate(bf16_supported=False)

    # {
    #   "責務": "未知の precision が ValueError になることを確認する",
    #   "処理": "precision='fp8' を検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出なければ失敗"
    # }
    def test_unknown_precision_raises(self):
        config = TrainConfig(batch_size=1, precision="fp8")
        with self.assertRaises(ValueError):
            config.validate(bf16_supported=True)

    # {
    #   "責務": "bf16 を非対応環境で指定すると ValueError になることを確認する",
    #   "処理": "precision=bf16 を bf16_supported=False で検証する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし",
    #   "エラー": "ValueError が出なければ失敗"
    # }
    def test_bf16_unsupported_raises(self):
        config = TrainConfig(batch_size=1, precision="bf16")
        with self.assertRaises(ValueError):
            config.validate(bf16_supported=False)


if __name__ == "__main__":
    unittest.main()
