#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "WeightsReport": "評価重み6項目の値を保持する（evaluator.weights の形式）" },
  "フィールド": {
    "cleared_lines": "消去行数の重み",
    "aggregate_height": "合計高さの重み",
    "max_height": "最大高さの重み",
    "holes": "穴の重み",
    "covered_hole_cells": "覆われた穴セルの重み",
    "bumpiness": "凹凸の重み"
  },
  "補足": ["キー順は cleared_lines、aggregate_height、max_height、holes、covered_hole_cells、bumpiness", "値は有限の小数であること"]
}
*/
struct WeightsReport {
    double cleared_lines = 0.0;
    double aggregate_height = 0.0;
    double max_height = 0.0;
    double holes = 0.0;
    double covered_hole_cells = 0.0;
    double bumpiness = 0.0;
};

/*
{
  "責務": { "ProfileReport": "CPU の探索プロファイルを保持する（profile の形式）" },
  "フィールド": {
    "implementation_id": "実装ID（例: standard-visible-v5）",
    "name": "難易度名（easy・normal・hard）",
    "search_depth": "探索深さ",
    "action_interval_ticks": "行動間隔（tick 数）",
    "lookahead_discount": "先読み割引（有限の小数）"
  }
}
*/
struct ProfileReport {
    std::string implementation_id;
    std::string name;
    int search_depth = 0;
    int action_interval_ticks = 0;
    double lookahead_discount = 0.0;
};

/*
{
  "責務": { "EvaluatorReport": "評価器の識別子と重みを保持する（evaluator の形式）" },
  "フィールド": {
    "evaluator_id": "評価器ID（例: visible-board-v1）",
    "weights": "評価重み（WeightsReport）"
  }
}
*/
struct EvaluatorReport {
    std::string evaluator_id;
    WeightsReport weights;
};

/*
{
  "責務": { "SummaryReport": "単独ベンチマークの集計値を保持する（summary の形式）" },
  "フィールド": {
    "total_placements": "総配置数",
    "total_lines": "総消去行数",
    "total_attack_generated": "総攻撃量",
    "total_t_spins": "総 T-Spin 数",
    "total_perfect_clears": "総パーフェクトクリア数",
    "total_back_to_back_clears": "総 B2B 消去数",
    "max_combo": "最大コンボ数",
    "game_overs": "ゲームオーバー数",
    "average_placements": "1ゲームあたりの平均配置数",
    "average_lines": "1ゲームあたりの平均消去行数",
    "lines_per_placement": "配置あたりの消去行数",
    "attack_per_placement": "配置あたりの攻撃量",
    "attack_per_line": "消去行あたりの攻撃量",
    "average_ticks_per_placement": "配置あたりの平均 tick 数",
    "decision_ms_per_placement": "配置あたりの判断時間（ミリ秒）",
    "average_peak_stack_height": "ピーク時の平均スタック高さ",
    "average_peak_holes": "ピーク時の平均穴数",
    "average_peak_bumpiness": "ピーク時の平均凹凸"
  }
}
*/
struct SummaryReport {
    std::int64_t total_placements = 0;
    std::int64_t total_lines = 0;
    std::int64_t total_attack_generated = 0;
    std::int64_t total_t_spins = 0;
    std::int64_t total_perfect_clears = 0;
    std::int64_t total_back_to_back_clears = 0;
    std::int64_t max_combo = 0;
    std::int64_t game_overs = 0;
    double average_placements = 0.0;
    double average_lines = 0.0;
    double lines_per_placement = 0.0;
    double attack_per_placement = 0.0;
    double attack_per_line = 0.0;
    double average_ticks_per_placement = 0.0;
    double decision_ms_per_placement = 0.0;
    double average_peak_stack_height = 0.0;
    double average_peak_holes = 0.0;
    double average_peak_bumpiness = 0.0;
};

