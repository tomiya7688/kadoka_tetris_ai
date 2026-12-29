#include "view/cpu_autoplay.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/tetromino.hpp"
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

/*
{
  "責務": { "make_next": "テスト用のネクストのミノ列（T、I、O の順）を作る" },
  "処理": ["固定の3件を並べたベクタを返す"],
  "戻り値": { "next": "ネクストのミノ列" },
  "副作用": { "なし": "外部状態を変更しない" },
  "補足": ["入力を決まった値にして、テストの結果が毎回同じになるようにする"]
}
*/
std::vector<PieceType> make_next() {
    return {PieceType::T, PieceType::I, PieceType::O};
}

/*
{
  "責務": { "FrameRig": "対戦の1フレーム進行テスト用に、セッションと CPU の操作列・計画ロック ID をまとめて保持する" },
  "フィールド": {
    "session": "両プレイヤーの対戦セッション",
    "queue": "プレイヤーごとの残り操作列（advance_cpu_versus_frame が更新する）",
    "plan_lock_id": "プレイヤーごとに操作列を作った時のロック ID（advance_cpu_versus_frame が更新する）"
  },
  "補足": ["main_sdl.cpp の VersusCpuState と同じ形の状態を持つ"]
}
*/
struct FrameRig {
    VersusSession session;
    std::array<std::deque<SemanticAction>, 2> queue{};
    std::array<std::optional<std::uint64_t>, 2> plan_lock_id{};
};

/*
{
  "責務": { "make_rig": "同じシードから対戦の進行テスト用の FrameRig を作る" },
  "処理": ["両プレイヤーの GameState を同じシードで作る", "FrameRig へ対戦セッションを入れて返す"],
  "引数": { "seed": "盤面のミノ順を決めるシード" },
  "戻り値": { "rig": "新しい FrameRig" },
  "副作用": { "なし": "外部状態を変更しない" },
  "補足": ["同じシードなら同じ結果になることを、決定性のテストで使う"]
}
*/
FrameRig make_rig(std::uint64_t seed) {
    return FrameRig{VersusSession(GameState(seed), GameState(seed), seed), {}, {}};
}

/*
{
  "責務": { "advance_rig": "FrameRig の1フレームを、CPU の強さ既定値で進める" },
  "処理": ["advance_cpu_versus_frame を rig の状態で1回呼ぶ"],
  "引数": { "rig": "進める対象の FrameRig（状態が変わる）" },
  "戻り値": { "なし": "状態の更新のみを行う" },
  "副作用": { "rig": "盤面・操作列・計画ロック ID が1フレーム分変わる" },
  "補足": ["テストで同じ呼び出しを繰り返すための薄いラッパー"]
}
*/
void advance_rig(FrameRig& rig) {
    view::advance_cpu_versus_frame(rig.session, rig.queue, rig.plan_lock_id);
}

/*
{
  "責務": { "advance_human_rig": "FrameRig の1フレームを、人間の操作列と CPU の強さ既定値で進める（人間対 CPU の表示と同じ呼び出し）" },
  "処理": ["advance_human_versus_frame を rig の状態と人間の操作列で1回呼ぶ"],
  "引数": {
    "rig": "進める対象の FrameRig（状態が変わる）",
    "human_actions": "このフレームに届いた人間の意味操作（届いた順）"
  },
  "戻り値": { "なし": "状態の更新のみを行う" },
  "副作用": { "rig": "盤面・操作列・計画ロック ID が1フレーム分変わる" },
  "補足": ["テストで人間対 CPU の1フレームを繰り返すための薄いラッパー"]
}
*/
void advance_human_rig(FrameRig& rig, const std::vector<SemanticAction>& human_actions) {
    view::advance_human_versus_frame(rig.session, human_actions, rig.queue, rig.plan_lock_id);
}

/*
{
  "責務": { "board_signature": "盤面の占有状態を行ごとに並べた数値列にし、盤面の一致を比べられるようにする" },
  "処理": ["全セルを上から順に走査し、占有なら 1、空なら 0 を並べる"],
  "引数": { "board": "調べる盤面。変更しない" },
  "戻り値": { "signature": "占有状態の列" },
  "副作用": { "なし": "盤面を変更しない" },
  "補足": ["決定性のテストで、2つの盤面が同じかを比べるために使う"]
}
*/
std::vector<int> board_signature(const Board& board) {
    std::vector<int> signature;
    for (int y = 0; y < board.height(); ++y) {
        for (int x = 0; x < board.width(); ++x) {
            signature.push_back(board.occupied(x, y) ? 1 : 0);
        }
    }
    return signature;
}

