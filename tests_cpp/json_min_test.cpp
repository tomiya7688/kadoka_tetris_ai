#include "kadoka/tetris/runtime/json_min.hpp"

#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

using namespace kadoka::tetris::runtime;

// {
//   責務: [main: json_min の解析結果と拒否条件を検証する]
//   処理: [1: オブジェクトと配列を検証する 2: 数値を検証する 3: 文字列のエスケープを検証する 4: 真偽値とnullを検証する 5: 不正な入力の拒否を検証する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // オブジェクトと配列の構造とメンバーの検索
    {
        const JsonValue value = parse_json(R"( { "name": "tetris", "items": [1, 2, 3], "nested": { "ok": true } } )");
        assert(value.type() == JsonType::Object);
        const JsonValue* name = find_member(value, "name");
        assert(name != nullptr && name->as_string() == "tetris");
        const JsonValue* items = find_member(value, "items");
        assert(items != nullptr && items->type() == JsonType::Array);
        assert(items->as_array().size() == 3);
        assert(items->as_array()[2].as_integer() == 3);
        const JsonValue* nested = find_member(value, "nested");
        assert(nested != nullptr && find_member(*nested, "ok") != nullptr);
        assert(find_member(value, "missing") == nullptr);
        assert(value.as_object().keys.size() == 3);
    }

    // 空のオブジェクトと空の配列
    {
        assert(parse_json("{}").as_object().keys.empty());
        assert(parse_json("[ ]").as_array().empty());
    }

    // 数値: 整数と小数（指数を含む）
    {
        assert(parse_json("0").type() == JsonType::Integer);
        assert(parse_json("-42").as_integer() == -42);
        assert(parse_json("9223372036854775807").as_integer() == INT64_MAX);
        assert(parse_json("1.5").type() == JsonType::Real);
        assert(std::fabs(parse_json("1.5").as_real() - 1.5) < 1e-12);
        assert(std::fabs(parse_json("-2.5e2").as_number() + 250.0) < 1e-9);
        assert(std::fabs(parse_json("1E-3").as_number() - 0.001) < 1e-12);
        // 64bit に収まらない整数は小数として読まれる
        assert(parse_json("9223372036854775808").type() == JsonType::Real);
    }

    // 文字列のエスケープ
    {
        assert(parse_json(R"("a\"b\\c\/d")").as_string() == "a\"b\\c/d");
        assert(parse_json(R"("line\nTab\t")").as_string() == "line\nTab\t");
        // \u0041 は 'A'、\u3042 は UTF-8 の 3 バイトになる
        assert(parse_json(R"("\u0041")").as_string() == "A");
        assert(parse_json(R"("\u3042")").as_string() == std::string("\xE3\x81\x82"));
        assert(parse_json(R"("")").as_string().empty());
    }

    // 真偽値と null
    {
        assert(parse_json("true").type() == JsonType::Bool);
        assert(parse_json("true").as_bool());
        assert(!parse_json("false").as_bool());
        assert(parse_json("null").type() == JsonType::Null);
        assert(std::string(json_type_name(parse_json("null").type())) == "null");
    }

    // 種類が合わない取り出しは拒否される
    {
        bool rejected = false;
        try {
            (void)parse_json("1").as_string();
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);
    }

    // 不正な入力は std::invalid_argument で拒否する
    const char* invalid_inputs[] = {
        "",                       // 空
        "{",                      // 閉じ忘れ
        "[1,]",                   // 末尾カンマ
        "{\"a\":1,}",             // オブジェクトの末尾カンマ
        "{\"a\" 1}",              // コロン無し
        "{\"a\":1,\"a\":2}",      // キーの重複
        "01",                     // 先頭ゼロ
        "1.",                     // 小数点の後に数字無し
        "tru",                    // リテラルの途中終了
        "\"\\x\"",                // 未知のエスケープ
        "\"\\u12G4\"",            // 不正な16進数
        "\"\\uD800\"",            // サロゲート
        "\"abc",                  // 閉じ引用符無し
        "1 2",                    // 末尾の余計な文字
        "{\"a\":1} x",            // 末尾の余計な文字
        "1e400",                  // 倍精度の範囲外
    };
    for (const char* input : invalid_inputs) {
        bool rejected = false;
        try {
            (void)parse_json(input);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);
    }

    // 深さ64は許可、65は拒否する
    {
        const std::size_t ok_depth = 64;
        const std::string ok_text = std::string(ok_depth, '[') + std::string(ok_depth, ']');
        assert(parse_json(ok_text).type() == JsonType::Array);

        const std::string deep_text = std::string(65, '[') + std::string(65, ']');
        bool rejected = false;
        try {
            (void)parse_json(deep_text);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);
    }

    return 0;
}
