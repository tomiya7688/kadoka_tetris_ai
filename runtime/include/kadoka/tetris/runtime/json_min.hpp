#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace kadoka::tetris::runtime {

class JsonValue;

/*
{
  "責務": { "JsonType": "JSON値の種類を表す列挙型" },
  "処理": ["null・真偽値・整数・小数・文字列・配列・オブジェクトの7種類を区別する"],
  "補足": ["整数は符号付き64bit、小数は倍精度浮動小数点として扱う", "数値リテラルに小数点も指数も無く64bitに収まる場合だけ Integer になる"]
}
*/
enum class JsonType {
    Null,
    Bool,
    Integer,
    Real,
    String,
    Array,
    Object,
};

/*
{
  "責務": { "JsonArray": "JSON配列の要素を出現順に保持する別名" },
  "補足": ["要素型 JsonValue は本ヘッダの後段で完全型になる"]
}
*/
using JsonArray = std::vector<JsonValue>;

/*
{
  "責務": { "JsonObject": "JSONオブジェクトのメンバーをキーと値の並列配列で出現順に保持する" },
  "フィールド": {
    "keys": "メンバー名の一覧（値と同じ添字で対応する）",
    "values": "メンバー値の一覧（keys と同じ添字で対応する）"
  },
  "補足": ["同じキーが複数あるJSONは parse_json で拒否する", "検索は線形探索で行う（設定ファイル向けの小規模データ前提）"]
}
*/
struct JsonObject {
    std::vector<std::string> keys;
    std::vector<JsonValue> values;
};

/*
{
  "責務": { "JsonValue": "JSONの1つの値を型付きで保持する値型" },
  "フィールド": { "storage_": "値の種類に応じた中身（null は std::monostate）" },
  "処理": [
    "種類ごとの生成関数で値を作る",
    "型を問い合わせ、種類が合う場合だけ中身を取り出す",
    "種類が合わない取り出しは std::invalid_argument で拒否する"
  ],
  "副作用": { "なし": "値型であり外部状態を変更しない" },
  "エラー": { "std::invalid_argument": "as_* 系で種類が一致しない場合" },
  "補足": ["既定構造は null である", "生の new/delete を使わない値型として扱う"]
}
*/
class JsonValue {
  public:
    /*
    {
      "責務": { "JsonValue": "null の値を作る" },
      "処理": ["内部を std::monostate（null）にする"],
      "引数": {},
      "戻り値": {}
    }
    */
    JsonValue();

    /*
    {
      "責務": { "from_bool": "真偽値の JsonValue を作る" },
      "処理": ["真偽値を内部に保持する"],
      "引数": { "value": "保持する真偽値" },
      "戻り値": { "JsonValue": "Bool 種類の値" }
    }
    */
    static JsonValue from_bool(bool value);

    /*
    {
      "責務": { "from_integer": "整数の JsonValue を作る" },
      "処理": ["64bit整数を内部に保持する"],
      "引数": { "value": "保持する整数" },
      "戻り値": { "JsonValue": "Integer 種類の値" }
    }
    */
    static JsonValue from_integer(std::int64_t value);

    /*
    {
      "責務": { "from_real": "小数の JsonValue を作る" },
      "処理": ["倍精度小数を内部に保持する"],
      "引数": { "value": "保持する小数" },
      "戻り値": { "JsonValue": "Real 種類の値" }
    }
    */
    static JsonValue from_real(double value);

    /*
    {
      "責務": { "from_string": "文字列の JsonValue を作る" },
      "処理": ["UTF-8 の文字列を内部に移動して保持する"],
      "引数": { "value": "保持する文字列（UTF-8）" },
      "戻り値": { "JsonValue": "String 種類の値" }
    }
    */
    static JsonValue from_string(std::string value);

    /*
    {
      "責務": { "from_array": "配列の JsonValue を作る" },
      "処理": ["要素列を内部に移動して保持する"],
      "引数": { "value": "保持する要素列" },
      "戻り値": { "JsonValue": "Array 種類の値" }
    }
    */
    static JsonValue from_array(JsonArray value);

    /*
    {
      "責務": { "from_object": "オブジェクトの JsonValue を作る" },
      "処理": ["メンバー列を内部に移動して保持する"],
      "引数": { "value": "保持するメンバー列（keys と values は同数・同順）" },
      "戻り値": { "JsonValue": "Object 種類の値" }
    }
    */
    static JsonValue from_object(JsonObject value);

    /*
    {
      "責務": { "type": "値の種類を返す" },
      "処理": ["内部の保持形式を JsonType に対応づける"],
      "引数": {},
      "戻り値": { "type": "値の種類" }
    }
    */
    JsonType type() const;

