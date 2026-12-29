#include "kadoka/tetris/runtime/json_min.hpp"

#include <charconv>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

namespace kadoka::tetris::runtime {

namespace {

// 配列・オブジェクトの最大ネスト深さ（トップレベルの容器を深さ1とする）
constexpr std::size_t kMaxDepth = 64;

/*
{
  "責務": { "Parser": "JSON文字列を先頭から再帰下降で読む内部パーサ" },
  "フィールド": {
    "text_": "解析対象の文字列",
    "pos_": "次に読む位置（バイト単位）"
  },
  "処理": ["空白を読み飛ばす", "値の種類を先頭文字で判定して読み分ける", "末尾の余計な文字を確認する"],
  "副作用": { "pos_": "読んだ分だけ進む" },
  "エラー": { "std::invalid_argument": "文法違い・深さ超過・重複キーなど" },
  "補足": ["外部に公開しない"]
}
*/
class Parser {
  public:
    /*
    {
      "責務": { "Parser": "解析対象を受け取って読み位置を先頭に置く" },
      "処理": ["文字列を保持し、位置を0にする"],
      "引数": { "text": "解析対象のJSON文字列" },
      "戻り値": {}
    }
    */
    explicit Parser(std::string_view text) : text_(text) {}

    /*
    {
      "責務": { "parse_document": "文書全体を1つの値として読む" },
      "処理": ["先頭の空白を飛ばして値を読む", "末尾の空白を飛ばす", "残りがあれば拒否する"],
      "引数": {},
      "戻り値": { "value": "読んだ値" },
      "エラー": { "std::invalid_argument": "文法違い、または末尾に余計な文字がある" }
    }
    */
    JsonValue parse_document() {
        skip_whitespace();
        JsonValue value = parse_value(0);
        skip_whitespace();
        if (pos_ != text_.size()) {
            throw std::invalid_argument("JSON: 値の後に余計な文字があります");
        }
        return value;
    }

  private:
    /*
    {
      "責務": { "parse_value": "現在位置の1つの値を種類に応じて読む" },
      "処理": ["先頭文字で種類を判定する", "容器なら深さを渡して読む", "リテラルと数値は専用の関数に任せる"],
      "引数": { "depth": "この値を囲む容器の深さ（トップレベルは0）" },
      "戻り値": { "value": "読んだ値" },
      "エラー": { "std::invalid_argument": "値として読めない文字、または文法違い" }
    }
    */
    JsonValue parse_value(std::size_t depth) {
        if (pos_ >= text_.size()) {
            throw std::invalid_argument("JSON: 値が途中で終わっています");
        }
        const char c = text_[pos_];
        if (c == '{') {
            return parse_object(depth + 1);
        }
        if (c == '[') {
            return parse_array(depth + 1);
        }
        if (c == '"') {
            return JsonValue::from_string(parse_string());
        }
        if (c == 't') {
            expect_literal("true");
            return JsonValue::from_bool(true);
        }
        if (c == 'f') {
            expect_literal("false");
            return JsonValue::from_bool(false);
        }
        if (c == 'n') {
            expect_literal("null");
            return JsonValue();
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            return parse_number();
        }
        throw std::invalid_argument("JSON: 値として解釈できない文字があります");
    }

