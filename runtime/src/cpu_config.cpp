#include "kadoka/tetris/runtime/cpu_config.hpp"

#include "kadoka/tetris/runtime/json_min.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace kadoka::tetris::runtime {

namespace {

// 対応する版番号（旧版 standard_cpu.json の version と同じ）
constexpr int kSupportedVersion = 1;

// 最上位で許可されるキー
constexpr std::array<std::string_view, 2> kTopKeys{"version", "weights"};

// weights の6キー（旧版と同じ並び順）
constexpr std::array<std::string_view, 6> kWeightKeys{"cleared_lines", "aggregate_height",   "max_height",
                                                      "holes",         "covered_hole_cells", "bumpiness"};

// 数値の表記に使う一時バッファの大きさ（倍精度の最短表記に十分な長さ）
constexpr std::size_t kNumberBufferSize = 64;

/*
{
  "責務": { "require_object": "値がオブジェクトであることを確認し、メンバー列を返す" },
  "処理": ["種類がオブジェクトか確認する", "保持するメンバー列への参照を返す"],
  "引数": {
    "value": "確認する値",
    "name": "エラーメッセージに使う項目名"
  },
  "戻り値": { "object": "メンバー列への参照（value の寿命に従う）" },
  "エラー": { "std::invalid_argument": "value がオブジェクトでない場合" }
}
*/
const JsonObject& require_object(const JsonValue& value, std::string_view name) {
    if (value.type() != JsonType::Object) {
        throw std::invalid_argument(std::string(name) + ": オブジェクトである必要があります");
    }
    return value.as_object();
}

/*
{
  "責務": { "find_required": "オブジェクトから必須キーの値を探す" },
  "処理": ["キーが一致するメンバーを先頭から探す", "見つかれば値への参照を返し、無ければ拒否する"],
  "引数": {
    "object": "検索対象のメンバー列",
    "key": "必須のキー名"
  },
  "戻り値": { "value": "見つかったメンバー値への参照（object の寿命に従う）" },
  "エラー": { "std::invalid_argument": "キーが存在しない場合" }
}
*/
const JsonValue& find_required(const JsonObject& object, std::string_view key) {
    // メンバーは出現順に並んでいるので、先頭から線形に探す
    for (std::size_t i = 0; i < object.keys.size(); ++i) {
        if (object.keys[i] == key) {
            return object.values[i];
        }
    }
    throw std::invalid_argument(std::string(key) + ": 必須のキーがありません");
}

/*
{
  "責務": { "read_weight": "重みの値を有限の倍精度数として取り出す" },
  "処理": [
    "整数または小数であることを確認する（真偽値・文字列・null は拒否する）",
    "整数なら倍精度へ変換する",
    "有限値であることを確認する"
  ],
  "引数": {
    "value": "重みのJSON値",
    "key": "エラーメッセージに使う重みのキー名"
  },
  "戻り値": { "weight": "有限の倍精度の重み" },
  "エラー": { "std::invalid_argument": "数値でない、または有限でない場合" }
}
*/
double read_weight(const JsonValue& value, std::string_view key) {
    // 真偽値は JsonType::Bool になるため、ここで数値の種類だけを受け付ける
    double weight = 0.0;
    if (value.type() == JsonType::Integer) {
        weight = static_cast<double>(value.as_integer());
    } else if (value.type() == JsonType::Real) {
        weight = value.as_real();
    } else {
        throw std::invalid_argument(std::string(key) + ": 重みは数値である必要があります");
    }
    if (!std::isfinite(weight)) {
        throw std::invalid_argument(std::string(key) + ": 重みは有限の数値である必要があります");
    }
    return weight;
}

/*
{
  "責務": { "format_real": "倍精度の重みをJSONの数値表記に変換する" },
  "処理": [
    "最短の往復可能な表記に変換する",
    "小数点も指数も無い場合は .0 を付ける"
  ],
  "引数": { "value": "変換する有限の倍精度数" },
  "戻り値": { "text": "JSONの数値として読める文字列" },
  "エラー": { "std::invalid_argument": "変換バッファに収まらない場合（通常は起きない）" },
  "補足": ["有限でない値は呼び出し側で事前に拒否しておく"]
}
*/
std::string format_real(double value) {
    std::array<char, kNumberBufferSize> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (result.ec != std::errc{}) {
        throw std::invalid_argument("重みの数値変換に失敗しました");
    }
    std::string text(buffer.data(), result.ptr);
    // 整数に見える値（例: 3）は小数点を付け、旧版の表記（3.0）に揃える
    if (text.find_first_of(".eE") == std::string::npos) {
        text += ".0";
    }
    return text;
}

} // namespace

