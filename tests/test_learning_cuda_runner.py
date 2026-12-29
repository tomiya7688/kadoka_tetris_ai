import sys
import types
import unittest
from dataclasses import dataclass

# 偽の torch 一式を差し込み、実 torch を import せずに run_micro_batch を検証する。
# この環境では torch も CUDA も無いため、すべて sys.modules 上の偽物で代替する。
from tools.learning.cuda_runner import run_micro_batch


# 偽 torch が差し替える sys.modules のキー一覧。
_TORCH_MODULE_NAMES = (
    "torch",
    "torch.cuda",
    "torch.utils",
    "torch.utils.checkpoint",
)

# 元の sys.modules に無かったことを表す印。
_MISSING = object()


# {
#   "責務": "学習設定の最小限の代替。run_micro_batch が参照する項目だけを持つ",
#   "フィールド": {
#     "precision": "fp32 / bf16 / fp16 のいずれか",
#     "grad_accum_steps": "勾配累積の分割数",
#     "grad_checkpointing": "勾配チェックポイントを使うかどうか"
#   },
#   "補足": "フィールド名は run_micro_batch の config 仕様に合わせる。変わった場合はここを直す"
# }
@dataclass
class FakeConfig:
    precision: str = "fp32"
    grad_accum_steps: int = 1
    grad_checkpointing: bool = False


# {
#   "責務": "backward の呼び出しと割り算を記録する偽の loss",
#   "処理": "__truediv__ で値を割った新しい偽 loss を返し、backward で値を記録する",
#   "引数": "value: 損失の値, events: 呼び出し順を記録するリスト",
#   "戻り値": "なし（各メソッドは上記の通り）",
#   "副作用": "backward 時に events へ ('backward', 値) を追加する",
#   "補足": "run_micro_batch が loss を grad_accum_steps で割る挙動を値で確認するために使う"
# }
class FakeLoss:
    def __init__(self, value, events):
        self.value = value
        self.events = events

    def __truediv__(self, other):
        return FakeLoss(self.value / other, self.events)

    def backward(self):
        self.events.append(("backward", self.value))

    def __float__(self):
        return float(self.value)

    def detach(self):
        return self

    def item(self):
        return self.value


# {
#   "責務": "batch の入力・教師テンソルの代わりに to(device) だけを持つ偽のテンソル",
#   "処理": "to は自身を返す",
#   "引数": "なし",
#   "戻り値": "なし（to は自身を返す）",
#   "副作用": "なし"
# }
class FakeTensor:
    def to(self, device):
        return self


# {
#   "責務": "optimizer.step と zero_grad の呼び出しを記録する偽の optimizer",
#   "処理": "step と zero_grad の呼び出しを events と回数カウンタに記録する",
#   "引数": "events: 呼び出し順を記録するリスト",
#   "戻り値": "なし",
#   "副作用": "events に ('optimizer.step',) / ('zero_grad',) を追加する",
#   "フィールド": {"step_calls": "step の呼び出し回数", "zero_grad_calls": "zero_grad の呼び出し回数"}
# }
class FakeOptimizer:
    def __init__(self, events):
        self.events = events
        self.step_calls = 0
        self.zero_grad_calls = 0

    def step(self):
        self.step_calls += 1
        self.events.append(("optimizer.step",))

    def zero_grad(self):
        self.zero_grad_calls += 1
        self.events.append(("zero_grad",))


# {
#   "責務": "torch.amp.GradScaler 相当の偽 scaler",
#   "処理": "scale / step / update の呼び出しを記録する",
#   "引数": "events: 呼び出し順を記録するリスト",
#   "戻り値": "scale は偽の loss を返す。他は None",
#   "副作用": "events に ('scale',) などを追加し、step の引数を stepped_with に保持する",
#   "フィールド": {"scale_calls": "scale の回数", "stepped_with": "step に渡された optimizer", "update_calls": "update の回数"}
# }
class FakeScaler:
    def __init__(self, events):
        self.events = events
        self.scale_calls = 0
        self.stepped_with = None
        self.update_calls = 0

    def scale(self, loss):
        self.scale_calls += 1
        self.events.append(("scale",))
        return FakeLoss(loss.value, self.events)

    def step(self, optimizer):
        self.stepped_with = optimizer
        self.events.append(("scaler.step",))

    def update(self):
        self.update_calls += 1
        self.events.append(("scaler.update",))


