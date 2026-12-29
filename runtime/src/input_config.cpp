#include "kadoka/tetris/runtime/input_config.hpp"

#include "kadoka/tetris/runtime/json_min.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

namespace {

// 16進数の表記に使う文字。制御文字の \u00XX エスケープに使う。
constexpr std::string_view kHexDigits = "0123456789abcdef";

/*
{
  "責務": { "action_index": "意味操作を PlayerKeyConfig::key_names の添字へ変換する" },
  "処理": ["SemanticActionの基底値をそのまま添字として返す"],
  "引数": { "action": "変換する意味操作" },
  "戻り値": { "index": "0 以上 kSemanticActionCount 未満の添字" }
}
*/
std::size_t action_index(SemanticAction action) {
    return static_cast<std::size_t>(action);
}

/*
{
  "責務": { "find_action": "JSON上の操作名に一致する意味操作を探す" },
  "処理": [
    "7種の意味操作を順に走査する",
    "semantic_action_name の結果が name と一致する操作を返す"
  ],
  "引数": { "name": "JSON上のメンバー名（大文字小文字は区別する）" },
  "戻り値": { "action": "一致した意味操作。一致が無ければ空" }
}
*/
std::optional<SemanticAction> find_action(std::string_view name) {
    // 添字0から6までを順に、操作名と比べる
    for (std::size_t i = 0; i < kSemanticActionCount; ++i) {
        const auto action = static_cast<SemanticAction>(i);
        if (semantic_action_name(action) == name) {
            return action;
        }
    }
    return std::nullopt;
}

/*
{
  "責務": { "parse_version": "versionの値が整数で1であることを確認する" },
  "処理": [
    "値が整数の種類か確認する",
    "値が kInputConfigVersion と一致するか確認する"
  ],
  "引数": { "value": "versionメンバーの値" },
  "戻り値": { "version": "検証済みの version（kInputConfigVersion）" },
  "エラー": { "std::invalid_argument": "整数でない（真偽値・小数を含む）、または1でない" }
}
*/
int parse_version(const JsonValue& value) {
    if (value.type() != JsonType::Integer) {
        throw std::invalid_argument("input config version must be an integer");
    }
    if (value.as_integer() != kInputConfigVersion) {
        throw std::invalid_argument("unsupported input config version");
    }
    return kInputConfigVersion;
}

/*
{
  "責務": { "parse_player_id": "playersのメンバー名を、プレイヤー番号 0 または 1 へ変換する" },
  "処理": ["\"0\" なら 0、\"1\" なら 1 を返す", "それ以外は拒否する"],
  "引数": { "key": "playersのメンバー名" },
  "戻り値": { "player": "プレイヤー番号（0 または 1）" },
  "エラー": { "std::invalid_argument": "\"0\" と \"1\" のどちらでもない" }
}
*/
std::size_t parse_player_id(std::string_view key) {
    if (key == "0") {
        return 0;
    }
    if (key == "1") {
        return 1;
    }
    throw std::invalid_argument("players must contain only \"0\" and \"1\"");
}

/*
{
  "責務": { "parse_player": "1プレイヤー分のオブジェクトを検証し、7操作のキー名へ変換する" },
  "処理": [
    "値がオブジェクトか確認する",
    "各メンバー名が7操作のいずれかで、重複しないことを確認する",
    "各値が空でない文字列であることを確認する",
    "7操作すべてが揃っていることを確認する"
  ],
  "引数": { "value": "player 0 または 1 のオブジェクト" },
  "戻り値": { "config": "検証済みのキー割当" },
  "エラー": {
    "std::invalid_argument": "オブジェクトでない、未知または欠落した操作名、重複、キー名が文字列でない・空"
  }
}
*/
PlayerKeyConfig parse_player(const JsonValue& value) {
    if (value.type() != JsonType::Object) {
        throw std::invalid_argument("bindings for each player must be an object");
    }
    const JsonObject& members = value.as_object();
    PlayerKeyConfig config;
    // 操作ごとに、JSONで指定されたかどうかを記録する
    std::array<bool, kSemanticActionCount> seen{};
    for (std::size_t i = 0; i < members.keys.size(); ++i) {
        const std::optional<SemanticAction> action = find_action(members.keys[i]);
        if (!action.has_value()) {
            throw std::invalid_argument("unknown action name in input config");
        }
        const std::size_t index = action_index(*action);
        if (seen[index]) {
            throw std::invalid_argument("duplicate action name in input config");
        }
        const JsonValue& key_value = members.values[i];
        if (key_value.type() != JsonType::String) {
            throw std::invalid_argument("key name must be a string");
        }
        if (key_value.as_string().empty()) {
            throw std::invalid_argument("key name must not be empty");
        }
        config.key_names[index] = key_value.as_string();
        seen[index] = true;
    }
    // 7操作のうち指定されていないものがあれば拒否する
    for (const bool present : seen) {
        if (!present) {
            throw std::invalid_argument("missing action name in input config");
        }
    }
    return config;
}

/*
{
  "責務": { "parse_players": "playersオブジェクトを検証し、player 0 と 1 の割当へ変換する" },
  "処理": [
    "値がオブジェクトか確認する",
    "メンバー名を player 番号へ変換し、重複しないことを確認する",
    "各プレイヤーのオブジェクトを parse_player で検証する",
    "player 0 と 1 の両方が揃っていることを確認する"
  ],
  "引数": { "value": "players メンバーの値" },
  "戻り値": { "players": "player 0 と 1 の検証済みキー割当" },
  "エラー": { "std::invalid_argument": "オブジェクトでない、キーが0と1ちょうどでない、各プレイヤーの検証違反" }
}
*/
std::array<PlayerKeyConfig, kInputPlayerCount> parse_players(const JsonValue& value) {
    if (value.type() != JsonType::Object) {
        throw std::invalid_argument("input config players must be an object");
    }
    const JsonObject& members = value.as_object();
    std::array<PlayerKeyConfig, kInputPlayerCount> players{};
    // プレイヤーごとに、設定が存在したかどうかを記録する
    std::array<bool, kInputPlayerCount> seen{};
    for (std::size_t i = 0; i < members.keys.size(); ++i) {
        const std::size_t player = parse_player_id(members.keys[i]);
        if (seen[player]) {
            throw std::invalid_argument("duplicate player id in input config");
        }
        players[player] = parse_player(members.values[i]);
        seen[player] = true;
    }
    // player 0 と 1 の両方が揃っているか確認する
    for (const bool present : seen) {
        if (!present) {
            throw std::invalid_argument("input config must define exactly players 0 and 1");
        }
    }
    return players;
}

/*
{
  "責務": { "append_json_string": "文字列をJSONの文字列リテラルとして追記する" },
  "処理": [
    "ダブルクォートと円記号を \\\" と \\\\ にエスケープする",
    "制御文字（0x20未満）を \\u00XX 形式にする",
    "それ以外の文字（UTF-8の多バイト列を含む）はそのまま追記する"
  ],
  "引数": {
    "out": "追記先の文字列",
    "text": "書き出す文字列"
  },
  "戻り値": [],
  "副作用": { "out": "文字列リテラルを末尾に追記する" }
}
*/
void append_json_string(std::string& out, std::string_view text) {
    out.push_back('"');
    // 1文字ずつ、JSONで特別な意味を持つ文字だけエスケープする
    for (const char ch : text) {
        const auto code = static_cast<unsigned char>(ch);
        if (ch == '"') {
            out += "\\\"";
        } else if (ch == '\\') {
            out += "\\\\";
        } else if (code < 0x20) {
            out += "\\u00";
            out.push_back(kHexDigits[code >> 4]);
            out.push_back(kHexDigits[code & 0x0F]);
        } else {
            out.push_back(ch);
        }
    }
    out.push_back('"');
}

/*
{
  "責務": { "validate_for_serialize": "書き出す設定が parse_input_config で受理される形かを確認する" },
  "処理": [
    "versionが kInputConfigVersion と一致するか確認する",
    "全プレイヤーの全操作のキー名が空でないか確認する"
  ],
  "引数": { "config": "確認する設定" },
  "戻り値": [],
  "エラー": { "std::invalid_argument": "versionが1でない、またはキー名が空" }
}
*/
void validate_for_serialize(const InputConfig& config) {
    if (config.version != kInputConfigVersion) {
        throw std::invalid_argument("unsupported input config version");
    }
    // 両プレイヤーの全操作を確認する
    for (const PlayerKeyConfig& player : config.players) {
        for (const std::string& key : player.key_names) {
            if (key.empty()) {
                throw std::invalid_argument("key name must not be empty");
            }
        }
    }
}

} // namespace

