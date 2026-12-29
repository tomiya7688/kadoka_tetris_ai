#include "kadoka/tetris/runtime/input_bindings.hpp"

#include <array>
#include <cctype>
#include <stdexcept>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

namespace {

// 7種の意味操作。操作名への変換（semantic_action_name）の逆引きに使う。
constexpr std::array<SemanticAction, 7> kAllActions{{
    SemanticAction::MoveLeft,
    SemanticAction::MoveRight,
    SemanticAction::RotateClockwise,
    SemanticAction::RotateCounterClockwise,
    SemanticAction::SoftDrop,
    SemanticAction::HardDrop,
    SemanticAction::Hold,
}};

// 既定のキー割当1件分（プレイヤー・操作・キー名）を保持する内部用の構造体。
struct DefaultKey {
    std::size_t player;
    SemanticAction action;
    std::string_view key_name;
};

// 既定のキー割当表。旧 Python の DEFAULT_ACTION_KEYS と同じ値を、同じ順序で並べる。
constexpr std::array<DefaultKey, 14> kDefaultKeys{{
    // player 0
    {0, SemanticAction::MoveLeft, "left"},
    {0, SemanticAction::MoveRight, "right"},
    {0, SemanticAction::RotateClockwise, "up"},
    {0, SemanticAction::RotateCounterClockwise, "z"},
    {0, SemanticAction::SoftDrop, "down"},
    {0, SemanticAction::HardDrop, "space"},
    {0, SemanticAction::Hold, "c"},
    // player 1
    {1, SemanticAction::MoveLeft, "a"},
    {1, SemanticAction::MoveRight, "d"},
    {1, SemanticAction::RotateClockwise, "w"},
    {1, SemanticAction::RotateCounterClockwise, "q"},
    {1, SemanticAction::SoftDrop, "s"},
    {1, SemanticAction::HardDrop, "f"},
    {1, SemanticAction::Hold, "e"},
}};

// キー名の前後のASCII空白を除き、小文字に変換した文字列を返す。
std::string normalize_key(std::string_view key_name) {
    // 前後の空白の位置を探す
    const std::size_t first = key_name.find_first_not_of(" \t\r\n\f\v");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = key_name.find_last_not_of(" \t\r\n\f\v");
    std::string normalized(key_name.substr(first, last - first + 1));
    // 小文字へ変換する。unsigned charへ変換してから渡し、負の値による未定義動作を避ける
    for (char& ch : normalized) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return normalized;
}

} // namespace

SemanticAction semantic_action_from_name(std::string_view name) {
    // 7種の意味操作を順に調べ、操作名が一致するものを探す
    for (const SemanticAction action : kAllActions) {
        if (semantic_action_name(action) == name) {
            return action;
        }
    }
    throw std::invalid_argument("unknown action");
}

void validate_player(std::size_t player) {
    if (player >= kInputPlayerCount) {
        throw std::invalid_argument("player must be 0 or 1");
    }
}

std::vector<ActionKeyBinding> default_key_bindings() {
    std::vector<ActionKeyBinding> bindings;
    bindings.reserve(kDefaultKeys.size());
    // 既定表の各要素をActionKeyBindingへ写す
    for (const DefaultKey& entry : kDefaultKeys) {
        bindings.push_back(ActionKeyBinding{entry.player, entry.action, std::string(entry.key_name)});
    }
    return bindings;
}

std::optional<SemanticAction> action_for_key(std::size_t player, std::string_view key_name) {
    validate_player(player);
    // 比較用にキー名を正規化する
    const std::string normalized = normalize_key(key_name);
    if (normalized.empty()) {
        return std::nullopt;
    }
    // 既定表からプレイヤーとキー名が一致する割当を探す
    for (const DefaultKey& entry : kDefaultKeys) {
        if (entry.player == player && entry.key_name == normalized) {
            return entry.action;
        }
    }
    return std::nullopt;
}

} // namespace kadoka::tetris::runtime
