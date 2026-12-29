#include "kadoka/tetris/reachable_placement.hpp"

#include "kadoka/tetris/active_piece.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace kadoka::tetris {

namespace {

// 回転は90度単位で4通り。
constexpr int kRotationCount = 4;

// 回転後に試すx方向のずれ。旧Pythonの_rotate_stateと同じ順序。
constexpr std::array<int, 5> kKickOffsets{0, -1, 1, -2, 2};

// 最終セル集合の比較に使う形。Positionは比較演算子を持たないため、組へ写す。
using CellKey = std::array<std::pair<int, int>, 4>;

// {
//   責務: [SearchState: 探索中の操作ミノの状態（基準列・基準行・回転）を保持する]
//   フィールド: [x: 基準列 y: 基準行 rotation: 0から3の回転数]
//   処理: [BFSの頂点として、盤面上の位置と回転を1つにまとめる]
// }
struct SearchState {
    int x{};
    int y{};
    int rotation{};
};

// {
//   責務: [rotation_slot: 回転数を配列の添字へ変換する]
//   処理: [0から3の回転数をstd::size_tへ写す]
//   引数: [rotation: 0から3の回転数]
//   戻り値: [回転数に対応する添字]
// }
std::size_t rotation_slot(int rotation) {
    return static_cast<std::size_t>(rotation);
}

// {
//   責務: [make_rotated_pieces: 種類の回転0から3の配置用Tetrominoを作る]
//   処理: [1: 回転ごとにActivePiece::cellsで正規化したセル定義を求める 2: 回転順に並べて返す]
//   引数: [kind: 操作中ミノの種類]
//   戻り値: [回転0から3の順に並ぶTetromino配列]
//   エラー: [kindが未知の値ならmake_tetrominoからstd::invalid_argumentが伝播する]
//   補足: [盤面は変更しない。探索中に同じセル定義を何度も作らないため、先にまとめて作る]
// }
std::array<Tetromino, kRotationCount> make_rotated_pieces(PieceType kind) {
    std::array<Tetromino, kRotationCount> pieces{};
    for (int rotation = 0; rotation < kRotationCount; ++rotation) {
        const ActivePiece probe{kind, 0, 0, rotation};
        pieces[rotation_slot(rotation)] = Tetromino{kind, probe.cells()};
    }
    return pieces;
}

// {
//   責務: [StateKeyHash: 訪問済み集合で使う(x, y, 回転)の3要素配列のハッシュ値を求める]
//   処理: [各要素を順にハッシュへ混ぜる]
//   引数: [key: (x, y, 回転)の3要素配列]
//   戻り値: [std::unordered_setの鍵に使うハッシュ値]
//   副作用: [なし]
//   補足: [結果は探索の順序に影響しない。訪問済みの判定だけに使うため、ハッシュ値の具体的な値は結果を変えない]
// }
struct StateKeyHash {
    std::size_t operator()(const std::array<int, 3>& key) const {
        std::size_t seed = 0;
        for (const int value : key) {
            seed ^= std::hash<int>{}(value) + 0x9e3779b9U + (seed << 6U) + (seed >> 2U);
        }
        return seed;
    }
};

// {
//   責務: [CellKeyHash: 最終セル集合の鍵のハッシュ値を求める]
//   処理: [4セルの(x, y)を順にハッシュへ混ぜる]
//   引数: [key: 整列済みの4セルの組の配列]
//   戻り値: [std::unordered_mapの鍵に使うハッシュ値]
//   副作用: [なし]
//   補足: [代表候補の選び方は鍵の等しさだけで決まる。ハッシュ値は結果の順序に影響しない（列挙の後に全体を整列する）]
// }
struct CellKeyHash {
    std::size_t operator()(const CellKey& key) const {
        std::size_t seed = 0;
        for (const auto& cell : key) {
            seed ^= std::hash<int>{}(cell.first) + 0x9e3779b9U + (seed << 6U) + (seed >> 2U);
            seed ^= std::hash<int>{}(cell.second) + 0x9e3779b9U + (seed << 6U) + (seed >> 2U);
        }
        return seed;
    }
};

// {
//   責務: [fits: 状態の位置と回転でミノを置けるかを判定する]
//   処理: [対応する回転のセル定義をBoard::can_placeへ渡す]
//   引数: [board: 判定する盤面 pieces: 回転ごとのセル定義 state: 判定する状態]
//   戻り値: [置ければtrue、盤面外または衝突があればfalse]
//   副作用: [なし]
// }
bool fits(const Board& board, const std::array<Tetromino, kRotationCount>& pieces, const SearchState& state) {
    return board.can_place(pieces[rotation_slot(state.rotation)], Position{state.x, state.y});
}

// {
//   責務: [state_key: 状態を訪問済み集合の鍵へ写す]
//   処理: [(x, y, 回転)を整数の配列へ並べる]
//   引数: [state: 判定する状態]
//   戻り値: [(x, y, 回転)の3要素の配列]
//   補足: [基本形の座標は負のoriginでも盤面内に収まりうるため（例: Oミノの基本形はx=1から始まる）、盤面の添字ではなく座標そのものを鍵にする]
// }
std::array<int, 3> state_key(const SearchState& state) {
    return std::array<int, 3>{state.x, state.y, state.rotation};
}

// {
//   責務: [append_successors: 1つの状態から1手で進める状態を末尾へ追加する]
//   処理: [1: 左右へ1列ずつ移動できれば追加する 2: 左右回転を、キックのずれの順に最初に置けたものだけ追加する 3: 1行下へ移動できれば追加する]
//   引数: [board: 判定する盤面 pieces: 回転ごとのセル定義 state: 現在の状態 out: 追加先の一覧]
//   戻り値: [なし]
//   副作用: [outの末尾へ状態を追加する。boardとpiecesは変更しない]
//   補足: [追加の順序は左移動・右移動・左回転・右回転・下移動。探索結果の順序に影響しないため、固定しておく]
// }
void append_successors(const Board& board, const std::array<Tetromino, kRotationCount>& pieces,
                       const SearchState& state, std::vector<SearchState>& out) {
    for (const int dx : {-1, 1}) {
        const SearchState next{state.x + dx, state.y, state.rotation};
        if (fits(board, pieces, next)) {
            out.push_back(next);
        }
    }

    for (const int direction : {-1, 1}) {
        const int rotation = (state.rotation + direction + kRotationCount) % kRotationCount;
        for (const int kick : kKickOffsets) {
            const SearchState next{state.x + kick, state.y, rotation};
            if (fits(board, pieces, next)) {
                out.push_back(next);
                break;
            }
        }
    }

    const SearchState down{state.x, state.y + 1, state.rotation};
    if (fits(board, pieces, down)) {
        out.push_back(down);
    }
}

// {
//   責務: [landing_row: 状態から真下へ落とした最下位の基準行を求める]
//   処理: [1行ずつ下へ試し、置けなくなる直前の行を返す]
//   引数: [board: 判定する盤面 piece: 回転済みのセル定義 x: 基準列 y: 開始行]
//   戻り値: [置ける最下位の基準行。開始行で置けない場合は呼び出し元の前提違反のため開始行をそのまま返す]
//   副作用: [なし]
// }
int landing_row(const Board& board, const Tetromino& piece, int x, int y) {
    int lowest = y;
    while (board.can_place(piece, Position{x, lowest + 1})) {
        ++lowest;
    }
    return lowest;
}

// {
//   責務: [absolute_cells: 回転済みのセル定義を盤面座標へ写し、比較用に並べる]
//   処理: [1: 相対座標に基準位置を加える 2: y・xの昇順に整列する]
//   引数: [piece: 回転済みのセル定義 x: 基準列 y: 基準行]
//   戻り値: [盤面座標の4セル。y・xの昇順に並ぶ]
//   補足: [同じ最終位置の判定に使うため、順序は常に一定にする]
// }
std::array<Position, 4> absolute_cells(const Tetromino& piece, int x, int y) {
    std::array<Position, 4> cells{};
    for (std::size_t i = 0; i < cells.size(); ++i) {
        cells[i] = Position{x + piece.cells[i].x, y + piece.cells[i].y};
    }
    std::sort(cells.begin(), cells.end(), [](const Position& lhs, const Position& rhs) {
        if (lhs.y != rhs.y) {
            return lhs.y < rhs.y;
        }
        return lhs.x < rhs.x;
    });
    return cells;
}

// {
//   責務: [to_key: 整列済みの4セルを比較用の組の配列へ写す]
//   処理: [各セルの(x, y)を同じ順序で組にする]
//   引数: [cells: absolute_cellsが返した整列済みのセル]
//   戻り値: [std::unordered_mapの鍵に使える4組の配列]
// }
CellKey to_key(const std::array<Position, 4>& cells) {
    CellKey key{};
    for (std::size_t i = 0; i < cells.size(); ++i) {
        key[i] = std::pair<int, int>{cells[i].x, cells[i].y};
    }
    return key;
}

// {
//   責務: [is_preferred: 同じ最終セル集合の2候補のうち、残すべき方を判定する]
//   処理: [(x, y, rotation)の辞書順で小さい方を優先する]
//   引数: [lhs: 比較する候補 rhs: 比較する候補]
//   戻り値: [lhsを残すべきならtrue]
//   補足: [結果の整列規則と同じ順序にそろえ、出力が探索の到達順に依存しないようにする]
// }
bool is_preferred(const PlacementCandidate& lhs, const PlacementCandidate& rhs) {
    if (lhs.x != rhs.x) {
        return lhs.x < rhs.x;
    }
    if (lhs.y != rhs.y) {
        return lhs.y < rhs.y;
    }
    return lhs.rotation < rhs.rotation;
}

} // namespace