# {
#   "責務": "モデルの forward 呼び出しを記録する偽のモデル",
#   "処理": "呼び出されると forward を記録し、偽の出力を返す",
#   "引数": "events: 呼び出し順を記録するリスト",
#   "戻り値": "偽の出力文字列 'output'",
#   "副作用": "events に ('forward',) を追加する"
# }
class FakeModel:
    def __init__(self, events):
        self.events = events

    def __call__(self, *args, **kwargs):
        self.events.append(("forward",))
        return "output"


# {
#   "責務": "torch.autocast 相当の偽の文脈マネージャ",
#   "処理": "生成時に dtype を、入出場時に enter / exit を events に記録する",
#   "引数": "device_type / dtype / enabled などは受け取るが無視する",
#   "戻り値": "なし",
#   "副作用": "events に ('autocast', dtype) などを追加する"
# }
class FakeAutocast:
    events = []

    def __init__(self, *args, **kwargs):
        dtype = kwargs.get("dtype")
        FakeAutocast.events.append(("autocast", dtype))

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        return False


class LearningCudaRunnerTests(unittest.TestCase):
    # {
    #   "責務": "各テストの前に偽の torch を sys.modules へ差し込み、元の状態を保存する",
    #   "処理": "保存後、既定では CUDA 利用可能な偽 torch を入れる（テストごとに上書き可）",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "sys.modules の torch 系キーを書き換える。tearDown で元に戻す"
    # }
    def setUp(self):
        self._saved_modules = {
            name: sys.modules.get(name, _MISSING) for name in _TORCH_MODULE_NAMES
        }
        self.events = []
        FakeAutocast.events = self.events
        self._install_fake_torch(cuda_available=True)

    # {
    #   "責務": "各テストの後に sys.modules を元の状態へ戻す",
    #   "処理": "保存しておいた値を復元し、元々無かったキーは削除する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "sys.modules の torch 系キーを復元する"
    # }
    def tearDown(self):
        for name, original in self._saved_modules.items():
            if original is _MISSING:
                sys.modules.pop(name, None)
            else:
                sys.modules[name] = original

    # {
    #   "責務": "偽の torch / torch.cuda / torch.utils.checkpoint / torch.autocast を組み立てて差し込む",
    #   "処理": "cuda.is_available の戻り値を指定値にし、checkpoint は fn を直接呼ぶ偽を使う",
    #   "引数": "cuda_available: torch.cuda.is_available が返す値",
    #   "戻り値": "なし",
    #   "副作用": "sys.modules に偽モジュールを登録する"
    # }
    def _install_fake_torch(self, cuda_available):
        events = self.events

        def fake_checkpoint(fn, *args, **kwargs):
            events.append(("checkpoint",))
            kwargs.pop("use_reentrant", None)
            return fn(*args, **kwargs)

        torch = types.ModuleType("torch")
        torch.float32 = "float32"
        torch.bfloat16 = "bfloat16"
        torch.float16 = "float16"
        torch.autocast = FakeAutocast

        cuda = types.ModuleType("torch.cuda")
        cuda.is_available = lambda: cuda_available
        torch.cuda = cuda

        utils = types.ModuleType("torch.utils")
        checkpoint = types.ModuleType("torch.utils.checkpoint")
        checkpoint.checkpoint = fake_checkpoint
        utils.checkpoint = checkpoint
        torch.utils = utils

        sys.modules["torch"] = torch
        sys.modules["torch.cuda"] = cuda
        sys.modules["torch.utils"] = utils
        sys.modules["torch.utils.checkpoint"] = checkpoint

    # {
    #   "責務": "run_micro_batch を偽の部品で1回呼び出し、結果と記録をまとめて返す",
    #   "処理": "偽の model / optimizer / loss_fn / scaler を作り、run_micro_batch を実行する",
    #   "引数": "device / precision / grad_accum_steps / grad_checkpointing / is_update_step / scaler / loss_value は各テストが指定する",
    #   "戻り値": "(戻り値, model, optimizer, scaler, events) のタプル",
    #   "副作用": "events に呼び出し順が記録される"
    # }
    def _run(
        self,
        *,
        device="cuda",
        precision="fp32",
        grad_accum_steps=1,
        grad_checkpointing=False,
        is_update_step=True,
        scaler=None,
        loss_value=4.0,
    ):
        model = FakeModel(self.events)
        optimizer = FakeOptimizer(self.events)
        scaler = scaler if scaler is not None else FakeScaler(self.events)
        config = FakeConfig(
            precision=precision,
            grad_accum_steps=grad_accum_steps,
            grad_checkpointing=grad_checkpointing,
        )
        batch = (FakeTensor(), FakeTensor())

        def loss_fn(output, batch_arg):
            return FakeLoss(loss_value, self.events)

        result = run_micro_batch(
            model,
            batch,
            loss_fn,
            config,
            device,
            scaler,
            is_update_step,
            optimizer,
        )
        return result, model, optimizer, scaler, self.events

    # {
    #   "責務": "cpu 指定では ValueError になることを確認する（項目1）",
    #   "処理": "device='cpu' で呼び出し、ValueError を期待する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし"
    # }
    def test_cpu_device_raises_value_error(self):
        with self.assertRaises(ValueError):
            self._run(device="cpu")

    # {
    #   "責務": "cuda 指定で CUDA が使えない時 RuntimeError になることを確認する（項目2）",
    #   "処理": "torch.cuda.is_available が False の偽 torch に差し替えて呼び出す",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "sys.modules の偽 torch を差し替える（tearDown で復元）"
    # }
    def test_cuda_device_without_cuda_raises_runtime_error(self):
        self._install_fake_torch(cuda_available=False)
        with self.assertRaises(RuntimeError):
            self._run(device="cuda")

    # {
    #   "責務": "fp32 で backward・optimizer.step・zero_grad の順に呼ばれることを確認する（項目3）",
    #   "処理": "記録された呼び出しのうち、この3つだけを取り出し、期待順と比較する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし"
    # }
    def test_fp32_calls_backward_then_step_then_zero_grad(self):
        _, _, optimizer, _, events = self._run(precision="fp32", is_update_step=True)

        ordered = [
            event[0]
            for event in events
            if event[0] in ("backward", "optimizer.step", "zero_grad")
        ]
        self.assertEqual(ordered, ["backward", "optimizer.step", "zero_grad"])
        self.assertEqual(optimizer.step_calls, 1)
        self.assertEqual(optimizer.zero_grad_calls, 1)

    # {
    #   "責務": "fp16 で scaler.scale / scaler.step / scaler.update が呼ばれることを確認する（項目4）",
    #   "処理": "fp16 で1回呼び出し、scaler の記録と step の引数を確認する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし"
    # }
    def test_fp16_uses_scaler_scale_step_and_update(self):
        _, _, optimizer, scaler, events = self._run(
            precision="fp16", is_update_step=True
        )

        self.assertEqual(scaler.scale_calls, 1)
        self.assertIs(scaler.stepped_with, optimizer)
        self.assertEqual(scaler.update_calls, 1)
        names = [event[0] for event in events]
        self.assertIn("scale", names)
        self.assertIn("scaler.step", names)
        self.assertIn("scaler.update", names)

    # {
    #   "責務": "grad_accum_steps=2 で loss が 1/2 になって backward されることを確認する（項目5）",
    #   "処理": "値4.0の偽 loss を使い、backward に渡った値が 2.0 であることを記録から確認する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし"
    # }
    def test_grad_accum_steps_divides_loss_before_backward(self):
        _, _, _, _, events = self._run(
            precision="fp32",
            grad_accum_steps=2,
            loss_value=4.0,
            is_update_step=False,
        )

        backward_values = [event[1] for event in events if event[0] == "backward"]
        self.assertEqual(backward_values, [2.0])

    # {
    #   "責務": "is_update_step=False のとき optimizer.step が呼ばれないことを確認する（項目6）",
    #   "処理": "is_update_step=False で呼び出し、step 呼び出し回数が 0 であることを確認する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし"
    # }
    def test_non_update_step_does_not_call_optimizer_step(self):
        _, _, optimizer, _, _ = self._run(precision="fp32", is_update_step=False)

        self.assertEqual(optimizer.step_calls, 0)

    # {
    #   "責務": "grad_checkpointing=True で torch.utils.checkpoint.checkpoint が使われることを確認する（項目7）",
    #   "処理": "grad_checkpointing=True で呼び出し、記録に checkpoint が含まれることを確認する",
    #   "引数": "なし",
    #   "戻り値": "なし",
    #   "副作用": "なし"
    # }
    def test_grad_checkpointing_uses_torch_checkpoint(self):
        _, _, _, _, events = self._run(precision="fp32", grad_checkpointing=True)

        self.assertIn(("checkpoint",), events)


if __name__ == "__main__":
    unittest.main()
