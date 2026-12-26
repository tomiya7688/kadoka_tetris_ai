#pragma once

#include "kadoka/tetris/board_evaluator.hpp"

#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "CpuConfig": "旧 Python の standard_cpu.json に対応するCPU設定を保持する" },
  "フィールド": {
    "version": "設定の版番号（1 のみ対応）",
    "weights": "盤面評価に使う重み（core の BoardWeights と同じ項目）"
  },
  "補足": ["既定値は default_cpu_config() で得られ、BoardWeights の既定値と一致する"]
}
*/
struct CpuConfig {
    int version{1};
    BoardWeights weights{};
};

/*
{
  "責務": { "parse_cpu_config": "standard_cpu.json 形式の文字列を読み、検証してCpuConfigを返す" },
  "処理": [
    "parse_json でJSONとして読む",
    "ルートがオブジェクトであることを確認する",
    "未知のトップキーを拒否し、version と weights の存在を確認する",
    "version が整数 1 であることを確認する",
    "weights がオブジェクトで、6キーちょうどであることを確認する",
    "各重みが有限の数値（真偽値・文字列・null は不可）であることを確認する",
    "検証済みの値で CpuConfig を組み立てる"
  ],
  "引数": { "json_text": "UTF-8 の設定JSON文字列" },
  "戻り値": { "config": "検証済みのCPU設定" },
  "エラー": {
    "std::invalid_argument": "JSON不正、ルートがオブジェクトでない、未知キー・必須キーの欠落、version が1以外または非整数、weights の型・キー・重みの値が不正な場合"
  },
  "補足": ["数値は整数・小数のどちらも受け付け、倍精度の重みとして扱う"]
}
*/
CpuConfig parse_cpu_config(std::string_view json_text);

/*
{
  "責務": { "serialize_cpu_config": "CpuConfig を standard_cpu.json 形式の文字列に変換する" },
  "処理": [
    "version が 1 であり、重みが全て有限であることを確認する",
    "version・weights の順に、weights は旧版と同じ6キーの順に並べる",
    "小数は最短の往復可能な表記にし、整数に見える値は小数点を付ける（例: 3 を 3.0）"
  ],
  "引数": { "config": "書き出すCPU設定" },
  "戻り値": { "json": "既定値と同じ並びのJSON文字列（空白なし）" },
  "エラー": {
    "std::invalid_argument": "version が1以外、または重みに有限でない値がある場合"
  },
  "補足": ["default_cpu_config() を書き出すと standard_cpu.json の既定内容と同じ文字列になる"]
}
*/
std::string serialize_cpu_config(const CpuConfig& config);

/*
{
  "責務": { "default_cpu_config": "旧版 standard_cpu.json の既定設定を返す" },
  "処理": ["version を 1 にし、重みに BoardWeights の既定値を入れて返す"],
  "引数": {},
  "戻り値": { "config": "既定のCPU設定" },
  "補足": ["BoardWeights の既定値を変えると、この関数の結果も同時に変わる"]
}
*/
CpuConfig default_cpu_config();

}  // namespace kadoka::tetris::runtime