    /*
    {
      "責務": { "parse_object": "オブジェクトを読む" },
      "処理": ["深さが上限を超えていないか確認する", "メンバーを『キー:値』の組として順に読む", "キーの重複を拒否する", "区切りの ',' または閉じの '}' を確認する"],
      "引数": { "depth": "このオブジェクトの深さ（トップレベルの容器は1）" },
      "戻り値": { "value": "読んだオブジェクトの値" },
      "エラー": { "std::invalid_argument": "深さ超過、文法違い、重複キー" }
    }
    */
    JsonValue parse_object(std::size_t depth) {
        check_depth(depth);
        ++pos_; // '{' を読み飛ばす
        JsonObject object;
        skip_whitespace();
        if (peek() == '}') {
            ++pos_;
            return JsonValue::from_object(std::move(object));
        }
        while (true) {
            skip_whitespace();
            if (peek() != '"') {
                throw std::invalid_argument("JSON: オブジェクトのキーは文字列である必要があります");
            }
            std::string key = parse_string();
            // 重複キーは設定の取り違えを防ぐため拒否する
            for (const std::string& existing : object.keys) {
                if (existing == key) {
                    throw std::invalid_argument("JSON: 同じキーが重複しています");
                }
            }
            skip_whitespace();
            if (peek() != ':') {
                throw std::invalid_argument("JSON: キーの後に ':' がありません");
            }
            ++pos_;
            skip_whitespace();
            JsonValue value = parse_value(depth);
            object.keys.push_back(std::move(key));
            object.values.push_back(std::move(value));
            skip_whitespace();
            const char next = peek();
            if (next == ',') {
                ++pos_;
                continue;
            }
            if (next == '}') {
                ++pos_;
                break;
            }
            throw std::invalid_argument("JSON: オブジェクトの区切りが不正です");
        }
        return JsonValue::from_object(std::move(object));
    }

    /*
    {
      "責務": { "parse_array": "配列を読む" },
      "処理": ["深さが上限を超えていないか確認する", "要素を順に読む", "区切りの ',' または閉じの ']' を確認する"],
      "引数": { "depth": "この配列の深さ（トップレベルの容器は1）" },
      "戻り値": { "value": "読んだ配列の値" },
      "エラー": { "std::invalid_argument": "深さ超過、文法違い" }
    }
    */
    JsonValue parse_array(std::size_t depth) {
        check_depth(depth);
        ++pos_; // '[' を読み飛ばす
        JsonArray items;
        skip_whitespace();
        if (peek() == ']') {
            ++pos_;
            return JsonValue::from_array(std::move(items));
        }
        while (true) {
            skip_whitespace();
            items.push_back(parse_value(depth));
            skip_whitespace();
            const char next = peek();
            if (next == ',') {
                ++pos_;
                continue;
            }
            if (next == ']') {
                ++pos_;
                break;
            }
            throw std::invalid_argument("JSON: 配列の区切りが不正です");
        }
        return JsonValue::from_array(std::move(items));
    }

    /*
    {
      "責務": { "parse_string": "二重引用符で囲まれた文字列を読んで解釈する" },
      "処理": [
        "開きの引用符を確認する",
        "通常の文字は制御文字でなければそのまま追加する",
        "エスケープを解釈する（BMP の \\uXXXX は UTF-8 に変換する）",
        "閉じの引用符で終える"
      ],
      "引数": {},
      "戻り値": { "value": "解釈後の UTF-8 文字列" },
      "エラー": { "std::invalid_argument": "閉じ忘れ、制御文字、未知のエスケープ、不正な \\u、サロゲート" }
    }
    */
    std::string parse_string() {
        if (peek() != '"') {
            throw std::invalid_argument("JSON: 文字列の開始引用符がありません");
        }
        ++pos_;
        std::string result;
        while (true) {
            if (pos_ >= text_.size()) {
                throw std::invalid_argument("JSON: 文字列が閉じられていません");
            }
            const char c = text_[pos_];
            ++pos_;
            if (c == '"') {
                break;
            }
            // JSON では制御文字（0x00-0x1F）を文字列中に直接書けない
            if (static_cast<unsigned char>(c) < 0x20U) {
                throw std::invalid_argument("JSON: 文字列中に制御文字があります");
            }
            if (c != '\\') {
                result.push_back(c);
                continue;
            }
            // エスケープ列の解釈
            if (pos_ >= text_.size()) {
                throw std::invalid_argument("JSON: エスケープ列が途中で終わっています");
            }
            const char escape = text_[pos_];
            ++pos_;
            switch (escape) {
            case '"':
                result.push_back('"');
                break;
            case '\\':
                result.push_back('\\');
                break;
            case '/':
                result.push_back('/');
                break;
            case 'b':
                result.push_back('\b');
                break;
            case 'f':
                result.push_back('\f');
                break;
            case 'n':
                result.push_back('\n');
                break;
            case 'r':
                result.push_back('\r');
                break;
            case 't':
                result.push_back('\t');
                break;
            case 'u':
                append_unicode_escape(result);
                break;
            default:
                throw std::invalid_argument("JSON: 未知のエスケープ列があります");
            }
        }
        return result;
    }

