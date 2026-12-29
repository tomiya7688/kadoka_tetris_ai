#pragma once

#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace kadoka::tetris::runtime {

struct BoardObservation {
    int width{};
    int height{};
    std::vector<Position> locked_cells;
    std::vector<Position> active_cells;
};

struct ActivePieceObservation {
    PieceType kind{};
    int x{};
    int y{};
    int rotation{};
};

struct PlayerObservation {
    BoardObservation board;
    std::optional<ActivePieceObservation> active_piece;
    std::optional<PieceType> hold_piece;
    bool hold_used{};
    std::vector<PieceType> next_pieces;
    bool game_over{};
    int lines{};
    int combo{};
    bool back_to_back_active{};
    std::uint64_t pieces_locked{};
};

/*
{
  "責務": { "VersusPlayerObservation": "対戦で1人のプレイヤーに見せてよい情報（自分と相手の公開観測、両者のおじゃまゲージ）を保持する" },
  "フィールド": {
    "own": "見ているプレイヤー自身の公開観測",
    "opponent": "相手の公開観測",
    "incoming_garbage": "見ているプレイヤーが受けて保留中のおじゃま量",
    "opponent_incoming_garbage": "相手が受けて保留中のおじゃま量"
  },
  "補足": ["Python の VersusPlayerObservation と同じ4項目を持つ", "内部の GameState や乱数は含まない"]
}
*/
struct VersusPlayerObservation {
    PlayerObservation own;
    PlayerObservation opponent;
    int incoming_garbage{};
    int opponent_incoming_garbage{};
};

/*
{
  "責務": { "observe_board": "盤面の公開部分（隠し行を除いた固定セルと操作中のミノのセル）を観測にする" },
  "処理": ["可視行の固定セルを座標補正して集める", "操作中のミノのセルは別途 observe_player が加える"],
  "引数": { "board": "観測元の盤面" },
  "戻り値": { "observation": "盤面の公開観測" }
}
*/
[[nodiscard]] BoardObservation observe_board(const Board& board);

/*
{
  "責務": { "observe_player": "1人分の GameState から公開観測を作る（盤面、操作中のミノ、保留、ネクスト、集計値）" },
  "処理": ["盤面と保留・ネクスト・集計値を写す", "ゲームオーバーなら操作中のミノを含めずに返す", "操作中のミノを可視座標へ補正して盤面へ加える"],
  "引数": { "game": "観測元の GameState" },
  "戻り値": { "observation": "1人分の公開観測" }
}
*/
[[nodiscard]] PlayerObservation observe_player(const GameState& game);

/*
{
  "責務": { "observe_versus": "対戦セッションから、指定プレイヤー視点の対戦観測を作る" },
  "処理": [
    "session.game(player) で player の範囲を検証し、自分の公開観測を作る",
    "相手の番号を求め、相手の公開観測を作る",
    "両者の保留おじゃま量（result の incoming_garbage）を読んで詰める"
  ],
  "引数": { "session": "対戦セッション", "player": "見る側のプレイヤー番号（0 または 1）" },
  "戻り値": { "observation": "指定プレイヤー視点の対戦観測" },
  "エラー": { "std::invalid_argument": "player が 0 か 1 以外（session.game が投げる）" },
  "副作用": { "なし": "session を読むだけで変更しない" },
  "補足": ["相手の保留や乱数の内部値は含まれない", "自分と相手の観測は別々に作るため、相手の操作が自分の観測へ漏れない"]
}
*/
[[nodiscard]] VersusPlayerObservation observe_versus(const VersusSession& session, int player);

} // namespace kadoka::tetris::runtime
