# 実機未検証: この実装は GPU 環境で実行されていない。CUDA 実機での動作確認が必要。
"""CUDA 専用の 1 マイクロバッチ実行モジュール。

torch は関数の中で遅延 import する。モジュールの import 時には torch を読まない。
"""

# 有効な precision の一覧
_VALID_PRECISIONS = ("fp32", "bf16", "fp16")


# {
#   "責務": { "run_micro_batch": "1 マイクロバッチ分の forward、loss 計算、backward を行い、必要なら optimizer 更新を行う" },
#   "処理": [
#     "device を検査し、cpu と未知の値は ValueError にする",
#     "CUDA が利用できない場合は RuntimeError にする",
#     "precision と scaler の組み合わせを検査する",
#     "入力と教師を device へ移す",
#     "precision に応じた autocast の文脈を選ぶ",
#     "grad_checkpointing が True なら checkpoint 経由で forward する",
#     "loss を grad_accum_steps で割って backward する（fp16 は scaler を使う）",
#     "is_update_step が True なら optimizer を更新し、勾配を 0 にする",
#     "割る前の loss を float で返す"
#   ],
#   "引数": {
#     "model": "学習対象のモデル。呼び出し側が用意する",
#     "batch": "(入力, 教師) の 2 要素を持つ列",
#     "loss_fn": "loss_fn(output, target) で loss を返す callable",
#     "config": "grad_checkpointing, precision, grad_accum_steps を属性として持つ設定オブジェクト",
#     "device": "実行デバイス文字列。cuda のみ有効",
#     "scaler": "fp16 時の GradScaler 相当。fp16 以外では使わない",
#     "is_update_step": "True の時だけ optimizer 更新を行う",
#     "optimizer": "更新対象の optimizer"
#   },
#   "戻り値": { "loss": "割る前の loss の float 値" },
#   "副作用": {
#     "model": "勾配を蓄積する",
#     "optimizer": "is_update_step が True の時にモデル重みを更新し、勾配を 0 にする",
#     "scaler": "fp16 の時に内部状態を更新する"
#   },
#   "エラー": {
#     "RuntimeError": "device が cuda で torch.cuda.is_available() が False の時",
#     "ValueError": "device が cpu、または未知の値の時。precision が未知の値の時。fp16 なのに scaler が None の時"
#   },
#   "補足": [
#     "この関数は CUDA 専用。CPU 学習は別経路で行う",
#     "実機未検証"
#   ]
# }
def run_micro_batch(
    model, batch, loss_fn, config, device: str, scaler, is_update_step: bool, optimizer
) -> float:
    # CPU は別経路のため、torch を読む前に拒否する
    if device == "cpu":
        raise ValueError(
            "run_micro_batch は CUDA 専用です。CPU 学習は別経路を使ってください。"
        )
    # cuda 以外の未知のデバイスも拒否する
    if device != "cuda":
        raise ValueError(f"未対応の device です: {device}")

    # ここで初めて torch を遅延 import する
    import torch
    import torch.utils.checkpoint

    # CUDA が使えない環境では処理を進めない
    if not torch.cuda.is_available():
        raise RuntimeError("CUDA が利用できないため run_micro_batch を実行できません。")

    # precision の妥当性を確認する
    precision = config.precision
    if precision not in _VALID_PRECISIONS:
        raise ValueError(f"未対応の precision です: {precision}")

    # fp16 は GradScaler が必須
    if precision == "fp16" and scaler is None:
        raise ValueError("fp16 では scaler が必要です。")

    # 入力と教師を device へ移す
    x = batch[0].to(device)
    target = batch[1].to(device)

    # precision に応じた autocast の文脈を作る
    # fp32 は autocast を使わない
    if precision == "bf16":
        autocast_ctx = torch.autocast(device_type="cuda", dtype=torch.bfloat16)
    elif precision == "fp16":
        autocast_ctx = torch.autocast(device_type="cuda", dtype=torch.float16)
    else:
        autocast_ctx = _NullContext()

    # forward と loss 計算は autocast の中で行う
    with autocast_ctx:
        # grad_checkpointing が有効なら checkpoint 経由で forward する
        if config.grad_checkpointing:
            output = torch.utils.checkpoint.checkpoint(model, x, use_reentrant=False)
        else:
            output = model(x)
        loss = loss_fn(output, target)

    # 勾配累積のため loss を分割する
    scaled_loss = loss / config.grad_accum_steps

    # backward は autocast の外で行う
    # fp16 は scaler で loss を拡大してから backward する
    if precision == "fp16":
        scaler.scale(scaled_loss).backward()
    else:
        scaled_loss.backward()

    # 更新ステップの時だけ optimizer を進める
    if is_update_step:
        if precision == "fp16":
            # scaler 経由で optimizer を進め、スケールを更新する
            scaler.step(optimizer)
            scaler.update()
        else:
            optimizer.step()
        # 次の累積に備えて勾配を 0 にする
        optimizer.zero_grad()

    # 割る前の loss の値を返す
    return float(loss.detach().item())


# {
#   "責務": { "_NullContext": "autocast を使わない時の no-op な文脈マネージャを提供する" },
#   "フィールド": {},
#   "処理": ["with 文の開始時に自身を返す", "with 文の終了時に例外を抑止せず終了する"],
#   "補足": [
#     "torch を import せずに使えるよう標準ライブラリだけで定義する",
#     "fp32 の時に autocast の代わりに使う"
#   ]
# }
class _NullContext:
    # {
    #   "責務": { "__enter__": "with 文の開始時に自身を返す" },
    #   "処理": ["自身を返す"],
    #   "引数": {},
    #   "戻り値": { "self": "自身" }
    # }
    def __enter__(self):
        return self

    # {
    #   "責務": { "__exit__": "with 文の終了時に例外を抑止せず終了する" },
    #   "処理": ["何もせず None を返す"],
    #   "引数": { "exc_type": "例外の型。未使用", "exc": "例外の値。未使用", "tb": "トレースバック。未使用" },
    #   "戻り値": { "result": "None" }
    # }
    def __exit__(self, exc_type, exc, tb):
        return None
