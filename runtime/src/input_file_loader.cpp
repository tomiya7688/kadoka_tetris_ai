#include "kadoka/tetris/runtime/input_file_loader.hpp"

#include <cctype>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace kadoka::tetris::runtime {

namespace {

/*
{
  "責務": { "normalize_key_name": "キー名の前後のASCII空白を除き、小文字に変換する" },
  "処理": [
    "前後の空白（半角スペース・タブ・改行類）を除く",
    "残りの各文字を unsigned char 経由で小文字にする"
  ],
  "引数": { "name": "正規化するキー名" },
  "戻り値": { "normalized": "正規化したキー名。空白だけの入力は空文字" },
  "補足": ["action_for_config_key の比較で使い、SDL のキー名と input.json のキー名を同じ規則で比べる"]
}
*/
std::string normalize_key_name(std::string_view name) {
    // 前後の空白の位置を探し、空白だけなら空を返す
    const std::size_t first = name.find_first_not_of(" \t\r\n\f\v");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = name.find_last_not_of(" \t\r\n\f\v");
    std::string normalized(name.substr(first, last - first + 1));
    // 負の値による未定義動作を避けるため unsigned char へ変換してから小文字にする
    for (char& c : normalized) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return normalized;
}

} // namespace

/*
{
  "責務": { "load_player0_key_config": "設定ディレクトリの input.json を読んで検証し、player 0 のキー割当を返す" },
  "処理": [
    "config_dir が空なら kFailed を返す",
    "'<config_dir>/input.json' のパスを組み立てる",
    "存在を確認し、無ければ kMissing を返す（存在の確認に失敗した場合も kFailed）",
    "通常ファイルでなければ（ディレクトリを含む）kFailed を返す",
    "ファイルの全体を読み、parse_input_config で検証する",
    "検証に通ったら player 0 の割当を keys に入れて kLoaded を返す",
    "検証や読込で例外が出たら、その内容を reason に入れて kFailed を返す"
  ],
  "引数": {
    "config_dir": "設定ディレクトリのパス（resolve_data_root と config_dir で求めたもの）"
  },
  "戻り値": { "result": "読込結果。kLoaded・kMissing・kFailed のいずれか" },
  "副作用": { "ファイル": "読むだけで、作成も書換えもしない" },
  "補足": [
    "SDL に依存しない。標準エラーへの出力は呼び出し側が行う",
    "input.json が無い場合は従来どおり既定の割当で動く"
  ]
}
*/
InputFileLoadResult load_player0_key_config(std::string_view config_dir) {
    InputFileLoadResult result;
    if (config_dir.empty()) {
        result.status = InputFileStatus::kFailed;
        result.reason = "設定ディレクトリが空のため input.json を読めません";
        return result;
    }

    // 設定ディレクトリ直下の input.json を対象にする
    const std::string path = std::string(config_dir) + "/input.json";

    // ファイルの有無を確認する。無ければ従来どおり既定の割当を使う
    std::error_code ec;
    const bool present = std::filesystem::exists(path, ec);
    if (ec) {
        result.status = InputFileStatus::kFailed;
        result.reason = "input.json を確認できません: " + path;
        return result;
    }
    if (!present) {
        result.status = InputFileStatus::kMissing;
        return result;
    }

    // 通常ファイルとして開けるかを確かめる。ディレクトリや特殊ファイルは読めない扱いにする
    const bool regular = std::filesystem::is_regular_file(path, ec) && !ec;
    std::ifstream in(path, std::ios::binary);
    if (!regular || !in) {
        result.status = InputFileStatus::kFailed;
        result.reason = "input.json を読めません: " + path;
        return result;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();

    // 検証に通った設定のうち player 0 の割当を返す。失敗時は理由を入れて kFailed にする
    try {
        const InputConfig config = parse_input_config(buffer.str());
        result.status = InputFileStatus::kLoaded;
        result.keys = config.players[0];
    } catch (const std::exception& e) {
        result.status = InputFileStatus::kFailed;
        result.reason = std::string("input.json の検証に失敗しました: ") + e.what();
    }
    return result;
}

/*
{
  "責務": { "action_for_config_key": "読み込んだ player 0 のキー割当から、キー名に対応する意味操作を引く" },
  "処理": [
    "キー名と割当のキー名を前後の空白除去と小文字化で正規化し、キー名が空なら空を返す",
    "添字0から6の操作を順に、割当のキー名と正規化後の値が一致するか調べる",
    "一致した最初の操作を返す"
  ],
  "引数": {
    "keys": "player 0 の7操作のキー割当",
    "key_name": "SDL から得たキー名（大文字小文字と前後の空白は無視する）"
  },
  "戻り値": { "action": "割り当てられた意味操作。割り当てが無ければ空" },
  "補足": ["割当のキー名は parse_input_config が空でないことを確認済みである"]
}
*/
std::optional<SemanticAction> action_for_config_key(const PlayerKeyConfig& keys, std::string_view key_name) {
    // 比較用にキー名を正規化する
    const std::string normalized = normalize_key_name(key_name);
    if (normalized.empty()) {
        return std::nullopt;
    }
    // 操作の添字順に割当を調べ、最初に一致した操作を返す
    for (std::size_t i = 0; i < kSemanticActionCount; ++i) {
        if (normalize_key_name(keys.key_names[i]) == normalized) {
            return static_cast<SemanticAction>(i);
        }
    }
    return std::nullopt;
}

} // namespace kadoka::tetris::runtime