// {
//   責務: [enumerate_reachable_placements: 出発点から横移動・回転（キック含む）・下移動で到達できる配置を列挙する純関数]
//   処理: [1: 出発点が置けなければ空を返す 2: (x, y, 回転)の状態をBFSで探索し、各状態から真下へ落とした最終位置を求める 3: 最終セル集合ごとに代表候補を1つ残す 4: (x, y, rotation)の昇順に整列して返す]
//   引数: [board: 配置先の盤面。変更しない kind: 操作中ミノの種類 spawn_x: 出発点の基準列 spawn_y: 出発点の基準行]
//   戻り値: [到達できる配置候補の一覧。出発点が置けなければ空のリスト]
//   副作用: [なし。boardは変更しない]
//   エラー: [kindが未知の値ならmake_rotated_piecesからstd::invalid_argumentが伝播する]
// }
std::vector<PlacementCandidate> enumerate_reachable_placements(const Board& board, PieceType kind, int spawn_x,
                                                               int spawn_y) {
    const std::array<Tetromino, kRotationCount> pieces = make_rotated_pieces(kind);
    const SearchState spawn{spawn_x, spawn_y, 0};
    if (!fits(board, pieces, spawn)) {
        return {};
    }

    // 訪問済みの状態。同じ(x, y, 回転)を二度展開しない。
    std::unordered_set<std::array<int, 3>, StateKeyHash> visited;
    visited.reserve(256);
    visited.insert(state_key(spawn));
    // BFSのキュー。先頭からheadで読み、末尾へ追加する。
    std::vector<SearchState> queue;
    queue.reserve(256);
    queue.push_back(spawn);

    // 最終セル集合ごとの代表候補。結果は後で全体を整列するため、反復順序には依存しない。
    std::unordered_map<CellKey, PlacementCandidate, CellKeyHash> representatives;
    representatives.reserve(256);

    for (std::size_t head = 0; head < queue.size(); ++head) {
        const SearchState state = queue[head];
        const Tetromino& piece = pieces[rotation_slot(state.rotation)];

        // この状態から真下へ落とした位置も、到達できる配置として扱う。
        const int lowest = landing_row(board, piece, state.x, state.y);
        const std::array<Position, 4> cells = absolute_cells(piece, state.x, lowest);
        const PlacementCandidate candidate{state.rotation, state.x, lowest};
        const auto inserted = representatives.try_emplace(to_key(cells), candidate);
        if (!inserted.second && is_preferred(candidate, inserted.first->second)) {
            inserted.first->second = candidate;
        }

        std::vector<SearchState> successors;
        append_successors(board, pieces, state, successors);
        for (const SearchState& next : successors) {
            if (!visited.insert(state_key(next)).second) {
                continue;
            }
            queue.push_back(next);
        }
    }

    std::vector<PlacementCandidate> result;
    result.reserve(representatives.size());
    for (const auto& entry : representatives) {
        result.push_back(entry.second);
    }
    std::sort(result.begin(), result.end(), is_preferred);
    return result;
}

} // namespace kadoka::tetris
