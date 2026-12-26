#include "kadoka/tetris/runtime/jsonl_request.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "kadoka/tetris/runtime/json_min.hpp"

namespace kadoka::tetris::runtime {

namespace {

// 要求 JSON に許される唯一のフィールド名（旧版と同じ player と action）
constexpr std::string_view kPlayerField = "player";
constexpr std::string_view kActionField = "action";

// 空白とみなす文字（旧版の str.strip() と同じ区切り文字）
bool is_blank_char(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

// 文字列がすべて空白（または空）かを判定する
// 引数 text: 判定する文字列
// 戻り値: 空白のみなら true
bool is_blank(std::string_view text) {
    return std::all_of(text.begin(), text.end(), is_blank_char);
}

// 名前一覧を昇順に並べ、", " で連結する（旧版のエラー文言と同じ形式）
// 引数 names: 連結する名前の一覧（並べ替えるため値渡し）
// 戻り値: 連結後の文字列
std::string join_sorted(std::vector<std::string> names) {
    std::sort(names.begin(), names.end());
    std::string joined;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
            joined += ", ";
        }
        joined += names[i];
    }
    return joined;
}

// 対象キーがフィールド名の集合に含まれるかを判定する
// 引数 key: 判定するキー
// 戻り値: player または action のとき true
bool is_expected_field(const std::string& key) {
    return key == kPlayerField || key == kActionField;
}

// 指定名のメンバーが object に含まれるかを判定する
// 引数 object: 判定対象のオブジェクト値
// 引数 key: 探すメンバー名
// 戻り値: 含まれていれば true
bool has_member(const JsonValue& object, std::string_view key) {
    return find_member(object, key) != nullptr;
}

// JSON 文字列の中身を、引用符を除いてエスケープする
// 引数 text: エスケープする UTF-8 文字列
// 戻り値: エスケープ済みの文字列（前後の引用符は含まない）
std::string escape_json_string(std::string_view text) {
    constexpr char kHexDigits[] = "0123456789abcdef";
    std::string escaped;
    escaped.reserve(text.size());
    for (const char c : text) {
        const auto code = static_cast<unsigned char>(c);
        switch (c) {
            case '"':
                escaped += "\\\"";
                break;
            case '\\':
                escaped += "\\\\";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            case '\t':
                escaped += "\\t";
                break;
            default:
                if (code < 0x20U) {
                    // 上記以外の制御文字は \u00XX 形式で書く
                    escaped += "\\u00";
                    escaped += kHexDigits[(code >> 4U) & 0x0FU];
                    escaped += kHexDigits[code & 0x0FU];
                } else {
                    // 通常の文字（UTF-8 のバイト列を含む）はそのまま写す
                    escaped += c;
                }
                break;
        }
    }
    return escaped;
}

}  // namespace

std::string_view jsonl_action_name(JsonlAction action) {
    switch (action) {
        case JsonlAction::MoveLeft:
            return "move_left";
        case JsonlAction::MoveRight:
            return "move_right";
        case JsonlAction::RotateCw:
            return "rotate_cw";
        case JsonlAction::RotateCcw:
            return "rotate_ccw";
        case JsonlAction::SoftDrop:
            return "soft_drop";
        case JsonlAction::HardDrop:
            return "hard_drop";
        case JsonlAction::Hold:
            return "hold";
    }
    // 列挙子が追加された場合の防御。通常の入力では到達しない
    return "";
}

std::optional<JsonlAction> parse_jsonl_action(std::string_view name) {
    // 7種類を順に照合する。完全一致で比べる。大文字小文字と前後の空白は区別する
    constexpr JsonlAction kAll[] = {
        JsonlAction::MoveLeft,
        JsonlAction::MoveRight,
        JsonlAction::RotateCw,
        JsonlAction::RotateCcw,
        JsonlAction::SoftDrop,
        JsonlAction::HardDrop,
        JsonlAction::Hold,
    };
    for (const JsonlAction candidate : kAll) {
        if (jsonl_action_name(candidate) == name) {
            return candidate;
        }
    }
    return std::nullopt;
}

JsonlParseResult parse_jsonl_request(std::string_view line) {
    JsonlParseResult result;

    // 空白だけの行は JSON として読む前に拒否する
    if (is_blank(line)) {
        result.error = "input action must not be empty";
        return result;
    }

    // JSON の文法違いは json_min の例外を拒否理由の文字列に写す
    JsonValue data;
    try {
        data = parse_json(line);
    } catch (const std::invalid_argument& exc) {
        result.error = std::string("invalid input action JSON: ") + exc.what();
        return result;
    }

    if (data.type() != JsonType::Object) {
        result.error = "input action must be an object";
        return result;
    }

    // 未知のフィールドを先に、欠落したフィールドを後に判定する（旧版と同じ順序）
    const JsonObject& object = data.as_object();
    std::vector<std::string> unknown_fields;
    for (const std::string& key : object.keys) {
        if (!is_expected_field(key)) {
            unknown_fields.push_back(key);
        }
    }
    if (!unknown_fields.empty()) {
        result.error = "unknown input action fields: " + join_sorted(unknown_fields);
        return result;
    }

    std::vector<std::string> missing_fields;
    if (!has_member(data, kPlayerField)) {
        missing_fields.emplace_back(kPlayerField);
    }
    if (!has_member(data, kActionField)) {
        missing_fields.emplace_back(kActionField);
    }
    if (!missing_fields.empty()) {
        result.error = "missing input action fields: " + join_sorted(missing_fields);
        return result;
    }

    // player は 0 以上 INT_MAX 以下の整数だけを受け付ける（小数・真偽値・負数は拒否）
    const JsonValue* player_value = find_member(data, kPlayerField);
    const JsonValue* action_value = find_member(data, kActionField);
    constexpr std::int64_t kMaxPlayer = std::numeric_limits<int>::max();
    if (player_value->type() != JsonType::Integer) {
        result.error = "player must be a nonnegative integer";
        return result;
    }
    const std::int64_t player = player_value->as_integer();
    if (player < 0 || player > kMaxPlayer) {
        result.error = "player must be a nonnegative integer";
        return result;
    }

    // action は文字列で、7種類のいずれかでなければならない
    if (action_value->type() != JsonType::String) {
        result.error = "unknown action";
        return result;
    }
    const std::optional<JsonlAction> action = parse_jsonl_action(action_value->as_string());
    if (!action.has_value()) {
        result.error = "unknown action";
        return result;
    }

    result.ok = true;
    result.request.player = static_cast<int>(player);
    result.request.action = *action;
    return result;
}

std::string jsonl_success_response() {
    return R"({"ok":true,"queued":true})";
}

std::string jsonl_error_response(std::string_view error) {
    return R"({"ok":false,"error":")" + escape_json_string(error) + R"("})";
}

}  // namespace kadoka::tetris::runtime
