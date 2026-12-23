#include "kadoka/tetris/runtime/benchmark_report.hpp"

#include <charconv>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string_view>

namespace kadoka::tetris::runtime {

namespace {

/*
{
  "責務": { "append_escaped": "文字列を JSON の文字列リテラルとして out に追加する" },
  "処理": [
    "前後を二重引用符で囲む",
    "二重引用符とバックスラッシュを \\\" と \\\\ にする",
    "制御文字は \\b \\f \\n \\r \\t の短い形、それ以外は \\u00XX の形にする"
  ],
  "引数": {
    "out": "追加先の文字列",
    "text": "エスケープする元の文字列"
  },
  "戻り値": {},
  "副作用": { "out": "末尾に文字列リテラルを追記する" }
}
*/
void append_escaped(std::string& out, std::string_view text) {
    // 16進の1桁を表す文字表
    constexpr char kHex[] = "0123456789abcdef";
    out.push_back('"');
    for (const char c : text) {
        const auto uc = static_cast<unsigned char>(c);
        switch (c) {
        case '"':
            out += "\\\"";
            break;
        case '\\':
            out += "\\\\";
            break;
        case '\b':
            out += "\\b";
            break;
        case '\f':
            out += "\\f";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            // 残りの制御文字（U+0000〜U+001F）は \u00XX の形にする
            if (uc < 0x20U) {
                out += "\\u00";
                out.push_back(kHex[(uc >> 4U) & 0xFU]);
                out.push_back(kHex[uc & 0xFU]);
            } else {
                out.push_back(c);
            }
            break;
        }
    }
    out.push_back('"');
}

/*
{
  "責務": { "append_real": "有限の小数を JSON の数値として out に追加する" },
  "処理": [
    "NaN または無限大なら例外にする",
    "最短の往復表現で書く",
    "整数に見える結果（. e E を含まない）には .0 を付ける"
  ],
  "引数": {
    "out": "追加先の文字列",
    "value": "書き出す小数"
  },
  "戻り値": {},
  "副作用": { "out": "末尾に数値を追記する" },
  "エラー": { "std::invalid_argument": "value が NaN または無限大の場合" }
}
*/
void append_real(std::string& out, double value) {
    if (!std::isfinite(value)) {
        throw std::invalid_argument("benchmark_report: 小数は有限値だけ受け付けます");
    }
    // 最短の往復表現に必要な桁数は 32 文字あれば足りる
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    const std::string_view text(buffer, static_cast<std::size_t>(result.ptr - buffer));
    out.append(text.data(), text.size());
    if (text.find_first_of(".eE") == std::string_view::npos) {
        out += ".0";
    }
}

/*
{
  "責務": { "append_key": "オブジェクトのキーと区切りを out に追加する" },
  "処理": [
    "2つ目以降のメンバーの前にカンマを入れる",
    "キーを文字列リテラルとして書き、コロンを続ける"
  ],
  "引数": {
    "out": "追加先の文字列",
    "key": "メンバー名",
    "first": "先頭のメンバーなら真（真の時はカンマを入れず、偽にする）"
  },
  "戻り値": {},
  "副作用": { "out": "キーとコロンを追記し、first を偽にする" }
}
*/
void append_key(std::string& out, std::string_view key, bool& first) {
    if (!first) {
        out.push_back(',');
    }
    first = false;
    append_escaped(out, key);
    out.push_back(':');
}

/*
{
  "責務": { "append_weights": "評価重み6項目をオブジェクトとして out に追加する" },
  "処理": ["設計書の順（cleared_lines から bumpiness まで）に書く"],
  "引数": {
    "out": "追加先の文字列",
    "w": "評価重み"
  },
  "戻り値": {},
  "副作用": { "out": "オブジェクトを追記する" },
  "エラー": { "std::invalid_argument": "いずれかの小数が有限でない場合" }
}
*/
void append_weights(std::string& out, const WeightsReport& w) {
    bool first = true;
    out.push_back('{');
    append_key(out, "cleared_lines", first);
    append_real(out, w.cleared_lines);
    append_key(out, "aggregate_height", first);
    append_real(out, w.aggregate_height);
    append_key(out, "max_height", first);
    append_real(out, w.max_height);
    append_key(out, "holes", first);
    append_real(out, w.holes);
    append_key(out, "covered_hole_cells", first);
    append_real(out, w.covered_hole_cells);
    append_key(out, "bumpiness", first);
    append_real(out, w.bumpiness);
    out.push_back('}');
}

/*
{
  "責務": { "append_profile": "探索プロファイルをオブジェクトとして out に追加する" },
  "処理": ["設計書の順（implementation_id、name、search_depth、action_interval_ticks、lookahead_discount）に書く"],
  "引数": {
    "out": "追加先の文字列",
    "p": "探索プロファイル"
  },
  "戻り値": {},
  "副作用": { "out": "オブジェクトを追記する" },
  "エラー": { "std::invalid_argument": "lookahead_discount が有限でない場合" }
}
*/
void append_profile(std::string& out, const ProfileReport& p) {
    bool first = true;
    out.push_back('{');
    append_key(out, "implementation_id", first);
    append_escaped(out, p.implementation_id);
    append_key(out, "name", first);
    append_escaped(out, p.name);
    append_key(out, "search_depth", first);
    out += std::to_string(p.search_depth);
    append_key(out, "action_interval_ticks", first);
    out += std::to_string(p.action_interval_ticks);
    append_key(out, "lookahead_discount", first);
    append_real(out, p.lookahead_discount);
    out.push_back('}');
}

/*
{
  "責務": { "append_evaluator": "評価器をオブジェクトとして out に追加する" },
  "処理": ["evaluator_id を書いた後に weights を書く"],
  "引数": {
    "out": "追加先の文字列",
    "e": "評価器"
  },
  "戻り値": {},
  "副作用": { "out": "オブジェクトを追記する" },
  "エラー": { "std::invalid_argument": "重みに有限でない小数がある場合" }
}
*/
void append_evaluator(std::string& out, const EvaluatorReport& e) {
    bool first = true;
    out.push_back('{');
    append_key(out, "evaluator_id", first);
    append_escaped(out, e.evaluator_id);
    append_key(out, "weights", first);
    append_weights(out, e.weights);
    out.push_back('}');
}

/*
{
  "責務": { "append_summary": "集計値をオブジェクトとして out に追加する" },
  "処理": ["設計書の順（total_placements から average_peak_bumpiness まで）に書く"],
  "引数": {
    "out": "追加先の文字列",
    "s": "集計値"
  },
  "戻り値": {},
  "副作用": { "out": "オブジェクトを追記する" },
  "エラー": { "std::invalid_argument": "いずれかの小数が有限でない場合" }
}
*/
void append_summary(std::string& out, const SummaryReport& s) {
    bool first = true;
    out.push_back('{');
    append_key(out, "total_placements", first);
    out += std::to_string(s.total_placements);
    append_key(out, "total_lines", first);
    out += std::to_string(s.total_lines);
    append_key(out, "total_attack_generated", first);
    out += std::to_string(s.total_attack_generated);
    append_key(out, "total_t_spins", first);
    out += std::to_string(s.total_t_spins);
    append_key(out, "total_perfect_clears", first);
    out += std::to_string(s.total_perfect_clears);
    append_key(out, "total_back_to_back_clears", first);
    out += std::to_string(s.total_back_to_back_clears);
    append_key(out, "max_combo", first);
    out += std::to_string(s.max_combo);
    append_key(out, "game_overs", first);
    out += std::to_string(s.game_overs);
    append_key(out, "average_placements", first);
    append_real(out, s.average_placements);
    append_key(out, "average_lines", first);
    append_real(out, s.average_lines);
    append_key(out, "lines_per_placement", first);
    append_real(out, s.lines_per_placement);
    append_key(out, "attack_per_placement", first);
    append_real(out, s.attack_per_placement);
    append_key(out, "attack_per_line", first);
    append_real(out, s.attack_per_line);
    append_key(out, "average_ticks_per_placement", first);
    append_real(out, s.average_ticks_per_placement);
    append_key(out, "decision_ms_per_placement", first);
    append_real(out, s.decision_ms_per_placement);
    append_key(out, "average_peak_stack_height", first);
    append_real(out, s.average_peak_stack_height);
    append_key(out, "average_peak_holes", first);
    append_real(out, s.average_peak_holes);
    append_key(out, "average_peak_bumpiness", first);
    append_real(out, s.average_peak_bumpiness);
    out.push_back('}');
}

/*
{
  "責務": { "append_game": "1ゲーム分の結果をオブジェクトとして out に追加する" },
  "処理": ["設計書の順（level から ticks_per_placement まで）に書く"],
  "引数": {
    "out": "追加先の文字列",
    "g": "1ゲーム分の結果"
  },
  "戻り値": {},
  "副作用": { "out": "オブジェクトを追記する" },
  "エラー": { "std::invalid_argument": "いずれかの小数が有限でない場合" }
}
*/
void append_game(std::string& out, const GameReport& g) {
    // 真偽値を JSON の literal に変換する補助の表
    const auto bool_text = [](bool value) -> std::string_view { return value ? "true" : "false"; };
    bool first = true;
    out.push_back('{');
    append_key(out, "level", first);
    append_escaped(out, g.level);
    append_key(out, "seed", first);
    out += std::to_string(g.seed);
    append_key(out, "placements", first);
    out += std::to_string(g.placements);
    append_key(out, "lines", first);
    out += std::to_string(g.lines);
    append_key(out, "lines_per_placement", first);
    append_real(out, g.lines_per_placement);
    append_key(out, "attack_generated", first);
    out += std::to_string(g.attack_generated);
    append_key(out, "attack_per_placement", first);
    append_real(out, g.attack_per_placement);
    append_key(out, "attack_per_line", first);
    append_real(out, g.attack_per_line);
    append_key(out, "t_spins", first);
    out += std::to_string(g.t_spins);
    append_key(out, "perfect_clears", first);
    out += std::to_string(g.perfect_clears);
    append_key(out, "back_to_back_clears", first);
    out += std::to_string(g.back_to_back_clears);
    append_key(out, "max_combo", first);
    out += std::to_string(g.max_combo);
    append_key(out, "ticks", first);
    out += std::to_string(g.ticks);
    append_key(out, "game_over", first);
    out += bool_text(g.game_over);
    append_key(out, "reached_piece_limit", first);
    out += bool_text(g.reached_piece_limit);
    append_key(out, "tick_limit_reached", first);
    out += bool_text(g.tick_limit_reached);
    append_key(out, "final_stack_height", first);
    out += std::to_string(g.final_stack_height);
    append_key(out, "final_holes", first);
    out += std::to_string(g.final_holes);
    append_key(out, "final_bumpiness", first);
    out += std::to_string(g.final_bumpiness);
    append_key(out, "peak_stack_height", first);
    out += std::to_string(g.peak_stack_height);
    append_key(out, "peak_holes", first);
    out += std::to_string(g.peak_holes);
    append_key(out, "peak_bumpiness", first);
    out += std::to_string(g.peak_bumpiness);
    append_key(out, "average_stack_height", first);
    append_real(out, g.average_stack_height);
    append_key(out, "average_holes", first);
    append_real(out, g.average_holes);
    append_key(out, "average_bumpiness", first);
    append_real(out, g.average_bumpiness);
    append_key(out, "decision_calls", first);
    out += std::to_string(g.decision_calls);
    append_key(out, "decision_seconds", first);
    append_real(out, g.decision_seconds);
    append_key(out, "decision_ms_per_placement", first);
    append_real(out, g.decision_ms_per_placement);
    append_key(out, "ticks_per_placement", first);
    append_real(out, g.ticks_per_placement);
    out.push_back('}');
}

} // namespace

// 単独ベンチマークの結果を、設計書のキー順に並べた決定的な JSON 文字列にする（純関数）
std::string benchmark_report_to_json(const BenchmarkSingleReport& r) {
    // 出力全体を組み立てる文字列。キーは設計書の順に追加する
    std::string out;
    bool first = true;
    out.push_back('{');
    append_key(out, "benchmark_schema_version", first);
    out += std::to_string(r.benchmark_schema_version);
    append_key(out, "mode", first);
    append_escaped(out, r.mode);
    append_key(out, "level", first);
    append_escaped(out, r.level);
    append_key(out, "game_count", first);
    out += std::to_string(r.game_count);
    append_key(out, "max_pieces", first);
    out += std::to_string(r.max_pieces);
    append_key(out, "profile", first);
    append_profile(out, r.profile);
    append_key(out, "evaluator", first);
    append_evaluator(out, r.evaluator);
    append_key(out, "summary", first);
    append_summary(out, r.summary);
    append_key(out, "games", first);
    out.push_back('[');
    // 配列の要素の間にカンマを入れるための判定
    for (std::size_t i = 0; i < r.games.size(); ++i) {
        if (i > 0) {
            out.push_back(',');
        }
        append_game(out, r.games[i]);
    }
    out.push_back(']');
    out.push_back('}');
    return out;
}

} // namespace kadoka::tetris::runtime
