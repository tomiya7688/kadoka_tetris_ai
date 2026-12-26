#include "kadoka/tetris/runtime/observation.hpp"

namespace kadoka::tetris::runtime {

BoardObservation observe_board(const Board& board) {
    BoardObservation observation;
    observation.width = board.width();
    observation.height = board.visible_height();
    for (const Position cell : board.occupied_cells()) {
        if (cell.y >= board.hidden_rows()) {
            observation.locked_cells.push_back({cell.x, cell.y - board.hidden_rows()});
        }
    }
    return observation;
}

PlayerObservation observe_player(const GameState& game) {
    PlayerObservation observation;
    observation.board = observe_board(game.board());
    observation.hold_piece = game.hold();
    observation.hold_used = game.hold_used();
    observation.next_pieces = game.next_pieces();
    observation.game_over = game.game_over();
    observation.lines = game.lines();
    observation.combo = game.combo();
    observation.back_to_back_active = game.back_to_back_active();
    observation.pieces_locked = game.pieces_locked();
    if (game.game_over()) {
        return observation;
    }

    const ActivePiece& active = game.active();
    observation.active_piece = ActivePieceObservation{
        active.kind,
        active.x,
        active.y - game.board().hidden_rows(),
        active.rotation,
    };
    for (const Offset cell : active.cells()) {
        const int x = active.x + cell.x;
        const int y = active.y + cell.y - game.board().hidden_rows();
        if (x >= 0 && x < observation.board.width && y >= 0 && y < observation.board.height) {
            observation.board.active_cells.push_back({x, y});
        }
    }
    return observation;
}

VersusPlayerObservation observe_versus(const VersusSession& session, int player) {
    // session.game が player の範囲を検証するため、不正な値はここで例外になる
    const PlayerObservation own = observe_player(session.game(player));
    // 相手は 0 と 1 を入れ替えた番号（範囲検証は上で済んでいる）
    const int opponent_player = 1 - player;
    const PlayerObservation opponent = observe_player(session.game(opponent_player));
    return VersusPlayerObservation{
        own,
        opponent,
        session.result(player).incoming_garbage,
        session.result(opponent_player).incoming_garbage,
    };
}

} // namespace kadoka::tetris::runtime