    /*
    {
      "責務": { "as_bool": "真偽値を取り出す" },
      "処理": ["Bool 種類か確認する", "保持する真偽値を返す"],
      "引数": {},
      "戻り値": { "value": "保持する真偽値" },
      "エラー": { "std::invalid_argument": "Bool 種類でない" }
    }
    */
    bool as_bool() const;

    /*
    {
      "責務": { "as_integer": "整数を取り出す" },
      "処理": ["Integer 種類か確認する", "保持する整数を返す"],
      "引数": {},
      "戻り値": { "value": "保持する整数" },
      "エラー": { "std::invalid_argument": "Integer 種類でない" }
    }
    */
    std::int64_t as_integer() const;

    /*
    {
      "責務": { "as_real": "小数を取り出す" },
      "処理": ["Real 種類か確認する", "保持する小数を返す"],
      "引数": {},
      "戻り値": { "value": "保持する小数" },
      "エラー": { "std::invalid_argument": "Real 種類でない" }
    }
    */
    double as_real() const;

    /*
    {
      "責務": { "as_number": "整数または小数を数値として倍精度で取り出す" },
      "処理": ["Integer なら倍精度へ変換して返す", "Real ならそのまま返す", "それ以外は拒否する"],
      "引数": {},
      "戻り値": { "value": "倍精度の数値" },
      "エラー": { "std::invalid_argument": "数値の種類でない" }
    }
    */
    double as_number() const;

    /*
    {
      "責務": { "as_string": "文字列を参照で取り出す" },
      "処理": ["String 種類か確認する", "保持する文字列への参照を返す"],
      "引数": {},
      "戻り値": { "value": "保持する文字列への参照（この値の寿命に従う）" },
      "エラー": { "std::invalid_argument": "String 種類でない" }
    }
    */
    const std::string& as_string() const;

    /*
    {
      "責務": { "as_array": "配列を参照で取り出す" },
      "処理": ["Array 種類か確認する", "保持する要素列への参照を返す"],
      "引数": {},
      "戻り値": { "value": "保持する要素列への参照（この値の寿命に従う）" },
      "エラー": { "std::invalid_argument": "Array 種類でない" }
    }
    */
    const JsonArray& as_array() const;

    /*
    {
      "責務": { "as_object": "オブジェクトを参照で取り出す" },
      "処理": ["Object 種類か確認する", "保持するメンバー列への参照を返す"],
      "引数": {},
      "戻り値": { "value": "保持するメンバー列への参照（この値の寿命に従う）" },
      "エラー": { "std::invalid_argument": "Object 種類でない" }
    }
    */
    const JsonObject& as_object() const;

  private:
    // 値の種類に応じた中身。null は std::monostate、配列・オブジェクトは再帰的に保持する
    std::variant<std::monostate, bool, std::int64_t, double, std::string, JsonArray, JsonObject> storage_;
};

/*
{
  "責務": { "json_type_name": "JSON値の種類を表示用の英語名に変換する" },
  "処理": ["種類ごとの固定文字列を返す"],
  "引数": { "type": "変換する種類" },
  "戻り値": { "name": "null・bool・integer・real・string・array・object のいずれか" }
}
*/
std::string_view json_type_name(JsonType type);

/*
{
  "責務": { "find_member": "オブジェクトから指定キーのメンバー値を探す" },
  "処理": ["値がオブジェクトか確認する", "キーが一致するメンバーを先頭から探す", "見つかれば値への参照を返し、無ければ nullptr を返す"],
  "引数": {
    "object": "検索対象の値（オブジェクトである必要がある）",
    "key": "探すメンバー名"
  },
  "戻り値": { "value": "見つかったメンバー値へのポインタ、無ければ nullptr" },
  "エラー": { "std::invalid_argument": "object がオブジェクトでない" },
  "補足": ["返すポインタは object の寿命に従う"]
}
*/
const JsonValue* find_member(const JsonValue& object, std::string_view key);

/*
{
  "責務": { "parse_json": "JSON文字列を JsonValue に変換する" },
  "処理": [
    "先頭と末尾の空白を読み飛ばしながら値を1つ読む",
    "オブジェクト・配列は深さを数え、64を超えたら拒否する",
    "文字列のエスケープ（BMP の \\uXXXX を含む）を解釈する",
    "数値は整数と小数に分けて読む",
    "末尾に余計な文字が残っていれば拒否する"
  ],
  "引数": { "text": "UTF-8 の JSON 文字列" },
  "戻り値": { "value": "解析した JsonValue" },
  "エラー": {
    "std::invalid_argument": "文法違い、末尾の余計な文字、重複キー、深さ64超、サロゲートの \\u エスケープ、範囲外の数値"
  },
  "補足": ["外部ライブラリに依存しない最小実装", "対象は設定ファイルに必要な範囲に限る"]
}
*/
JsonValue parse_json(std::string_view text);

} // namespace kadoka::tetris::runtime