/*
{
  "責務": { "flood_to_game_over": "指定プレイヤーの盤面におじゃまを積み、ゲームオーバーにする" },
  "処理": ["穴が1つの行を繰り返し押し込み、game_over になったら止める", "上限回数まで押しても終わらなければ、テストが失敗するよう assert する"],
  "引数": {
    "session": "対戦セッション。指定プレイヤーの盤面を変える",
    "player": "ゲームオーバーにするプレイヤー番号（0 または 1）"
  },
  "戻り値": { "なし": "状態の更新のみを行う" },
  "副作用": { "session": "指定プレイヤーの盤面と game_over が変わる" },
  "補足": ["GameState::add_garbage はあふれると game_over にする。おじゃまの穴は毎回同じ列にして決定的にする"]
}
*/
void flood_to_game_over(VersusSession& session, int player) {
    const std::vector<int> hole{0};
    for (int i = 0; i < 100 && !session.game(player).game_over(); ++i) {
        (void)session.game(player).add_garbage(hole);
    }
    assert(session.game(player).game_over());
}

/*
{
  "責務": { "run_cpu_until_piece_limit": "CPU 対 CPU の対戦を、両者の配置数が上限に達するまで1フレームずつ進める（SDL の --versus と同じ強さ）" },
  "処理": [
    "両者の操作列とロック ID を空で用意する",
    "両者の配置数が上限に達するか、どちらかが game_over になるまで advance_cpu_versus_frame を呼ぶ",
    "フレーム数に上限を置き、超えたらテストが失敗するよう assert する"
  ],
  "引数": {
    "session": "対戦セッション。両者の盤面が進む",
    "limit": "各プレイヤーの配置上限（ピース数）"
  },
  "戻り値": { "なし": "状態の更新のみを行う" },
  "副作用": { "session": "両者の盤面・配置数・game_over が進む" },
  "補足": ["CPU の操作は決定的なので、同じ seed なら毎回同じ結果になる", "途中で game_over になった場合は、呼び出し側のテストが失敗する（上限に達する前に負けない seed を使う）"]
}
*/
void run_cpu_until_piece_limit(VersusSession& session, int limit) {
    std::array<std::deque<SemanticAction>, 2> queue{};
    std::array<std::optional<std::uint64_t>, 2> plan_lock_id{};
    const auto reached = [&session, limit]() {
        return static_cast<int>(session.game(0).pieces_locked()) >= limit &&
               static_cast<int>(session.game(1).pieces_locked()) >= limit;
    };
    for (int frame = 0; frame < 200000 && !reached() && !session.game(0).game_over() && !session.game(1).game_over();
         ++frame) {
        view::advance_cpu_versus_frame(session, queue, plan_lock_id, CpuStrength::Easy);
    }
}

} // namespace

