#include "kadoka/tetris/runtime/listen_options.hpp"

#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace kadoka::tetris::runtime {

namespace {

/*
{
  "責務": { "parse_decimal": "数字だけの 10 進文字列を、上限以下の整数として読む" },
  "処理": ["空文字を拒否する", "1文字ずつ数字か確認する", "読んだ値が上限を超えたら拒否する"],
  "引数": {
    "text": "解釈する文字列",
    "max": "許す最大値"
  },
  "戻り値": { "value": "読んだ値（成功時のみ有効）" },
  "補足": ["符号・空白・接尾辞は拒否する", "途中で上限を超えた時点で止めるため、桁あふれは起きない"]
}
*/
bool parse_decimal(const std::string& text, std::uint64_t max, std::uint64_t& value) {
    // 空文字は数値として扱わない
    if (text.empty()) {
        return false;
    }
    std::uint64_t result = 0;
    for (char c : text) {
        // 数字以外（符号、空白、接尾辞を含む）は拒否する
        if (c < '0' || c > '9') {
            return false;
        }
        result = result * 10 + static_cast<std::uint64_t>(c - '0');
        // 上限を超えた時点で止め、桁あふれを防ぐ
        if (result > max) {
            return false;
        }
    }
    value = result;
    return true;
}

/*
{
  "責務": { "take_value": "オプションの値を、--opt 値 と --opt=値 の両方の形から取り出す" },
  "処理": ["=区切りの形なら後ろの文字列を値にする", "空白区切りの形なら次の引数を値にする", "次の引数が無い、または -- で始まる場合は例外にする"],
  "引数": {
    "args": "コマンドライン引数の列",
    "index": "現在見ている引数の位置（空白区切りの場合は値の位置へ進める）",
    "option": "オプション名（エラー文言に使う）",
    "inline_value": "=区切りの値。無い場合は nullptr"
  },
  "戻り値": { "value": "取り出した値" },
  "エラー": {
    "std::invalid_argument": "値が無い、または次の引数がオプションの形である場合"
  }
}
*/
std::string take_value(const std::vector<std::string>& args, std::size_t& index,
                       const std::string& option, const std::string* inline_value) {
    // =区切りの値がある場合はそれを使う
    if (inline_value != nullptr) {
        return *inline_value;
    }
    // 次の引数を値として使う（無い、またはオプションの形なら拒否する）
    if (index + 1 >= args.size() || args[index + 1].rfind("--", 0) == 0) {
        throw std::invalid_argument(option + " には値が必要です");
    }
    ++index;
    return args[index];
}

} // namespace

ListenOptions parse_listen_options(const std::vector<std::string>& args) {
    ListenOptions options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];

        // --api-port を 2 つの形（空白区切り、=区切り）で受ける
        const std::string port_name = "--api-port";
        const std::string player_name = "--player";
        const std::string* inline_value = nullptr;
        std::string name = arg;
        std::string inline_text;
        const auto eq = arg.find('=');
        if (arg.rfind("--", 0) == 0 && eq != std::string::npos) {
            name = arg.substr(0, eq);
            inline_text = arg.substr(eq + 1);
            inline_value = &inline_text;
        }

        if (name == port_name) {
            const std::string text = take_value(args, i, port_name, inline_value);
            std::uint64_t port = 0;
            // ポートは 1 から 65535 の整数に限る（0 は無効の表現と混同するため拒否する）
            if (!parse_decimal(text, 65535, port) || port == 0) {
                throw std::invalid_argument("--api-port は 1 から 65535 の整数で指定してください: " + text);
            }
            options.api_enabled = true;
            options.api_port = static_cast<std::uint16_t>(port);
        } else if (name == player_name) {
            const std::string text = take_value(args, i, player_name, inline_value);
            std::uint64_t player = 0;
            // player は 0 以上の int に収まる整数に限る
            if (!parse_decimal(text, static_cast<std::uint64_t>(std::numeric_limits<int>::max()), player)) {
                throw std::invalid_argument("--player は 0 以上の整数で指定してください: " + text);
            }
            options.player = static_cast<int>(player);
        }
        // 他のオプションは他の解析部の担当として無視する
    }
    return options;
}

} // namespace kadoka::tetris::runtime
