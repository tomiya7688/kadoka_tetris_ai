#include "kadoka/tetris/runtime/input_bindings.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace kadoka::tetris::runtime;

/*
{
  "責務": { "find_binding": "既定表から、プレイヤーと操作が一致するキー名を探す（テスト用）" },
  "処理": [
    "既定表を順に走査する",
    "playerとactionが一致する要素のキー名を返す"
  ],
  "引数": {
    "bindings": "検索対象の既定表",
    "player": "探すプレイヤー番号",
    "action": "探す意味操作"
  },
  "戻り値": { "key_name": "一致したキー名。無ければ空文字" }
}
*/
std::string_view find_binding(const std::vector<ActionKeyBinding>& bindings, std::size_t player,
                              SemanticAction action) {
    // 表の各要素を照合する
    for (const ActionKeyBinding& binding : bindings) {
        if (binding.player == player && binding.action == action) {
            return binding.key_name;
        }
    }
    return {};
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

// {
//   責務: [main: 旧 Python の入力の意味操作の変換・検査・既定表を検証する]
//   処理: [1: 操作名の往復を確認する 2: 未知の名前の拒否を確認する 3: player範囲外の拒否を確認する 4: 既定表の件数と代表値を確認する 5: 既定表の全操作で名前の非空と往復を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 1. 操作名 → 意味操作 → 操作名 の往復を、7種すべてで確認する。
    const std::array<std::string_view, 7> names{"move_left", "move_right", "rotate_cw", "rotate_ccw",
                                                "soft_drop", "hard_drop",  "hold"};
    for (const std::string_view name : names) {
        assert(semantic_action_name(semantic_action_from_name(name)) == name);
    }
    // 意味操作 → 操作名 → 意味操作 の往復を確認する。
    const std::array<SemanticAction, 7> actions{SemanticAction::MoveLeft,
                                                SemanticAction::MoveRight,
                                                SemanticAction::RotateClockwise,
                                                SemanticAction::RotateCounterClockwise,
                                                SemanticAction::SoftDrop,
                                                SemanticAction::HardDrop,
                                                SemanticAction::Hold};
    for (const SemanticAction action : actions) {
        assert(semantic_action_from_name(semantic_action_name(action)) == action);
    }
    assert(semantic_action_name(SemanticAction::RotateCounterClockwise) == "rotate_ccw");

    // 2. 未知の名前と大文字・空白付きの名前は拒否する。
    assert(throws_invalid_argument([] { (void)semantic_action_from_name("jump"); }));
    assert(throws_invalid_argument([] { (void)semantic_action_from_name(""); }));
    assert(throws_invalid_argument([] { (void)semantic_action_from_name("Move_Left"); }));
    assert(throws_invalid_argument([] { (void)semantic_action_from_name(" hold"); }));

    // 3. playerは0と1のみ許可し、それ以外は拒否する。
    validate_player(0);
    validate_player(1);
    assert(throws_invalid_argument([] { validate_player(2); }));
    assert(throws_invalid_argument([] { validate_player(100); }));
    assert(throws_invalid_argument([] { (void)action_for_key(2, "z"); }));

    // キー名の変換は、前後の空白と大文字小文字を無視する。
    assert(action_for_key(0, "  Z ") == std::optional<SemanticAction>{SemanticAction::RotateCounterClockwise});
    assert(!action_for_key(0, "f").has_value());
    assert(!action_for_key(1, "left").has_value());

    // 4. 既定表は2プレイヤー×7操作の14件で、旧 Python の値と一致する。
    const std::vector<ActionKeyBinding> bindings = default_key_bindings();
    assert(bindings.size() == 14);
    std::size_t player0_count = 0;
    std::size_t player1_count = 0;
    for (const ActionKeyBinding& binding : bindings) {
        if (binding.player == 0) {
            ++player0_count;
        } else if (binding.player == 1) {
            ++player1_count;
        }
    }
    assert(player0_count == 7);
    assert(player1_count == 7);

    // 代表値: player 0 は矢印とspace、player 1 はWASDとF。
    assert(find_binding(bindings, 0, SemanticAction::MoveLeft) == "left");
    assert(find_binding(bindings, 0, SemanticAction::RotateClockwise) == "up");
    assert(find_binding(bindings, 0, SemanticAction::HardDrop) == "space");
    assert(find_binding(bindings, 0, SemanticAction::Hold) == "c");
    assert(find_binding(bindings, 1, SemanticAction::MoveLeft) == "a");
    assert(find_binding(bindings, 1, SemanticAction::RotateCounterClockwise) == "q");
    assert(find_binding(bindings, 1, SemanticAction::HardDrop) == "f");
    assert(find_binding(bindings, 1, SemanticAction::Hold) == "e");

    // 5. 既定表に含まれる操作を表から集め、各操作の名前が空でなく、名前から同じ操作に戻せることを確認する。
    std::vector<SemanticAction> default_actions;
    for (const ActionKeyBinding& binding : bindings) {
        bool already_collected = false;
        for (const SemanticAction collected : default_actions) {
            if (collected == binding.action) {
                already_collected = true;
                break;
            }
        }
        if (!already_collected) {
            default_actions.push_back(binding.action);
        }
    }
    assert(default_actions.size() == 7);
    // 表から得た各操作について、操作名の空でなさと往復を確認する。
    for (const SemanticAction action : default_actions) {
        const std::string_view name = semantic_action_name(action);
        assert(!name.empty());
        assert(semantic_action_from_name(name) == action);
    }

    return 0;
}