/*
{
  "責務": { "parse_cpu_config": "standard_cpu.json 形式の文字列を読み、検証してCpuConfigを返す" },
  "処理": [
    "parse_json でJSONとして読む",
    "ルートがオブジェクトであることを確認する",
    "未知のトップキーを拒否し、version と weights の存在を確認する",
    "version が整数 1 であることを確認する",
    "weights がオブジェクトで、6キーちょうどであることを確認する",
    "各重みが有限の数値であることを確認する",
    "検証済みの値で CpuConfig を組み立てる"
  ],
  "引数": { "json_text": "UTF-8 の設定JSON文字列" },
  "戻り値": { "config": "検証済みのCPU設定" },
  "エラー": {
    "std::invalid_argument": "JSON不正、ルートがオブジェクトでない、未知キー・必須キーの欠落、version が1以外または非整数、weights の型・キー・重みの値が不正な場合"
  }
}
*/
CpuConfig parse_cpu_config(std::string_view json_text) {
    const JsonValue root = parse_json(json_text);
    const JsonObject& root_object = require_object(root, "cpu_config");

    // 未知のトップキーは拒否する
    for (const std::string& key : root_object.keys) {
        bool known = false;
        for (const std::string_view allowed : kTopKeys) {
            if (key == allowed) {
                known = true;
            }
        }
        if (!known) {
            throw std::invalid_argument("cpu_config: 未知のキーです: " + key);
        }
    }

    // version は整数 1 のみ受け付ける（真偽値・小数は型で拒否される）
    const JsonValue& version_value = find_required(root_object, "version");
    if (version_value.type() != JsonType::Integer || version_value.as_integer() != kSupportedVersion) {
        throw std::invalid_argument("version: 整数の 1 である必要があります");
    }

    const JsonObject& weights_object = require_object(find_required(root_object, "weights"), "weights");

    // キーはちょうど6つで、未知のキーと欠落を拒否する
    if (weights_object.keys.size() != kWeightKeys.size()) {
        throw std::invalid_argument("weights: キーは6つちょうどである必要があります");
    }
    for (const std::string& key : weights_object.keys) {
        bool known = false;
        for (const std::string_view allowed : kWeightKeys) {
            if (key == allowed) {
                known = true;
            }
        }
        if (!known) {
            throw std::invalid_argument("weights: 未知のキーです: " + key);
        }
    }

    // 各重みを読み、検証済みの値だけを設定へ入れる
    BoardWeights weights{};
    weights.cleared_lines = read_weight(find_required(weights_object, "cleared_lines"), "cleared_lines");
    weights.aggregate_height = read_weight(find_required(weights_object, "aggregate_height"), "aggregate_height");
    weights.max_height = read_weight(find_required(weights_object, "max_height"), "max_height");
    weights.holes = read_weight(find_required(weights_object, "holes"), "holes");
    weights.covered_hole_cells = read_weight(find_required(weights_object, "covered_hole_cells"), "covered_hole_cells");
    weights.bumpiness = read_weight(find_required(weights_object, "bumpiness"), "bumpiness");

    CpuConfig config{};
    config.version = kSupportedVersion;
    config.weights = weights;
    return config;
}

/*
{
  "責務": { "serialize_cpu_config": "CpuConfig を standard_cpu.json 形式の文字列に変換する" },
  "処理": [
    "version が 1 であることを確認する",
    "重みが全て有限であることを確認する",
    "version・weights の順に、weights は旧版と同じ6キーの順に並べる",
    "小数は最短の往復可能な表記にし、整数に見える値は小数点を付ける"
  ],
  "引数": { "config": "書き出すCPU設定" },
  "戻り値": { "json": "既定値と同じ並びのJSON文字列（空白なし）" },
  "エラー": {
    "std::invalid_argument": "version が1以外、または重みに有限でない値がある場合"
  }
}
*/
std::string serialize_cpu_config(const CpuConfig& config) {
    if (config.version != kSupportedVersion) {
        throw std::invalid_argument("version: 1 のみ書き出せます");
    }

    // 旧版と同じ並び順で重みを並べる
    const std::array<std::pair<std::string_view, double>, 6> entries{{
        {"cleared_lines", config.weights.cleared_lines},
        {"aggregate_height", config.weights.aggregate_height},
        {"max_height", config.weights.max_height},
        {"holes", config.weights.holes},
        {"covered_hole_cells", config.weights.covered_hole_cells},
        {"bumpiness", config.weights.bumpiness},
    }};

    std::string json = "{\"version\":" + std::to_string(config.version) + ",\"weights\":{";
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& [key, value] = entries[i];
        if (!std::isfinite(value)) {
            throw std::invalid_argument(std::string(key) + ": 重みは有限の数値である必要があります");
        }
        if (i > 0) {
            json += ",";
        }
        json += "\"";
        json += key;
        json += "\":";
        json += format_real(value);
    }
    json += "}}";
    return json;
}

/*
{
  "責務": { "default_cpu_config": "旧版 standard_cpu.json の既定設定を返す" },
  "処理": ["version を 1 にし、重みに BoardWeights の既定値を入れて返す"],
  "引数": {},
  "戻り値": { "config": "既定のCPU設定" }
}
*/
CpuConfig default_cpu_config() {
    CpuConfig config{};
    config.version = kSupportedVersion;
    config.weights = BoardWeights{};
    return config;
}

} // namespace kadoka::tetris::runtime