int main() {
    // 空の盤面で、操作列が1つ以上返り、最後が HardDrop になる
    {
        const Board board{};
        const ActivePiece active{PieceType::T, 3, 0, 0};
        const std::vector<SemanticAction> actions = view::cpu_autoplay_actions(board, active, make_next());
        assert(!actions.empty());
        assert(actions.back() == SemanticAction::HardDrop);
    }

    // 同じ入力には同じ操作列を返す（決定的であること）
    {
        const Board board{};
        const ActivePiece active{PieceType::L, 3, 0, 0};
        const std::vector<PieceType> next = make_next();
        const std::vector<SemanticAction> first = view::cpu_autoplay_actions(board, active, next);
        const std::vector<SemanticAction> second = view::cpu_autoplay_actions(board, active, next);
        assert(first == second);
    }

    // 強さを Easy にしても、空の盤面では操作列が1つ以上返る
    {
        const Board board{};
        const ActivePiece active{PieceType::S, 3, 0, 0};
        const std::vector<SemanticAction> actions =
            view::cpu_autoplay_actions(board, active, make_next(), CpuStrength::Easy);
        assert(!actions.empty());
        assert(actions.back() == SemanticAction::HardDrop);
    }

    // 同じシードで同じ回数だけフレームを進めると、盤面・ライン数・置いたミノ数が一致する（決定的に進む）
    {
        FrameRig first = make_rig(7);
        FrameRig second = make_rig(7);
        for (int frame = 0; frame < 300; ++frame) {
            advance_rig(first);
            advance_rig(second);
        }
        for (int player = 0; player < 2; ++player) {
            const auto index = static_cast<std::size_t>(player);
            assert(first.session.game(player).pieces_locked() == second.session.game(player).pieces_locked());
            assert(first.session.game(player).lines() == second.session.game(player).lines());
            assert(board_signature(first.session.game(player).board()) ==
                   board_signature(second.session.game(player).board()));
            assert(first.queue[index] == second.queue[index]);
        }
    }

    // 1フレームで操作は1つだけ適用される。残りの操作列は、作り直した列の先頭を除いた分になる
    {
        FrameRig rig = make_rig(7);
        const std::vector<SemanticAction> expected = view::cpu_versus_actions(rig.session, 0);
        assert(expected.size() >= 2);
        advance_rig(rig);
        assert(rig.queue[0].size() == expected.size() - 1);
        assert(rig.queue[0].front() == expected[1]);
        assert(rig.plan_lock_id[0].has_value());
    }

    // 操作を繰り返すと置いたミノ数が増え、ゲームオーバーにならずに進む
    {
        FrameRig rig = make_rig(7);
        const std::uint64_t before = rig.session.game(0).pieces_locked();
        for (int frame = 0; frame < 500 && !rig.session.game(0).game_over(); ++frame) {
            advance_rig(rig);
        }
        assert(rig.session.game(0).pieces_locked() > before);
        assert(!rig.session.game(0).game_over());
        assert(!rig.session.result(0).defeated);
    }

    // ゲームオーバーの盤面は操作しない。操作列を捨て、置いたミノ数は増えず、敗北として検出される
    {
        FrameRig rig = make_rig(7);
        flood_to_game_over(rig.session, 0);
        const std::uint64_t locked_before = rig.session.game(0).pieces_locked();
        advance_rig(rig);
        assert(rig.queue[0].empty());
        assert(rig.session.game(0).pieces_locked() == locked_before);
        assert(rig.session.result(0).defeated);
    }

    // 人間の操作は player 0 の盤面に反映される（左移動で操作中のミノの x が1減り、CPU の操作は player 0 に入らない）
    {
        FrameRig rig = make_rig(7);
        const int x_before = rig.session.game(0).active().x;
        advance_human_rig(rig, {SemanticAction::MoveLeft});
        assert(rig.session.game(0).active().x == x_before - 1);
        assert(rig.queue[0].empty());
        assert(!rig.plan_lock_id[0].has_value());
        assert(rig.session.game(0).pieces_locked() == 0);
    }

    // 人間が操作しないフレームでも、CPU（player 1）の操作は従来どおり1件ずつ進み、player 0 の盤面は変わらない
    {
        FrameRig rig = make_rig(7);
        const std::vector<SemanticAction> expected = view::cpu_versus_actions(rig.session, 1);
        assert(expected.size() >= 2);
        const std::vector<int> before = board_signature(rig.session.game(0).board());
        advance_human_rig(rig, {});
        assert(rig.queue[1].size() == expected.size() - 1);
        assert(rig.queue[1].front() == expected[1]);
        assert(rig.plan_lock_id[1].has_value());
        assert(board_signature(rig.session.game(0).board()) == before);
        assert(rig.session.game(0).pieces_locked() == 0);
    }

    // 置けない時の停止: 人間が敗北した後は、ハードドロップなどの操作を無視する（盤面と置いたミノ数が変わらず、敗北として検出される）
    {
        FrameRig rig = make_rig(7);
        flood_to_game_over(rig.session, 0);
        const std::uint64_t locked_before = rig.session.game(0).pieces_locked();
        advance_human_rig(rig, {SemanticAction::HardDrop, SemanticAction::MoveLeft});
        assert(rig.session.game(0).pieces_locked() == locked_before);
        assert(rig.session.result(0).defeated);
    }

    // 置けない時の停止: CPU（player 1）が敗北していれば、CPU は操作列を捨てて何もしない。人間の操作は従来どおり反映される
    {
        FrameRig rig = make_rig(7);
        flood_to_game_over(rig.session, 1);
        const int x_before = rig.session.game(0).active().x;
        advance_human_rig(rig, {SemanticAction::MoveLeft});
        assert(rig.queue[1].empty());
        assert(rig.session.game(0).active().x == x_before - 1);
        assert(rig.session.result(1).defeated);
    }

    // 壁に当たる移動と、対戦で使わない Hold は無視され、例外にならず盤面も壊れない
    {
        FrameRig rig = make_rig(7);
        std::vector<SemanticAction> pushes(20, SemanticAction::MoveLeft);
        pushes.push_back(SemanticAction::Hold);
        advance_human_rig(rig, pushes);
        const int x_at_wall = rig.session.game(0).active().x;
        advance_human_rig(rig, {SemanticAction::MoveLeft, SemanticAction::Hold});
        assert(rig.session.game(0).active().x == x_at_wall);
        assert(!rig.session.game(0).game_over());
    }

    // 両者が配置上限（kVersusMaxPieces）に達し、同時に決着しなければ DRAW（引き分け）になる。上限の1つ先では未決定のまま
    {
        VersusSession session(GameState(2), GameState(1002), 2);
        run_cpu_until_piece_limit(session, view::kVersusMaxPieces);
        assert(!session.game(0).game_over());
        assert(!session.game(1).game_over());
        assert(static_cast<int>(session.game(0).pieces_locked()) >= view::kVersusMaxPieces);
        assert(static_cast<int>(session.game(1).pieces_locked()) >= view::kVersusMaxPieces);
        const VersusSession::MatchResult match = session.outcome(view::kVersusMaxPieces);
        assert(match.status == VersusSession::MatchStatus::draw);
        assert(!match.winner.has_value());
        assert(session.outcome(view::kVersusMaxPieces + 1).status == VersusSession::MatchStatus::undecided);
    }

    // 上限に達した後に片方が KO になったら、引き分けではなく KO した側の負け（もう一方が勝者）になる
    {
        VersusSession session(GameState(2), GameState(1002), 2);
        run_cpu_until_piece_limit(session, view::kVersusMaxPieces);
        assert(!session.game(1).game_over());
        flood_to_game_over(session, 1);
        const VersusSession::MatchResult match = session.outcome(view::kVersusMaxPieces);
        assert(match.status == VersusSession::MatchStatus::winner);
        assert(match.winner.has_value() && *match.winner == 0);
    }

    return 0;
}
