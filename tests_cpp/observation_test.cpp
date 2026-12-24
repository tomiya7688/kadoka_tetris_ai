#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/observation.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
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

    return 0;
}
