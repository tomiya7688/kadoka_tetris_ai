"""学習設定の値オブジェクトと検証を定義するモジュール。"""

from dataclasses import dataclass

# 許可する精度の一覧。
# {
#   "責務": "学習時に指定できる数値精度の種類を保持する",
#   "値": ["fp32", "fp16", "bf16"]
# }
PRECISIONS = ("fp32", "fp16", "bf16")


# {
#   "責務": "学習の設定値を不変に保持する",
#   "処理": "フィールドを保持し、validate で妥当性を検査できるようにする",
#   "フィールド": {
#     "batch_size": "1 回のバッチサイズ（1 以上）",
#     "grad_accum_steps": "勾配累積のステップ数（1 以上、既定 1）",
#     "precision": "数値精度（PRECISIONS のいずれか、既定 fp32）",
#     "grad_checkpointing": "勾配チェックポイントを使うか（既定 False）"
#   },
#   "副作用": "なし（frozen のため生成後は変更不可）",
#   "エラー": "値の検証は validate で行う",
#   "補足": "GPU 利用時の精度と勾配チェックポイントの指定に使う"
# }
@dataclass(frozen=True)
class TrainConfig:
    batch_size: int
    grad_accum_steps: int = 1
    precision: str = "fp32"
    grad_checkpointing: bool = False

    # {
    #   "責務": "設定値が学習に使えるかを検査する",
    #   "処理": "バッチサイズ・累積数・精度の範囲を確認し、bf16 は対応環境かを確認する",
    #   "引数": {
    #     "bf16_supported": "実行環境が bf16 に対応しているか"
    #   },
    #   "戻り値": "None（正常時は何もしない）",
    #   "副作用": "なし",
    #   "エラー": {
    #     "ValueError": "batch_size < 1、grad_accum_steps < 1、未知の precision、または bf16 非対応環境での bf16 指定"
    #   },
    #   "補足": "検査順は batch_size、grad_accum_steps、precision、bf16 対応の順"
    # }
    def validate(self, bf16_supported: bool) -> None:
        # バッチサイズが 1 未満なら不正として拒否する
        if self.batch_size < 1:
            raise ValueError(f"batch_size は 1 以上が必要です: {self.batch_size}")
        # 勾配累積のステップ数が 1 未満なら不正として拒否する
        if self.grad_accum_steps < 1:
            raise ValueError(
                f"grad_accum_steps は 1 以上が必要です: {self.grad_accum_steps}"
            )
        # 許可されていない精度名は拒否する
        if self.precision not in PRECISIONS:
            raise ValueError(
                f"precision は {PRECISIONS} のいずれかが必要です: {self.precision}"
            )
        # bf16 は対応していない環境では使えないので拒否する
        if self.precision == "bf16" and not bf16_supported:
            raise ValueError(
                "この環境は bf16 に対応していないため precision='bf16' は使えません"
            )