    /*
    {
      "責務": { "append_unicode_escape": "\\uXXXX の4桁を読み、UTF-8 に変換して追加する" },
      "処理": [
        "4桁の16進数を読む",
        "サロゲート範囲は BMP の対象外として拒否する",
        "コードポイントを1〜3バイトの UTF-8 に変換して追加する"
      ],
      "引数": { "out": "変換結果を追加する文字列" },
      "戻り値": {},
      "副作用": { "out": "UTF-8 のバイト列が末尾に追加される" },
      "エラー": { "std::invalid_argument": "16進数でない、桁不足、サロゲート範囲" }
    }
    */
    void append_unicode_escape(std::string& out) {
        std::uint32_t code = 0;
        for (int i = 0; i < 4; ++i) {
            if (pos_ >= text_.size()) {
                throw std::invalid_argument("JSON: \\u の桁が不足しています");
            }
            const int digit = hex_value(text_[pos_]);
            if (digit < 0) {
                throw std::invalid_argument("JSON: \\u の後が16進数ではありません");
            }
            code = (code << 4U) | static_cast<std::uint32_t>(digit);
            ++pos_;
        }
        if (code >= 0xD800U && code <= 0xDFFFU) {
            throw std::invalid_argument("JSON: サロゲート範囲の \\u は対応していません");
        }
        if (code < 0x80U) {
            out.push_back(static_cast<char>(code));
        } else if (code < 0x800U) {
            out.push_back(static_cast<char>(0xC0U | (code >> 6U)));
            out.push_back(static_cast<char>(0x80U | (code & 0x3FU)));
        } else {
            out.push_back(static_cast<char>(0xE0U | (code >> 12U)));
            out.push_back(static_cast<char>(0x80U | ((code >> 6U) & 0x3FU)));
            out.push_back(static_cast<char>(0x80U | (code & 0x3FU)));
        }
    }

    /*
    {
      "責務": { "parse_number": "JSON の数値文法に従って整数または小数を読む" },
      "処理": [
        "符号・整数部（0 または 1-9 始まり）を読む",
        "小数部と指数部があれば読む",
        "小数点・指数の有無で整数か小数かを決める",
        "整数が64bitに収まらなければ小数として読み直す"
      ],
      "引数": {},
      "戻り値": { "value": "Integer または Real の値" },
      "エラー": { "std::invalid_argument": "文法違い、または小数が倍精度の範囲外" }
    }
    */
    JsonValue parse_number() {
        const std::size_t start = pos_;
        bool is_real = false;
        if (peek() == '-') {
            ++pos_;
        }
        if (peek() == '0') {
            ++pos_;
        } else if (is_digit(peek())) {
            skip_digits();
        } else {
            throw std::invalid_argument("JSON: 数値の形式が不正です");
        }
        if (peek() == '.') {
            is_real = true;
            ++pos_;
            if (!is_digit(peek())) {
                throw std::invalid_argument("JSON: 小数点の後に数字がありません");
            }
            skip_digits();
        }
        if (peek() == 'e' || peek() == 'E') {
            is_real = true;
            ++pos_;
            if (peek() == '+' || peek() == '-') {
                ++pos_;
            }
            if (!is_digit(peek())) {
                throw std::invalid_argument("JSON: 指数部に数字がありません");
            }
            skip_digits();
        }
        const std::string_view token = text_.substr(start, pos_ - start);
        if (!is_real) {
            std::int64_t integer = 0;
            const auto result = std::from_chars(token.data(), token.data() + token.size(), integer);
            if (result.ec == std::errc()) {
                return JsonValue::from_integer(integer);
            }
            // 64bit に収まらない整数は小数として扱う（範囲外なら下で拒否する）
        }
        double real = 0.0;
        const auto result = std::from_chars(token.data(), token.data() + token.size(), real);
        if (result.ec != std::errc() || result.ptr != token.data() + token.size()) {
            throw std::invalid_argument("JSON: 数値が倍精度の範囲外です");
        }
        return JsonValue::from_real(real);
    }

