#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/observation.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace kadoka::tetris;
using namespace kadoka::tetris::runtime;

namespace {

// ABI v1 の盤面は 10x20 固定（c_api.cpp の index y * 10 + x と locked_cells[200] に対応）。
constexpr int kAbiWidth = 10;
constexpr int kAbiHeight = 20;
// ABI v1 のネクストは先頭5件だけを書き出す。
constexpr std::size_t kAbiNextCount = 5;

// kt_observation の項目の型幅を固定する。項目が消えたり幅が変わるとコンパイルで落ちる。
static_assert(sizeof(kt_observation::tick) == sizeof(std::uint64_t));
static_assert(sizeof(kt_observation::pieces_locked) == sizeof(std::uint64_t));
static_assert(sizeof(kt_observation::active_kind) == sizeof(std::int32_t));
static_assert(sizeof(kt_observation::active_x) == sizeof(std::int32_t));
static_assert(sizeof(kt_observation::active_y) == sizeof(std::int32_t));
static_assert(sizeof(kt_observation::active_rotation) == sizeof(std::int32_t));
static_assert(sizeof(kt_observation::hold_kind) == sizeof(std::int32_t));
static_assert(sizeof(kt_observation::lines) == sizeof(std::int32_t));
static_assert(sizeof(kt_observation::combo) == sizeof(std::int32_t));
static_assert(sizeof(kt_observation::next_pieces) == kAbiNextCount * sizeof(std::int32_t));
static_assert(sizeof(kt_observation::hold_used) == sizeof(std::uint32_t));
static_assert(sizeof(kt_observation::game_over) == sizeof(std::uint32_t));
static_assert(sizeof(kt_observation::back_to_back_active) == sizeof(std::uint32_t));
static_assert(sizeof(kt_observation::locked_cells) == kAbiWidth * kAbiHeight);
static_assert(sizeof(kt_observation::active_cells) == kAbiWidth * kAbiHeight);

// {
//   責務: [公開観測（PlayerObservation）の項目と kt_observation の項目の対応を一覧にする]
//   処理: [1: 公開側の項目名を左に置く 2: 対応する kt_observation の項目名を右に置く 3: 対応がない項目は空文字にし、理由を別の検査で固定する]
//   フィールド: [public_name: PlayerObservation 側の項目の名前 abi_name: kt_observation 側の項目の名前（対応なしは空）]
//   補足: [PlayerObservation は反射できないため、この一覧は手で保守する。値の一致は c_api_test の check_snapshot が検査する]
// }
struct FieldMapping {
    std::string_view public_name;
    std::string_view abi_name;
};

constexpr FieldMapping kFieldMappings[] = {
    {"board.width", ""},  // 盤面幅は ABI 固定値 10 に含まれる（設計どおり）
    {"board.height", ""}, // 盤面高は ABI 固定値 20 に含まれる（設計どおり）
    {"board.locked_cells", "locked_cells"},
    {"board.active_cells", "active_cells"},
    {"active_piece.kind", "active_kind"},
    {"active_piece.x", "active_x"},
    {"active_piece.y", "active_y"},
    {"active_piece.rotation", "active_rotation"},
    {"hold_piece", "hold_kind"},
    {"hold_used", "hold_used"},
    {"next_pieces", "next_pieces"},
    {"game_over", "game_over"},
    {"lines", "lines"},
    {"combo", "combo"},
    {"back_to_back_active", "back_to_back_active"},
    {"pieces_locked", "pieces_locked"},
};

// {
//   責務: [kt_observation にだけある項目を一覧にする（公開観測には無い、設計どおりの差分）]
//   処理: [runtime 全体の tick は、プレイヤー単位の PlayerObservation に含まれないため ABI 側だけに置く]
//   フィールド: [abi_name: kt_observation 側の項目名 reason: 公開観測に無い理由]
// }
struct AbiOnlyField {
    std::string_view abi_name;
    std::string_view reason;
};

constexpr AbiOnlyField kAbiOnlyFields[] = {
    {"tick", "runtime 全体の時刻で、プレイヤー単位の観測ではないため"},
};

// {
//   責務: [公開観測の項目が、対応表か設計どおりの差分のどちらかに必ず入っていることを確かめる]
//   処理: [1: 対応表の公開側の名前が空でないことを確かめる 2: 対応なしの項目が盤面の寸法2件だけであることを確かめる 3: ABI 側だけの項目が tick だけであることを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
// }
void check_field_inventory() {
    std::size_t unmapped = 0;
    for (const FieldMapping& mapping : kFieldMappings) {
        assert(!mapping.public_name.empty());
        if (mapping.abi_name.empty()) {
            ++unmapped;
            assert(mapping.public_name == "board.width" || mapping.public_name == "board.height");
        }
    }
    assert(unmapped == 2);
    assert(std::size(kAbiOnlyFields) == 1);
    assert(kAbiOnlyFields[0].abi_name == "tick");
}

// {
//   責務: [公開観測の1件が ABI の固定幅と件数の制約に収まることを確かめる]
//   処理: [1: 盤面寸法が 10x20 であることを確かめる 2: ネクストが ABI の5件以上あることを確かめる 3: 各セルが盤面内にあることを確かめる 4: 操作中のミノの有無と game_over が一致することを確かめる]
//   引数: [observation: GameState から作った公開観測]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
// }
void check_abi_bounds(const PlayerObservation& observation) {
    assert(observation.board.width == kAbiWidth);
    assert(observation.board.height == kAbiHeight);
    assert(observation.next_pieces.size() >= kAbiNextCount);
    for (const Position cell : observation.board.locked_cells) {
        assert(cell.x >= 0 && cell.x < kAbiWidth && cell.y >= 0 && cell.y < kAbiHeight);
    }
    for (const Position cell : observation.board.active_cells) {
        assert(cell.x >= 0 && cell.x < kAbiWidth && cell.y >= 0 && cell.y < kAbiHeight);
    }
    assert(observation.active_piece.has_value() == !observation.game_over);
    if (observation.game_over) {
        assert(observation.board.active_cells.empty());
    }
}

// {
//   責務: [開始状態から終了まで進めた各局面で、公開観測が ABI の制約を満たすことを確かめる]
//   処理: [1: 既定の GameState を作る 2: 毎回 hard_drop し、終了するまで観測を検査する 3: 終了時に active_piece が無いことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
// }
void check_abi_bounds_through_game() {
    GameState game(41, kAbiWidth, kAbiHeight);
    check_abi_bounds(observe_player(game));
    for (int step = 0; step < 400 && !game.game_over(); ++step) {
        (void)game.hard_drop();
        check_abi_bounds(observe_player(game));
    }
    assert(game.game_over());
    assert(!observe_player(game).active_piece.has_value());
}

// {
//   責務: [2つの PlayerObservation が公開項目として同じかを比べる]
//   処理: [1: 盤面の固定セルと操作中セルを比べる 2: 操作中のミノの有無と中身を比べる 3: ホールド・ネクスト・集計値を比べる]
//   引数: [left: 比べる観測の1つ right: 比べるもう1つの観測]
//   戻り値: [全項目が同じなら true、1つでも違えば false]
//   補足: [PlayerObservation に == が無いため手で比べる。項目を増やしたら、ここにも足す]
// }
bool same_observation(const PlayerObservation& left, const PlayerObservation& right) {
    if (left.board.width != right.board.width || left.board.height != right.board.height) {
        return false;
    }
    if (left.board.locked_cells != right.board.locked_cells || left.board.active_cells != right.board.active_cells) {
        return false;
    }
    if (left.active_piece.has_value() != right.active_piece.has_value()) {
        return false;
    }
    if (left.active_piece.has_value() &&
        (left.active_piece->kind != right.active_piece->kind || left.active_piece->x != right.active_piece->x ||
         left.active_piece->y != right.active_piece->y ||
         left.active_piece->rotation != right.active_piece->rotation)) {
        return false;
    }
    return left.hold_piece == right.hold_piece && left.hold_used == right.hold_used &&
           left.next_pieces == right.next_pieces && left.game_over == right.game_over && left.lines == right.lines &&
           left.combo == right.combo && left.back_to_back_active == right.back_to_back_active &&
           left.pieces_locked == right.pieces_locked;
}

// {
//   責務: [旧版の禁止リストにある内部値の名前を、公開観測の型が持つかを型だけで判定する]
//   処理: [T が同名のメンバを持つかを requires 式で調べ、持つ場合は concept を満たす]
//   引数: [T: 判定する型]
//   戻り値: [同名のメンバがあれば true の concept]
//   補足: [名前は旧版 test_versus_observation_does_not_expose_combat_or_rng_internals の禁止リストに合わせる]
// }
template <typename T>
concept HasGameStateMember = requires(const T& value) { value.game_state; };

// {
//   責務: [禁止リストの名前のうち bag を持つかを判定する]
//   処理: [T に bag メンバがあるかを requires 式で調べる]
//   引数: [T: 判定する型]
//   戻り値: [bag があれば true の concept]
//   補足: [HasGameStateMember と同じ基準]
// }
template <typename T>
concept HasBagMember = requires(const T& value) { value.bag; };

// {
//   責務: [禁止リストの名前のうち rng を持つかを判定する]
//   処理: [T に rng メンバがあるかを requires 式で調べる]
//   引数: [T: 判定する型]
//   戻り値: [rng があれば true の concept]
//   補足: [HasGameStateMember と同じ基準]
// }
template <typename T>
concept HasRngMember = requires(const T& value) { value.rng; };

// {
//   責務: [禁止リストの名前のうち last_lock_event を持つかを判定する]
//   処理: [T に last_lock_event メンバがあるかを requires 式で調べる]
//   引数: [T: 判定する型]
//   戻り値: [last_lock_event があれば true の concept]
//   補足: [HasGameStateMember と同じ基準]
// }
template <typename T>
concept HasLastLockEventMember = requires(const T& value) { value.last_lock_event; };

// {
//   責務: [禁止リストの名前のうち outgoing_attack を持つかを判定する]
//   処理: [T に outgoing_attack メンバがあるかを requires 式で調べる]
//   引数: [T: 判定する型]
//   戻り値: [outgoing_attack があれば true の concept]
//   補足: [HasGameStateMember と同じ基準]
// }
template <typename T>
concept HasOutgoingAttackMember = requires(const T& value) { value.outgoing_attack; };

// {
//   責務: [禁止リストの名前のうち cancelled_garbage を持つかを判定する]
//   処理: [T に cancelled_garbage メンバがあるかを requires 式で調べる]
//   引数: [T: 判定する型]
//   戻り値: [cancelled_garbage があれば true の concept]
//   補足: [HasGameStateMember と同じ基準]
// }
template <typename T>
concept HasCancelledGarbageMember = requires(const T& value) { value.cancelled_garbage; };

// {
//   責務: [対戦中の相手の盤面、操作中のミノ、ネクストが公開観測から見えることを確かめる]
//   処理: [1: 2人分の VersusSession を作る 2: 相手が1手ハードドロップして advance する 3: 相手の観測が相手の GameState の公開値と一致することを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
//   補足: [旧版 test_observation_matches_displayed_player_states_and_garbage_meters の相手側（current_piece・next_pieces）に相当する。旧版の current_piece は C++ では active_piece.kind になる]
// }
void check_opponent_board_is_visible() {
    VersusSession session(GameState(11), GameState(12), 7);
    (void)session.game(1).hard_drop();
    session.advance();

    const GameState& opponent = session.game(1);
    const PlayerObservation observed = observe_player(opponent);
    assert(observed.active_piece.has_value());
    assert(observed.active_piece->kind == opponent.active().kind);
    assert(observed.active_piece->x == opponent.active().x);
    assert(observed.active_piece->y == opponent.active().y - opponent.board().hidden_rows());
    assert(observed.next_pieces == opponent.next_pieces());
    assert(!observed.board.locked_cells.empty());
    assert(observed.board.locked_cells == observe_board(opponent.board()).locked_cells);
    assert(observed.pieces_locked == 1);
}

// {
//   責務: [相手の操作や固定が、自分の公開観測に変化を与えないことを確かめる]
//   処理: [1: 自分の観測を控える 2: 相手だけを3回ハードドロップして advance する 3: 自分の観測が控えと同じで、相手の観測だけが進んだことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
//   補足: [旧版の対戦観測は自分と相手の値を別々に作るため、相手の操作が自分の観測へ漏れないことに相当する]
// }
void check_opponent_actions_do_not_leak_into_own_observation() {
    VersusSession session(GameState(21), GameState(22), 3);
    const PlayerObservation before = observe_player(session.game(0));
    for (int step = 0; step < 3; ++step) {
        (void)session.game(1).hard_drop();
        session.advance();
    }
    assert(same_observation(before, observe_player(session.game(0))));
    assert(observe_player(session.game(1)).pieces_locked == 3);
}

// {
//   責務: [ネクストと保留の隠し情報が、相手の観測に混ざらないことを確かめる]
//   処理: [1: 2人のネクストが違うことを前提として確かめる 2: 各自の観測のネクストが自分の GameState と一致することを確かめる 3: 相手の保留を使っても自分の保留が変わらないことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
//   補足: [前提の確認が落ちる場合は、テストの種を変える。同じネクストなら漏れを検出できない]
// }
void check_next_and_hold_are_not_shared() {
    VersusSession session(GameState(31), GameState(32), 9);
    const std::vector<PieceType>& own_next = session.game(0).next_pieces();
    const std::vector<PieceType>& opponent_next = session.game(1).next_pieces();
    assert(own_next != opponent_next);
    assert(observe_player(session.game(0)).next_pieces == own_next);
    assert(observe_player(session.game(1)).next_pieces == opponent_next);

    const bool held = session.game(1).hold_piece();
    assert(held);
    (void)held;
    assert(observe_player(session.game(1)).hold_piece.has_value());
    assert(!observe_player(session.game(0)).hold_piece.has_value());
    assert(!observe_player(session.game(0)).hold_used);
}

// {
//   責務: [公開観測の型に旧版の禁止リストの内部値が無いことを確かめる]
//   処理: [1: 禁止リストの6名前について PlayerObservation がメンバを持たないことを static_assert で確かめる 2: 公開観測が1件作れることを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとコンパイルか assert で停止する]
//   補足: [差分: C++ の PlayerObservation は pieces_locked・lines・combo・back_to_back_active を持つ。旧版の Python の VersusPlayerObservation は board・current_piece・hold_piece・next_pieces だけで、これらは持たない。この差分は設計上の既定として残し、テストは書き換えない。送った攻撃（outgoing_attack）と相殺量（cancelled_garbage）は C++ では VersusSession::PlayerResult にあり、公開観測には無い]
// }
void check_internal_fields_are_hidden() {
    static_assert(!HasGameStateMember<PlayerObservation>);
    static_assert(!HasBagMember<PlayerObservation>);
    static_assert(!HasRngMember<PlayerObservation>);
    static_assert(!HasLastLockEventMember<PlayerObservation>);
    static_assert(!HasOutgoingAttackMember<PlayerObservation>);
    static_assert(!HasCancelledGarbageMember<PlayerObservation>);
    const PlayerObservation observed = observe_player(GameState(51));
    assert(observed.pieces_locked == 0);
}

// {
//   責務: [両プレイヤーのおじゃまゲージ（受けている量）が読め、不正な量が拒否されることを確かめる]
//   処理: [1: 両方向へ攻撃を積み、各自の incoming_garbage が相手の送った量と一致することを確かめる 2: 負の量と範囲外のプレイヤーが invalid_argument で拒否され、ゲージが変わらないことを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
//   補足: [旧版の incoming_garbage と opponent_incoming_garbage の検証に相当する。差分: C++ の量は int のため、bool を渡す検査（旧版の TypeError 相当）は無い]
// }
void check_garbage_meters_are_visible_to_both_sides() {
    VersusSession session(GameState(41), GameState(42), 5);
    session.queue_attack(0, 3);
    session.queue_attack(1, 2);
    assert(session.result(1).incoming_garbage == 3);
    assert(session.result(0).incoming_garbage == 2);
    assert(session.result(0).outgoing_attack == 3);
    assert(session.result(1).outgoing_attack == 2);

    bool rejected_negative = false;
    try {
        session.queue_attack(0, -1);
    } catch (const std::invalid_argument&) {
        rejected_negative = true;
    }
    assert(rejected_negative);

    bool rejected_player = false;
    try {
        session.queue_attack(2, 1);
    } catch (const std::invalid_argument&) {
        rejected_player = true;
    }
    assert(rejected_player);
    assert(session.result(0).incoming_garbage == 2);
    assert(session.result(1).incoming_garbage == 3);
}

// {
//   責務: [対戦観測が、見る側の視点で自分と相手の公開観測とおじゃまゲージを返すことを確かめる]
//   処理: [1: 両方向へ攻撃を積み、player 0 と 1 それぞれの視点で own・opponent・ゲージが入れ替わることを確かめる 2: 相手だけをハードドロップし、自分の観測が変わらず相手の観測だけが進むことを確かめる 3: 範囲外のプレイヤーが invalid_argument で拒否されることを確かめる]
//   引数: [なし]
//   戻り値: [なし]
//   エラー: [検査に失敗するとassertで停止する]
//   補足: [R24 の確認。observe_versus は session を読むだけで、ゲージは result の incoming_garbage と一致する]
// }
void check_versus_observation_is_viewed_from_each_player() {
    VersusSession session(GameState(61), GameState(62), 7);
    session.queue_attack(0, 3);
    session.queue_attack(1, 2);

    const VersusPlayerObservation from_zero = observe_versus(session, 0);
    assert(same_observation(from_zero.own, observe_player(session.game(0))));
    assert(same_observation(from_zero.opponent, observe_player(session.game(1))));
    assert(from_zero.incoming_garbage == 2);
    assert(from_zero.opponent_incoming_garbage == 3);

    const VersusPlayerObservation from_one = observe_versus(session, 1);
    assert(same_observation(from_one.own, observe_player(session.game(1))));
    assert(same_observation(from_one.opponent, observe_player(session.game(0))));
    assert(from_one.incoming_garbage == 3);
    assert(from_one.opponent_incoming_garbage == 2);

    const VersusPlayerObservation before = observe_versus(session, 0);
    (void)session.game(1).hard_drop();
    const VersusPlayerObservation after = observe_versus(session, 0);
    assert(same_observation(after.own, before.own));
    assert(after.opponent.pieces_locked == 1);
    assert(same_observation(after.opponent, observe_player(session.game(1))));

    bool rejected_player = false;
    try {
        (void)observe_versus(session, 2);
    } catch (const std::invalid_argument&) {
        rejected_player = true;
    }
    assert(rejected_player);
}

} // namespace

