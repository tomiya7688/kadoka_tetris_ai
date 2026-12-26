#include "kadoka/tetris/runtime/input_config.hpp"

#include "kadoka/tetris/runtime/input_bindings.hpp"

#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <string_view>

using namespace kadoka::tetris::runtime;

// 失敗件数。0 のままなら全テストが通ったことになる。
namespace {
int g_failures = 0;
}

/*
{
  "責務": { "expect": "条件を検査し、偽なら失敗として表示する（テスト用）" },
  "処理": ["条件が偽なら失敗件数を増やし、名前を標準エラーへ出す"],
  "引数": {
    "condition": "真であるべき条件",
    "name": "検査の名前"
  },
  "戻り値": [],
  "副作用": { "g_failures": "失敗時に1増やす" }
}
*/
void expect(bool condition, std::string_view name) {
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAILED: %.*s\n", static_cast<int>(name.size()), name.data());
    }
}

/*
{
  "責務": { "throws_invalid_argument": "渡された処理が std::invalid_argument を投げるかを判定する（テスト用）" },
  "処理": [
    "処理を実行する",
    "std::invalid_argumentを受けたらtrueを返す"
  ],
  "引数": { "fn": "実行する処理" },
  "戻り値": { "thrown": "std::invalid_argumentが投げられた時はtrue" }
}
*/
template <typename Fn> bool throws_invalid_argument(Fn&& fn) {
    try {
        fn();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

/*
{
  "責務": { "make_default_json": "既定設定を書き出した input.json の文字列を作る（テスト用）" },
  "処理": ["既定設定を serialize_input_config で文字列にする"],
  "引数": {},
  "戻り値": { "text": "既定と同じ内容の input.json 文字列" }
}
*/
std::string make_default_json() {
    return serialize_input_config(default_input_config());
}

/*
{
  "責務": { "check_default_round_trip": "既定の設定が書き出しと読み込みで同じに戻ることを検査する（テスト用）" },
  "処理": [
    "既定設定を書き出して読み込み、元の設定と比べる",
    "書き出した文字列を読み込んで再度書き出し、同じ文字列になることを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_default_round_trip() {
    const InputConfig original = default_input_config();
    const std::string text = serialize_input_config(original);
    const InputConfig parsed = parse_input_config(text);
    expect(parsed == original, "default round trip restores the same config");
    expect(serialize_input_config(parsed) == text, "default serialization is stable");
}

/*
{
  "責務": { "check_default_matches_bindings": "既定設定が default_key_bindings と一致することを検査する（テスト用）" },
  "処理": ["既定表の14件を順に走査し、設定の同じ位置のキー名と比べる"],
  "引数": {},
  "戻り値": []
}
*/
void check_default_matches_bindings() {
    const InputConfig config = default_input_config();
    expect(config.version == kInputConfigVersion, "default version is 1");
    // 既定表の各割当が、設定の同じ位置にあるか確認する
    for (const ActionKeyBinding& binding : default_key_bindings()) {
        const auto index = static_cast<std::size_t>(binding.action);
        expect(config.players[binding.player].key_names[index] == binding.key_name,
               "default config matches default_key_bindings");
    }
    expect(config.players[0].key_names[static_cast<std::size_t>(SemanticAction::MoveLeft)] == "left",
           "player 0 move_left is left");
    expect(config.players[1].key_names[static_cast<std::size_t>(SemanticAction::Hold)] == "e",
           "player 1 hold is e");
}

/*
{
  "責務": { "check_custom_keys_read": "カスタムのキー割当が読み込まれることを検査する（テスト用）" },
  "処理": [
    "player 0 の move_left と player 1 の hard_drop を変えた JSON を読み込む",
    "変えた値と、変えていない値を確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_custom_keys_read() {
    const std::string_view text = R"({
  "version": 1,
  "players": {
    "1": {
      "move_left": "j", "move_right": "l", "rotate_cw": "i", "rotate_ccw": "k",
      "soft_drop": "m", "hard_drop": "Enter", "hold": "h"
    },
    "0": {
      "move_left": "Left", "move_right": "right", "rotate_cw": "up", "rotate_ccw": "z",
      "soft_drop": "down", "hard_drop": "space", "hold": "c"
    }
  }
})";
    const InputConfig config = parse_input_config(text);
    const auto& p0 = config.players[0].key_names;
    const auto& p1 = config.players[1].key_names;
    expect(p0[static_cast<std::size_t>(SemanticAction::MoveLeft)] == "Left",
           "custom player 0 move_left is read");
    expect(p0[static_cast<std::size_t>(SemanticAction::MoveRight)] == "right",
           "player 0 move_right is kept");
    expect(p1[static_cast<std::size_t>(SemanticAction::HardDrop)] == "Enter",
           "custom player 1 hard_drop is read regardless of key order");
    expect(p1[static_cast<std::size_t>(SemanticAction::Hold)] == "h",
           "custom player 1 hold is read");

    // 書き出して読み直しても同じ設定になることを確認する
    expect(parse_input_config(serialize_input_config(config)) == config,
           "custom config round trip restores the same config");
}

/*
{
  "責務": { "check_escaped_key_round_trip": "引用符や円記号を含むキー名が書き出しと読み込みで保たれることを検査する（テスト用）" },
  "処理": [
    "既定設定のキー名を引用符・円記号・制御文字を含む文字列に置き換える",
    "書き出して読み直し、同じ設定になることを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_escaped_key_round_trip() {
    InputConfig config = default_input_config();
    config.players[0].key_names[0] = "a\"b\\c\nd";
    const std::string text = serialize_input_config(config);
    expect(parse_input_config(text) == config, "escaped key names survive a round trip");
}

/*
{
  "責務": { "check_rejections": "各検証違反が std::invalid_argument で拒否されることを検査する（テスト用）" },
  "処理": [
    "違反を1件ずつ含むJSONを読み込み、拒否されることを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_rejections() {
    // 旧 Python と同じ既定の JSON を基準に、違反を1つずつ入れる
    const std::string valid = make_default_json();

    expect(throws_invalid_argument([] { parse_input_config("[]"); }),
           "rejects non-object root");
    expect(throws_invalid_argument([] { parse_input_config("{"); }),
           "rejects invalid JSON");
    expect(throws_invalid_argument([&] {
               parse_input_config(R"({"version":1,"players":{},"extra":1})");
           }),
           "rejects unknown top-level field");
    expect(throws_invalid_argument([] { parse_input_config(R"({"version":1})"); }),
           "rejects missing players");
    expect(throws_invalid_argument([] { parse_input_config(R"({"players":{}})"); }),
           "rejects missing version");
    expect(throws_invalid_argument([] { parse_input_config(R"({"version":2,"players":{}})"); }),
           "rejects unsupported version");
    expect(throws_invalid_argument([] { parse_input_config(R"({"version":true,"players":{}})"); }),
           "rejects boolean version");
    expect(throws_invalid_argument([] { parse_input_config(R"({"version":1.0,"players":{}})"); }),
           "rejects real-number version");
    expect(throws_invalid_argument([] { parse_input_config(R"({"version":"1","players":{}})"); }),
           "rejects string version");

    // 既定の JSON が検証を通ることを基準として確認する
    expect(parse_input_config(valid) == default_input_config(), "default JSON is accepted");

    // players の検証違反
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":[]})");
           }),
           "rejects non-object players");
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":{"0":{"move_left":"left"}}})");
           }),
           "rejects a single player");
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":{"0":{},"2":{}}})");
           }),
           "rejects player id other than 0 and 1");
    expect(throws_invalid_argument([] {
               // player 1 を含まない既定の player 0 だけの設定
               parse_input_config(R"({"version":1,"players":{"0":{"move_left":"left","move_right":"right","rotate_cw":"up","rotate_ccw":"z","soft_drop":"down","hard_drop":"space","hold":"c"}}})");
           }),
           "rejects missing player 1");
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":{"0":[]}})");
           }),
           "rejects player value that is not an object");

    // 操作名の検証違反
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":{"0":{"move_left":"left","jump":"x"},"1":{}}})");
           }),
           "rejects unknown action name");
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":{"0":{"move_left":"left"},"1":{}}})");
           }),
           "rejects missing action names");

    // キー名の検証違反
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":{"0":{"move_left":1},"1":{}}})");
           }),
           "rejects non-string key name");
    expect(throws_invalid_argument([] {
               parse_input_config(R"({"version":1,"players":{"0":{"move_left":""},"1":{}}})");
           }),
           "rejects empty key name");
}

/*
{
  "責務": { "check_serialize_rejections": "書き出せない設定を std::invalid_argument で拒否することを検査する（テスト用）" },
  "処理": [
    "versionを2にした設定を書き出すと拒否されることを確認する",
    "キー名を空にした設定を書き出すと拒否されることを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_serialize_rejections() {
    InputConfig bad_version = default_input_config();
    bad_version.version = 2;
    expect(throws_invalid_argument([&] { serialize_input_config(bad_version); }),
           "serialize rejects unsupported version");

    InputConfig empty_key = default_input_config();
    empty_key.players[1].key_names[0].clear();
    expect(throws_invalid_argument([&] { serialize_input_config(empty_key); }),
           "serialize rejects empty key name");
}

// {
//   責務: [main: 入力設定の既定値、往復、カスタム読込、検証違反の拒否を検査する]
//   処理: [1: 既定の往復を検査する 2: 既定表との一致を検査する 3: カスタム読込を検査する 4: 検証違反を検査する]
//   引数: []
//   戻り値: [全検査が通れば0、失敗が1件でもあれば1]
// }
int main() {
    check_default_round_trip();
    check_default_matches_bindings();
    check_custom_keys_read();
    check_escaped_key_round_trip();
    check_rejections();
    check_serialize_rejections();
    if (g_failures != 0) {
        std::fprintf(stderr, "input_config tests failed: %d\n", g_failures);
        return 1;
    }
    std::puts("input_config tests passed");
    return 0;
}