InputConfig default_input_config() {
    InputConfig config;
    config.version = kInputConfigVersion;
    // 既定表の各割当を、プレイヤーと操作の位置へ写す
    for (const ActionKeyBinding& binding : default_key_bindings()) {
        config.players[binding.player].key_names[action_index(binding.action)] = binding.key_name;
    }
    return config;
}

InputConfig parse_input_config(std::string_view json_text) {
    const JsonValue root = parse_json(json_text);
    if (root.type() != JsonType::Object) {
        throw std::invalid_argument("input config must be an object");
    }
    // 未知のトップキーを拒否する
    for (const std::string& key : root.as_object().keys) {
        if (key != "version" && key != "players") {
            throw std::invalid_argument("unknown input config field");
        }
    }
    const JsonValue* version_value = find_member(root, "version");
    if (version_value == nullptr) {
        throw std::invalid_argument("missing input config field: version");
    }
    const JsonValue* players_value = find_member(root, "players");
    if (players_value == nullptr) {
        throw std::invalid_argument("missing input config field: players");
    }
    InputConfig config;
    config.version = parse_version(*version_value);
    config.players = parse_players(*players_value);
    return config;
}

std::string serialize_input_config(const InputConfig& config) {
    validate_for_serialize(config);
    std::string out;
    out += "{\n  \"version\": ";
    out += std::to_string(config.version);
    out += ",\n  \"players\": {\n";
    // player 0 と 1 を順に書く
    for (std::size_t player = 0; player < kInputPlayerCount; ++player) {
        out += "    \"";
        out += std::to_string(player);
        out += "\": {\n";
        // 操作は SemanticAction の順に書く
        for (std::size_t i = 0; i < kSemanticActionCount; ++i) {
            const auto action = static_cast<SemanticAction>(i);
            out += "      ";
            append_json_string(out, semantic_action_name(action));
            out += ": ";
            append_json_string(out, config.players[player].key_names[i]);
            out += (i + 1 < kSemanticActionCount) ? ",\n" : "\n";
        }
        out += (player + 1 < kInputPlayerCount) ? "    },\n" : "    }\n";
    }
    out += "  }\n}\n";
    return out;
}

} // namespace kadoka::tetris::runtime