int main() {
    {
        Board board(4, 3, 2);
        board.lock(make_tetromino(PieceType::O), {0, 0});
        board.lock(make_tetromino(PieceType::O), {0, 2});
        const BoardObservation observation = observe_board(board);
        assert(observation.width == 4);
        assert(observation.height == 3);
        assert(observation.locked_cells.size() == 4);
        assert(std::all_of(observation.locked_cells.begin(), observation.locked_cells.end(),
                           [](Position cell) { return cell.y == 0 || cell.y == 1; }));
    }

    {
        // 隠し行と可視行にまたがるブロックは、可視部分のセルだけが観測に出る
        Board board(4, 3, 2);
        board.lock(make_tetromino(PieceType::O), {0, 1});
        const BoardObservation observation = observe_board(board);
        assert(observation.height == 3);
        assert(observation.locked_cells.size() == 2);
        assert(std::all_of(observation.locked_cells.begin(), observation.locked_cells.end(),
                           [](Position cell) { return cell.y == 0 && (cell.x == 1 || cell.x == 2); }));
    }

    {
        GameState game(27, 10, 20, 2, 3);
        PlayerObservation observation = observe_player(game);
        assert(observation.active_piece.has_value());
        assert(observation.active_piece->kind == game.active().kind);
        assert(observation.active_piece->x == game.active().x);
        assert(observation.active_piece->y == game.active().y - game.board().hidden_rows());
        assert(observation.active_piece->rotation == game.active().rotation);
        assert(observation.hold_piece == game.hold());
        assert(observation.hold_used == game.hold_used());
        assert(observation.next_pieces == game.next_pieces());
        assert(observation.game_over == game.game_over());
        assert(observation.lines == game.lines());
        assert(observation.combo == game.combo());
        assert(observation.back_to_back_active == game.back_to_back_active());
        assert(observation.pieces_locked == game.pieces_locked());
        assert(observation.board.height == 20);
        assert(observation.board.active_cells.empty());

        assert(game.move(0, 3));
        observation = observe_player(game);
        assert(!observation.board.active_cells.empty());
        assert(std::all_of(observation.board.active_cells.begin(), observation.board.active_cells.end(),
                           [](Position cell) { return cell.y >= 0 && cell.y < 20; }));

        assert(game.hold_piece());
        observation = observe_player(game);
        assert(observation.hold_used);
        assert(observation.hold_piece == game.hold());

        (void)game.hard_drop();
        observation = observe_player(game);
        assert(observation.pieces_locked == 1);
        assert(observation.pieces_locked == game.pieces_locked());
    }

    check_field_inventory();
    check_abi_bounds_through_game();
    check_opponent_board_is_visible();
    check_opponent_actions_do_not_leak_into_own_observation();
    check_next_and_hold_are_not_shared();
    check_internal_fields_are_hidden();
    check_garbage_meters_are_visible_to_both_sides();
    check_versus_observation_is_viewed_from_each_player();

    return 0;
}
