#include "view/cpu_autoplay.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

using namespace kadoka::tetris;
using runtime::SemanticAction;

namespace {

// 人間対 CPU の統合テスト。SDL の窓は使わず、advance_human_versus_frame を直接呼ぶ。
// 既存の cpu_autoplay_test.cpp と重複する単体の確認（壁・Hold・敗北後の停止）は含めず、
// 「人間の操作」「CPU の1手」「決定性」を1つの対戦の流れとして確かめる。

using Queues = std::array<std::deque<SemanticAction>, 2>;
using PlanIds = std::array<std::optional<std::uint64_t>, 2>;

} // namespace

int main() {
    // 同じシードと同じ人間の操作列で2回進めると、両プレイヤーの盤面・ライン数・置いたミノ数・操作列が一致する
    {
        // フレームごとに決まる人間の操作列（キーの押し方の代わり）。HardDrop を混ぜて盤面を変える
        const auto script = [](int frame) {
            std::vector<SemanticAction> actions;
            if (frame % 7 == 0)
                actions.push_back(SemanticAction::MoveLeft);
            if (frame % 11 == 3)
                actions.push_back(SemanticAction::RotateClockwise);
            if (frame % 13 == 5)
                actions.push_back(SemanticAction::MoveRight);
            if (frame % 40 == 39)
                actions.push_back(SemanticAction::HardDrop);
            return actions;
        };

        VersusSession first_session(GameState(11), GameState(11), 11);
        VersusSession second_session(GameState(11), GameState(11), 11);
        Queues first_queue{};
        Queues second_queue{};
        PlanIds first_plan{};
        PlanIds second_plan{};

        for (int frame = 0; frame < 200; ++frame) {
            const std::vector<SemanticAction> human = script(frame);
            view::advance_human_versus_frame(first_session, human, first_queue, first_plan);
            view::advance_human_versus_frame(second_session, human, second_queue, second_plan);
        }

        for (int player = 0; player < 2; ++player) {
            const auto index = static_cast<std::size_t>(player);
            const GameState& a = first_session.game(player);
            const GameState& b = second_session.game(player);
            assert(a.pieces_locked() == b.pieces_locked());
            assert(a.lines() == b.lines());
            assert(a.game_over() == b.game_over());
            assert(a.active().x == b.active().x);
            assert(a.active().y == b.active().y);
            assert(a.active().rotation == b.active().rotation);
            assert(first_queue[index] == second_queue[index]);
            assert(first_plan[index] == second_plan[index]);
        }
        // 人間の HardDrop と CPU の操作が、どちらも実際に盤面を進めている（空の確認で済ませない）
        assert(first_session.game(0).pieces_locked() > 0);
        assert(first_session.game(1).pieces_locked() > 0);
    }

    // 人間の左右移動は、同じフレームで player 0 の操作中ミノの x に反映され、CPU（player 1）は1件だけ進む
    {
        VersusSession session(GameState(7), GameState(7), 7);
        Queues queue{};
        PlanIds plan{};
        const std::vector<SemanticAction> expected = view::cpu_versus_actions(session, 1);
        assert(expected.size() >= 2);
        const int x_before = session.game(0).active().x;

        view::advance_human_versus_frame(session, {SemanticAction::MoveLeft, SemanticAction::MoveLeft}, queue, plan);

        assert(session.game(0).active().x == x_before - 2);
        assert(queue[1].size() == expected.size() - 1);
        assert(queue[1].front() == expected[1]);
        assert(session.game(1).pieces_locked() == 0);
        assert(queue[0].empty());
        assert(!plan[0].has_value());
    }

    // 人間の HardDrop は player 0 の盤面に反映される（空の盤面に4セル積み、置いたミノ数が1増える）。CPU の1手目では置かれない
    {
        VersusSession session(GameState(7), GameState(7), 7);
        Queues queue{};
        PlanIds plan{};
        const auto count_cells = [](const Board& board) {
            int count = 0;
            for (int y = 0; y < board.height(); ++y) {
                for (int x = 0; x < board.width(); ++x) {
                    count += board.occupied(x, y) ? 1 : 0;
                }
            }
            return count;
        };
        assert(count_cells(session.game(0).board()) == 0);

        view::advance_human_versus_frame(session, {SemanticAction::HardDrop}, queue, plan);

        assert(session.game(0).pieces_locked() == 1);
        assert(count_cells(session.game(0).board()) == 4);
        assert(session.game(1).pieces_locked() == 0);
        assert(count_cells(session.game(1).board()) == 0);
    }

    // 人間が何も操作しないフレームでも、CPU（player 1）は操作列を1件ずつ進み、列の長さ分のフレーム後に1手置く。player 0 は変わらない
    {
        VersusSession session(GameState(7), GameState(7), 7);
        Queues queue{};
        PlanIds plan{};
        const std::size_t steps = view::cpu_versus_actions(session, 1).size();
        assert(steps >= 2);

        // 最後の HardDrop の1つ手前まで進めても、まだ置かれていない
        for (std::size_t frame = 0; frame + 1 < steps; ++frame) {
            view::advance_human_versus_frame(session, {}, queue, plan);
        }
        assert(session.game(1).pieces_locked() == 0);
        assert(queue[1].size() == 1);
        assert(session.game(0).pieces_locked() == 0);

        // 最後の1件（HardDrop）で CPU の1手が置かれ、操作列が空になる
        view::advance_human_versus_frame(session, {}, queue, plan);
        assert(session.game(1).pieces_locked() == 1);
        assert(queue[1].empty());
        assert(session.game(0).pieces_locked() == 0);
    }

    return 0;
}