    /*
    {
      "責務": { "expect_literal": "真偽値・null のリテラルを読む" },
      "処理": ["指定の綴りが現在位置から続くか確認する", "一致すれば位置を進める"],
      "引数": { "literal": "期待する綴り（true・false・null のいずれか）" },
      "戻り値": {},
      "副作用": { "pos_": "一致した分だけ進む" },
      "エラー": { "std::invalid_argument": "綴りが一致しない" }
    }
    */
    void expect_literal(std::string_view literal) {
        if (text_.substr(pos_, literal.size()) != literal) {
            throw std::invalid_argument("JSON: リテラルの綴りが不正です");
        }
        pos_ += literal.size();
    }

    /*
    {
      "責務": { "check_depth": "容器の深さが上限以内か確認する" },
      "処理": ["深さが kMaxDepth を超えれば拒否する"],
      "引数": { "depth": "確認する深さ" },
      "戻り値": {},
      "エラー": { "std::invalid_argument": "深さが64を超える" }
    }
    */
    static void check_depth(std::size_t depth) {
        if (depth > kMaxDepth) {
            throw std::invalid_argument("JSON: ネストが深すぎます（上限64）");
        }
    }

    /*
    {
      "責務": { "skip_whitespace": "JSON の空白（空白・タブ・改行・復帰）を読み飛ばす" },
      "処理": ["空白文字が続く間、位置を進める"],
      "引数": {},
      "戻り値": {},
      "副作用": { "pos_": "空白の分だけ進む" }
    }
    */
    void skip_whitespace() {
        while (pos_ < text_.size()) {
            const char c = text_[pos_];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') {
                break;
            }
            ++pos_;
        }
    }

    /*
    {
      "責務": { "peek": "現在位置の文字を読まずに返す" },
      "処理": ["末尾を超えていれば NUL を返す", "それ以外は現在位置の文字を返す"],
      "引数": {},
      "戻り値": { "c": "現在位置の文字（末尾なら '\\0'）" }
    }
    */
    char peek() const {
        return pos_ < text_.size() ? text_[pos_] : '\0';
    }

    /*
    {
      "責務": { "skip_digits": "連続する10進数字を読み飛ばす" },
      "処理": ["数字が続く間、位置を進める"],
      "引数": {},
      "戻り値": {},
      "副作用": { "pos_": "数字の分だけ進む" }
    }
    */
    void skip_digits() {
        while (is_digit(peek())) {
            ++pos_;
        }
    }

    /*
    {
      "責務": { "is_digit": "文字が10進数字かを判定する" },
      "処理": ["'0' から '9' の範囲か確認する"],
      "引数": { "c": "判定する文字" },
      "戻り値": { "result": "10進数字なら真" }
    }
    */
    static bool is_digit(char c) {
        return c >= '0' && c <= '9';
    }

    /*
    {
      "責務": { "hex_value": "16進数字を値に変換する" },
      "処理": ["0-9, a-f, A-F を対応する値にする", "それ以外は -1 を返す"],
      "引数": { "c": "変換する文字" },
      "戻り値": { "value": "0〜15、または不正なら -1" }
    }
    */
    static int hex_value(char c) {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        return -1;
    }