/*
{
  "責務": { "GameReport": "1ゲーム分の結果を保持する（games の各要素の形式）" },
  "フィールド": {
    "level": "難易度名",
    "seed": "ゲームの seed",
    "placements": "配置数",
    "lines": "消去行数",
    "lines_per_placement": "配置あたりの消去行数",
    "attack_generated": "攻撃量",
    "attack_per_placement": "配置あたりの攻撃量",
    "attack_per_line": "消去行あたりの攻撃量",
    "t_spins": "T-Spin 数",
    "perfect_clears": "パーフェクトクリア数",
    "back_to_back_clears": "B2B 消去数",
    "max_combo": "最大コンボ数",
    "ticks": "経過 tick 数",
    "game_over": "ゲームオーバーしたか",
    "reached_piece_limit": "配置数の上限に達したか",
    "tick_limit_reached": "tick 数の上限に達したか",
    "final_stack_height": "終了時のスタック高さ",
    "final_holes": "終了時の穴数",
    "final_bumpiness": "終了時の凹凸",
    "peak_stack_height": "ピーク時のスタック高さ",
    "peak_holes": "ピーク時の穴数",
    "peak_bumpiness": "ピーク時の凹凸",
    "average_stack_height": "平均スタック高さ",
    "average_holes": "平均穴数",
    "average_bumpiness": "平均凹凸",
    "decision_calls": "判断の呼び出し回数",
    "decision_seconds": "判断時間（秒）",
    "decision_ms_per_placement": "配置あたりの判断時間（ミリ秒）",
    "ticks_per_placement": "配置あたりの tick 数"
  },
  "補足": ["数値の型は設計書の名前から定めた（個数は整数、割合・平均・時間は小数）"]
}
*/
struct GameReport {
    std::string level;
    std::int64_t seed = 0;
    std::int64_t placements = 0;
    std::int64_t lines = 0;
    double lines_per_placement = 0.0;
    std::int64_t attack_generated = 0;
    double attack_per_placement = 0.0;
    double attack_per_line = 0.0;
    std::int64_t t_spins = 0;
    std::int64_t perfect_clears = 0;
    std::int64_t back_to_back_clears = 0;
    std::int64_t max_combo = 0;
    std::int64_t ticks = 0;
    bool game_over = false;
    bool reached_piece_limit = false;
    bool tick_limit_reached = false;
    std::int64_t final_stack_height = 0;
    std::int64_t final_holes = 0;
    std::int64_t final_bumpiness = 0;
    std::int64_t peak_stack_height = 0;
    std::int64_t peak_holes = 0;
    std::int64_t peak_bumpiness = 0;
    double average_stack_height = 0.0;
    double average_holes = 0.0;
    double average_bumpiness = 0.0;
    std::int64_t decision_calls = 0;
    double decision_seconds = 0.0;
    double decision_ms_per_placement = 0.0;
    double ticks_per_placement = 0.0;
};

/*
{
  "責務": { "BenchmarkSingleReport": "単独ベンチマーク（mode は single-level）の結果を保持する" },
  "フィールド": {
    "benchmark_schema_version": "スキーマ版（現行は 3）",
    "mode": "実行モード（single-level）",
    "level": "難易度名",
    "game_count": "ゲーム数",
    "max_pieces": "1ゲームの配置数上限",
    "profile": "探索プロファイル（ProfileReport）",
    "evaluator": "評価器（EvaluatorReport）",
    "summary": "集計値（SummaryReport）",
    "games": "各ゲームの結果（GameReport の配列、出現順）"
  },
  "補足": ["キーの出力順は本構造体のフィールド順ではなく、benchmark_report_to_json の順（設計書の順）に従う"]
}
*/
struct BenchmarkSingleReport {
    int benchmark_schema_version = 3;
    std::string mode = "single-level";
    std::string level;
    int game_count = 0;
    int max_pieces = 0;
    ProfileReport profile;
    EvaluatorReport evaluator;
    SummaryReport summary;
    std::vector<GameReport> games;
};

/*
{
  "責務": { "benchmark_report_to_json": "単独ベンチマークの結果を決定的な JSON 文字列にする" },
  "処理": [
    "設計書のキー順（benchmark_schema_version から games まで）で、オブジェクトを組み立てる",
    "文字列は JSON の規則どおりに、\" \\ と制御文字（U+0000〜U+001F）をエスケープする",
    "整数は10進、真偽値は true/false、小数は最短の往復表現で書く（整数に見える小数は .0 を付ける）",
    "空白を含まない1行の形式で返す"
  ],
  "引数": { "r": "出力する単独ベンチマークの結果" },
  "戻り値": { "json": "JSON 文字列" },
  "副作用": { "なし": "純関数であり、外部状態を変更しない" },
  "エラー": { "std::invalid_argument": "いずれかの小数が NaN または無限大の場合" },
  "補足": ["同じ入力には常に同じ文字列を返す"]
}
*/
std::string benchmark_report_to_json(const BenchmarkSingleReport& r);

} // namespace kadoka::tetris::runtime
