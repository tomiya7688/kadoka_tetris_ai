#include "color_profile.hpp"

#include "kadoka/tetris/runtime/json_min.hpp"

#include <stdexcept>
#include <string>

namespace kadoka::tetris::view {

namespace {

// 色設定で対応する JSON のバージョン
constexpr std::int64_t kSupportedVersion = 1;

// 既定色の表。添字は kPieceColorKeys の並び順と一致させる
constexpr std::array<Rgb, 7> kDefaultPieceColors{{
    Rgb{0x00, 0xFF, 0xFF}, // I
    Rgb{0xFF, 0xFF, 0x00}, // O
    Rgb{0xAA, 0x00, 0xFF}, // T
    Rgb{0x00, 0xFF, 0x00}, // S
    Rgb{0xFF, 0x00, 0x00}, // Z
    Rgb{0x00, 0x00, 0xFF}, // J
    Rgb{0xFF, 0x7F, 0x00}, // L
}};

/*
{
  "責務": { "hex_digit_value": "16進数1文字を 0〜15 の値へ変換する" },
  "処理": ["0〜9・a〜f・A〜F を値へ写す", "それ以外の文字は -1 を返す"],
  "引数": { "c": "変換する1文字" },
  "戻り値": { "value": "0〜15、16進数の数字でなければ -1" },
  "副作用": { "なし": "外部状態を変更しない" },
  "エラー": {},
  "補足": ["無名名前空間内の補助関数"]
}
*/
int hex_digit_value(char c) {
    // 数字の範囲
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    // 小文字の範囲
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    // 大文字の範囲
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/*
{
  "責務": { "parse_hex_color": "#RRGGBB 形式の文字列を Rgb へ変換する" },
  "処理": [
    "長さが7で先頭が '#' であることを確認する",
    "後続の6文字をそれぞれ16進数として読む",
    "赤・緑・青の順に8bitの値へまとめる"
  ],
  "引数": {
    "text": "色の文字列（例: #00FFFF）",
    "key": "エラー文に使うミノ名（例: I）"
  },
  "戻り値": { "color": "変換した色" },
  "副作用": { "なし": "外部状態を変更しない" },
  "エラー": { "std::invalid_argument": "長さ・先頭文字・16進数の桁が #RRGGBB 形式に合わない" },
  "補足": ["無名名前空間内の補助関数", "短縮形（#RGB）と透明度付き（#RRGGBBAA）は受け付けない"]
}
*/
Rgb parse_hex_color(const std::string& text, std::string_view key) {
    // 形式は "#" と6桁の16進数だけ
    if (text.size() != 7 || text[0] != '#') {
        throw std::invalid_argument("piece_colors." + std::string(key) + " は #RRGGBB 形式である必要があります");
    }

    // 6桁の16進数を1桁ずつ読む。途中で不正な文字があれば拒否する
    std::array<int, 6> digits{};
    for (std::size_t i = 0; i < digits.size(); ++i) {
        const int value = hex_digit_value(text[i + 1]);
        if (value < 0) {
            throw std::invalid_argument("piece_colors." + std::string(key) + " は #RRGGBB 形式である必要があります");
        }
        digits[i] = value;
    }

    // 2桁ずつ組み立てて赤・緑・青にする
    const auto byte_at = [&digits](std::size_t pair) {
        return static_cast<std::uint8_t>(digits[pair * 2] * 16 + digits[pair * 2 + 1]);
    };
    return Rgb{byte_at(0), byte_at(1), byte_at(2)};
}

} // namespace

// {
//   責務: [default_color_profile の実装。既定色の表をそのまま返す]
//   処理: [1: 既定色の配列を ColorProfile へ写す]
//   引数: [なし]
//   戻り値: [既定色の表]
//   副作用: [なし]
//   エラー: [なし]
// }
ColorProfile default_color_profile() {
    ColorProfile profile;
    profile.piece_colors = kDefaultPieceColors;
    return profile;
}

// {
//   責務: [load_color_profile_from_json の実装。JSON の色設定を検証して色の表へ写す]
//   処理: [1: JSON を解析する 2: ルートとバージョンを検査する 3: piece_colors を既定色の表へ上書きする 4: 欠けた項目は既定色で補い理由を残す]
//   引数: [text は宣言側の説明と同じ]
//   戻り値: [色の表と補完の理由]
//   副作用: [なし]
//   エラー: [宣言側の説明と同じ。例外は parse_json と本関数の検査から投げられる]
// }
ColorProfileLoadResult load_color_profile_from_json(std::string_view text) {
    // JSON を値として解析する（文法違いは parse_json が std::invalid_argument を投げる）
    const runtime::JsonValue root = runtime::parse_json(text);
    if (root.type() != runtime::JsonType::Object) {
        throw std::invalid_argument("色設定のルートはオブジェクトである必要があります");
    }

    // version は必須で、整数の 1 だけを受け付ける
    const runtime::JsonValue* version = runtime::find_member(root, "version");
    if (version == nullptr) {
        throw std::invalid_argument("色設定に version がありません");
    }
    if (version->type() != runtime::JsonType::Integer || version->as_integer() != kSupportedVersion) {
        throw std::invalid_argument("未対応の色設定 version です（対応は 1 のみ）");
    }

    ColorProfileLoadResult result;
    result.profile = default_color_profile();

    // piece_colors が無い場合は全ミノを既定色で補う
    const runtime::JsonValue* piece_colors = runtime::find_member(root, "piece_colors");
    if (piece_colors != nullptr && piece_colors->type() != runtime::JsonType::Object) {
        throw std::invalid_argument("piece_colors はオブジェクトである必要があります");
    }

    // 既知のミノ名ごとに色を読む。未知のキーは見ないので無視される
    for (std::size_t i = 0; i < kPieceColorKeys.size(); ++i) {
        const std::string key(kPieceColorKeys[i]);
        const runtime::JsonValue* entry = piece_colors == nullptr ? nullptr : runtime::find_member(*piece_colors, key);

        // 項目が無ければ既定色のまま、理由を残す
        if (entry == nullptr) {
            result.fallback_reasons.push_back("piece_colors." + key + " が無いため既定の色を使います");
            continue;
        }

        // 色は文字列で、#RRGGBB 形式でなければならない
        if (entry->type() != runtime::JsonType::String) {
            throw std::invalid_argument("piece_colors." + key + " は文字列である必要があります");
        }
        result.profile.piece_colors[i] = parse_hex_color(entry->as_string(), key);
    }

    return result;
}

} // namespace kadoka::tetris::view