    std::string_view text_;
    std::size_t pos_ = 0;
};

} // namespace

JsonValue::JsonValue() : storage_(std::monostate{}) {}

JsonValue JsonValue::from_bool(bool value) {
    JsonValue result;
    result.storage_ = value;
    return result;
}

JsonValue JsonValue::from_integer(std::int64_t value) {
    JsonValue result;
    result.storage_ = value;
    return result;
}

JsonValue JsonValue::from_real(double value) {
    JsonValue result;
    result.storage_ = value;
    return result;
}

JsonValue JsonValue::from_string(std::string value) {
    JsonValue result;
    result.storage_ = std::move(value);
    return result;
}

JsonValue JsonValue::from_array(JsonArray value) {
    JsonValue result;
    result.storage_ = std::move(value);
    return result;
}

JsonValue JsonValue::from_object(JsonObject value) {
    JsonValue result;
    result.storage_ = std::move(value);
    return result;
}

JsonType JsonValue::type() const {
    // 保持形式の並びは variant の宣言順（monostate, bool, int64, double, string, array, object）
    switch (storage_.index()) {
    case 0:
        return JsonType::Null;
    case 1:
        return JsonType::Bool;
    case 2:
        return JsonType::Integer;
    case 3:
        return JsonType::Real;
    case 4:
        return JsonType::String;
    case 5:
        return JsonType::Array;
    default:
        return JsonType::Object;
    }
}

bool JsonValue::as_bool() const {
    if (const auto* value = std::get_if<bool>(&storage_)) {
        return *value;
    }
    throw std::invalid_argument("JSON: 真偽値ではありません");
}

std::int64_t JsonValue::as_integer() const {
    if (const auto* value = std::get_if<std::int64_t>(&storage_)) {
        return *value;
    }
    throw std::invalid_argument("JSON: 整数ではありません");
}

double JsonValue::as_real() const {
    if (const auto* value = std::get_if<double>(&storage_)) {
        return *value;
    }
    throw std::invalid_argument("JSON: 小数ではありません");
}

double JsonValue::as_number() const {
    if (const auto* integer = std::get_if<std::int64_t>(&storage_)) {
        return static_cast<double>(*integer);
    }
    if (const auto* real = std::get_if<double>(&storage_)) {
        return *real;
    }
    throw std::invalid_argument("JSON: 数値ではありません");
}

const std::string& JsonValue::as_string() const {
    if (const auto* value = std::get_if<std::string>(&storage_)) {
        return *value;
    }
    throw std::invalid_argument("JSON: 文字列ではありません");
}

const JsonArray& JsonValue::as_array() const {
    if (const auto* value = std::get_if<JsonArray>(&storage_)) {
        return *value;
    }
    throw std::invalid_argument("JSON: 配列ではありません");
}

const JsonObject& JsonValue::as_object() const {
    if (const auto* value = std::get_if<JsonObject>(&storage_)) {
        return *value;
    }
    throw std::invalid_argument("JSON: オブジェクトではありません");
}

std::string_view json_type_name(JsonType type) {
    switch (type) {
    case JsonType::Null:
        return "null";
    case JsonType::Bool:
        return "bool";
    case JsonType::Integer:
        return "integer";
    case JsonType::Real:
        return "real";
    case JsonType::String:
        return "string";
    case JsonType::Array:
        return "array";
    case JsonType::Object:
        return "object";
    }
    return "unknown";
}

const JsonValue* find_member(const JsonValue& object, std::string_view key) {
    // 種類の確認は as_object が担い、違えば std::invalid_argument になる
    const JsonObject& members = object.as_object();
    for (std::size_t i = 0; i < members.keys.size(); ++i) {
        if (members.keys[i] == key) {
            return &members.values[i];
        }
    }
    return nullptr;
}

JsonValue parse_json(std::string_view text) {
    Parser parser(text);
    return parser.parse_document();
}

} // namespace kadoka::tetris::runtime
