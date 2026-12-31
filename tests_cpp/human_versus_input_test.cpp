#include "view/cpu_autoplay.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/runtime/input_bindings.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace kadoka::tetris;
using runtime::SemanticAction;

namespace {

// 人間対 CPU の入力テスト。SDL の窓は使わず、既定のキー割当（input_bindings）から
// view::advance_human_versus_frame までを純関数の範囲で確かめる。
// 盤面の結果（左右・回転・ハードドロップ）と、CPU（player 1）の独立性を対象にする。

using Queues = std::array<std::deque<SemanticAction>, 2>;
using PlanIds = std::array<std::optional<std::uint64_t>, 2>;

/*
{
  "責務": { "keys_to_actions": "キー名の列を、既定のキー割当でプレイヤーの意味操作の列へ変換する" },
  "処理": [
    "キー名を順に action_for_key へ渡す",
    "割り当てのあるキーだけ、届いた順に操作列へ追加する"
  ],
  "引数": {
    "player": "キーを押したプレイヤー番号（0 または 1）",
    "keys": "押したキー名の列（届いた順）"
  },
  "戻り値": { "actions": "変換した意味操作の列。届いた順を保つ" },
  "エラー": { "std::runtime_error": "割り当てのないキー名が含まれる（テストの入力が誤っている）" }
}
*/
std::vector<SemanticAction> keys_to_actions(std::size_t player, const std::vector<std::string_view>& keys) {
    std::vector<SemanticAction> actions;
    for (const std::string_view key : keys) {
        // 割り当てが無いキーは、テストの入力が誤っているため例外にする
        const std::optional<SemanticAction> action = runtime::action_for_key(player, key);
        if (!action.has_value()) {
            throw std::runtime_error("キーの割り当てが無い");
        }
        actions.push_back(*action);
    }
    return actions;
}

/*
{
  "責務": { "count_cells": "盤面の占有セルの数を数える。副作用はない" },
  "処理": [
    "全行・全列を走査する",
    "占有されているセルを1件ずつ数える"
  ],
  "引数": { "board": "数える盤面。変更しない" },
  "戻り値": { "count": "占有セルの数" }
}
*/
int count_cells(const Board& board) {
    int count = 0;
    for (int y = 0; y < board.height(); ++y) {
        for (int x = 0; x < board.width(); ++x) {
            count += board.occupied(x, y) ? 1 : 0;
        }
    }
    return count;
}

/*
{
  "責務": { "same_player_state": "2つの対戦の、指定プレイヤーの状態（盤面・集計・操作中のミノ・操作列・ロック ID）が一致するかを返す" },
  "処理": [
    "ロック数・ライン数・敗北の有無を比べる",
    "操作中のミノの種類・位置・回転を比べる",
    "盤面の全セルを比べる",
    "操作列とロック ID を比べる"
  ],
  "引数": {
    "a": "比較する1つ目の対戦。変更しない",
    "b": "比較する2つ目の対戦。変更しない",
    "player": "比べるプレイヤー番号（0 または 1）",
    "queue_a": "1つ目の操作列。変更しない",
    "queue_b": "2つ目の操作列。変更しない",
    "plan_a": "1つ目のロック ID。変更しない",
    "plan_b": "2つ目のロック ID。変更しない"
  },
  "戻り値": { "same": "一致すれば true" },
  "副作用": "なし"
}
*/
bool same_player_state(const VersusSession& a, const VersusSession& b, int player, const Queues& queue_a,
                       const Queues& queue_b, const PlanIds& plan_a, const PlanIds& plan_b) {
    const GameState& ga = a.game(player);
    const GameState& gb = b.game(player);
    const auto index = static_cast<std::size_t>(player);
    if (ga.pieces_locked() != gb.pieces_locked() || ga.lines() != gb.lines() || ga.game_over() != gb.game_over()) {
        return false;
    }
    if (ga.active().kind != gb.active().kind || ga.active().x != gb.active().x || ga.active().y != gb.active().y ||
        ga.active().rotation != gb.active().rotation) {
        return false;
    }
    for (int y = 0; y < ga.board().height(); ++y) {
        for (int x = 0; x < ga.board().width(); ++x) {
            if (ga.board().occupied(x, y) != gb.board().occupied(x, y)) {
                return false;
            }
        }
    }
    return queue_a[index] == queue_b[index] && plan_a[index] == plan_b[index];
}

/*
{
  "責務": { "test_default_keys_map_to_player0": "既定のキー割当で、player 0 の左・右・回転・ソフトドロップ・ハードドロップ・ホールドのキーが対応する操作になることを確かめる" },
  "処理": [
    "player 0 の既定のキー名を操作へ変換し、対応する意味操作と一致するか調べる",
    "player 1 のキー名（a）は player 0 の割り当てとして見つからないことを調べる",
    "player 0 の左右が player 1 のキーと混ざらないことを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。標準出力へ何も出さず、失敗は assert で止まる"
}
*/
void test_default_keys_map_to_player0() {
    assert((keys_to_actions(0, {"left"}) == std::vector<SemanticAction>{SemanticAction::MoveLeft}));
    assert((keys_to_actions(0, {"right"}) == std::vector<SemanticAction>{SemanticAction::MoveRight}));
    assert((keys_to_actions(0, {"up"}) == std::vector<SemanticAction>{SemanticAction::RotateClockwise}));
    assert((keys_to_actions(0, {"z"}) == std::vector<SemanticAction>{SemanticAction::RotateCounterClockwise}));
    assert((keys_to_actions(0, {"down"}) == std::vector<SemanticAction>{SemanticAction::SoftDrop}));
    assert((keys_to_actions(0, {"space"}) == std::vector<SemanticAction>{SemanticAction::HardDrop}));
    assert((keys_to_actions(0, {"c"}) == std::vector<SemanticAction>{SemanticAction::Hold}));

    // player 1 のキー（a）は player 0 には割り当てが無い
    assert(!runtime::action_for_key(0, "a").has_value());
    // player 0 のキーは player 1 には割り当てが無い
    assert(!runtime::action_for_key(1, "left").has_value());
}

/*
{
  "責務": { "test_left_right_keys_move_player0": "既定の左右のキーが、player 0 の操作中のミノの列だけを動かすことを確かめる" },
  "処理": [
    "初期状態の player 0 の列を記録する",
    "left を1回押したフレームで、列が1つ左へ動くことを調べる",
    "right を2回押したフレームで、列が1つ右へ戻り、さらに1つ右へ動くことを調べる",
    "player 0 のロック数が増えていないことを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。内部の対戦だけを進める"
}
*/
void test_left_right_keys_move_player0() {
    VersusSession session(GameState(7), GameState(7), 7);
    Queues queue{};
    PlanIds plan{};
    const int x_start = session.game(0).active().x;

    view::advance_human_versus_frame(session, keys_to_actions(0, {"left"}), queue, plan);
    assert(session.game(0).active().x == x_start - 1);
    assert(session.game(0).pieces_locked() == 0);

    view::advance_human_versus_frame(session, keys_to_actions(0, {"right", "right"}), queue, plan);
    assert(session.game(0).active().x == x_start + 1);
    assert(session.game(0).pieces_locked() == 0);
}

/*
{
  "責務": { "test_rotate_keys_rotate_player0": "既定の回転のキー（up と z）が、player 0 の操作中のミノを時計回り・反時計回りに1段回すことを確かめる" },
  "処理": [
    "初期状態の回転数を記録する",
    "up を1回押したフレームで、回転数が時計回りに1段進むことを4を法として調べる",
    "z を1回押したフレームで、回転数が元の値に戻ることを4を法として調べる",
    "player 0 のロック数が増えていないことを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。内部の対戦だけを進める"
}
*/
void test_rotate_keys_rotate_player0() {
    VersusSession session(GameState(7), GameState(7), 7);
    Queues queue{};
    PlanIds plan{};
    const int rotation_start = session.game(0).active().rotation;

    view::advance_human_versus_frame(session, keys_to_actions(0, {"up"}), queue, plan);
    assert(((session.game(0).active().rotation - rotation_start) % 4 + 4) % 4 == 1);
    assert(session.game(0).pieces_locked() == 0);

    view::advance_human_versus_frame(session, keys_to_actions(0, {"z"}), queue, plan);
    assert(((session.game(0).active().rotation - rotation_start) % 4 + 4) % 4 == 0);
    assert(session.game(0).pieces_locked() == 0);
}

/*
{
  "責務": { "test_space_key_hard_drops_player0": "既定のハードドロップのキー（space）が、player 0 の盤面へ1個のミノを固定することを確かめる" },
  "処理": [
    "空の盤面で、player 0 と player 1 の占有セル数が0であることを確かめる",
    "space を1回押したフレームで、player 0 のロック数が1、占有セルが4になることを調べる",
    "同じフレームの CPU の1手では player 1 のロック数が増えないことを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。内部の対戦だけを進める"
}
*/
void test_space_key_hard_drops_player0() {
    VersusSession session(GameState(7), GameState(7), 7);
    Queues queue{};
    PlanIds plan{};
    assert(count_cells(session.game(0).board()) == 0);
    assert(count_cells(session.game(1).board()) == 0);

    view::advance_human_versus_frame(session, keys_to_actions(0, {"space"}), queue, plan);

    assert(session.game(0).pieces_locked() == 1);
    assert(count_cells(session.game(0).board()) == 4);
    assert(session.game(1).pieces_locked() == 0);
}

/*
{
  "責務": { "test_cpu_independent_of_human_moves": "人間が左右・回転のキーだけを押す場合、CPU（player 1）の状態が人間の入力の有無で変わらないことを確かめる" },
  "処理": [
    "同じシードの2つの対戦を用意し、一方は人間の入力なし、他方は left・up・right・z を循環して押す",
    "各フレームで player 1 の状態（盤面・集計・操作中のミノ・操作列・ロック ID）が一致することを調べる",
    "最後に player 0 の操作中のミノが違うことを調べ、人間の入力が実際に届いていたことを確かめる",
    "CPU が実際に置いていることを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。内部の対戦だけを進める",
  "補足": [
    "人間が固定（space）を押すと、CPU は相手の列高を見るため結果が変わりうる。このテストは固定を含まない入力に限る"
  ]
}
*/
void test_cpu_independent_of_human_moves() {
    VersusSession without_human(GameState(7), GameState(7), 7);
    VersusSession with_human(GameState(7), GameState(7), 7);
    Queues queue_without{};
    Queues queue_with{};
    PlanIds plan_without{};
    PlanIds plan_with{};

    const std::vector<std::vector<std::string_view>> script{
        {"left"}, {"up"}, {"right"}, {"z"}, {"left", "up"}, {"right"},
    };

    for (int frame = 0; frame < 40; ++frame) {
        const std::vector<std::string_view>& keys = script[static_cast<std::size_t>(frame) % script.size()];
        view::advance_human_versus_frame(without_human, {}, queue_without, plan_without);
        view::advance_human_versus_frame(with_human, keys_to_actions(0, keys), queue_with, plan_with);
        assert(same_player_state(without_human, with_human, 1, queue_without, queue_with, plan_without, plan_with));
    }

    // 人間の入力が player 0 へ届いていたことを確かめる（操作中のミノの位置が違う）
    assert(without_human.game(0).active().x != with_human.game(0).active().x ||
           without_human.game(0).active().rotation != with_human.game(0).active().rotation);
    // CPU が実際に動いていたことを確かめる（空の比較で済ませない）
    assert(with_human.game(1).pieces_locked() > 0);
}

} // namespace

int main() {
    test_default_keys_map_to_player0();
    test_left_right_keys_move_player0();
    test_rotate_keys_rotate_player0();
    test_space_key_hard_drops_player0();
    test_cpu_independent_of_human_moves();
    return 0;
}
