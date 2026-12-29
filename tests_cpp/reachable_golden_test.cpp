#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/reachable_placement.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cstddef>
#include <cstdio>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <exception>
#include <utility>
#include <vector>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [テスト盤面の寸法と出発点の定数を保持する]
//   フィールド: [kBoardWidth: 盤面の列数 kBoardHeight: 表示行数 kHiddenRows: 隠し行数 kSpawnX: 出発点の列 kSpawnY: C++座標での出発点の行]
//   処理: [データファイルの座標（隠し行を含むC++座標）と、列挙の出発点を揃える]
//   補足: [kSpawnYは旧版の出発点y=0に対応し、C++では隠し行が2行あるため2になる]
// }
constexpr int kBoardWidth = 10;
constexpr int kBoardHeight = 20;
constexpr int kHiddenRows = 2;
constexpr int kSpawnX = 3;
constexpr int kSpawnY = 0 + kHiddenRows;

// {
//   責務: [kDefaultDataPath: argv[1] が無いときに読むデータファイルのパス]
//   処理: [リポジトリのルートからの相対パスとして使う]
//   補足: [実行ディレクトリはリポジトリのルートを想定する]
// }
constexpr const char* kDefaultDataPath = "tests_cpp/data/reachable_golden.txt";

// {
//   責務: [Cell: 盤面上の1セルの (x, y) の組。隠し行を含むC++座標]
// }
using Cell = std::pair<int, int>;

// {
//   責務: [CellSet: 1つの最終セル集合。順序を持たない集合として比べる]
// }
using CellSet = std::set<Cell>;

// {
//   責務: [parse_int: 整数の文字列を int へ変換する]
//   処理: [1: 先頭の符号を許す 2: 残りが数字だけか確認する 3: int の範囲に収まるか確認する]
//   引数: [text: 変換する文字列]
//   戻り値: [変換した整数]
//   エラー: [数字以外を含むか空、または範囲外なら std::invalid_argument を送出する]
// }
int parse_int(const std::string& text) {
    if (text.empty()) {
        throw std::invalid_argument("空の整数");
    }
    std::size_t start = 0;
    if (text[0] == '-') {
        start = 1;
    }
    if (start == text.size()) {
        throw std::invalid_argument("符号だけの整数: " + text);
    }
    for (std::size_t i = start; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            throw std::invalid_argument("整数でない文字列: " + text);
        }
    }
    const long long value = std::stoll(text);
    if (value < -2147483647LL || value > 2147483647LL) {
        throw std::invalid_argument("int の範囲外: " + text);
    }
    return static_cast<int>(value);
}

// {
//   責務: [split: 文字列を区切り文字で分ける]
//   処理: [区切り文字の位置で切り、空の要素も残す]
//   引数: [text: 分ける文字列 delimiter: 区切り文字]
//   戻り値: [分けた要素の一覧。空の文字列なら空の一覧]
// }
std::vector<std::string> split(const std::string& text, char delimiter) {
    std::vector<std::string> parts;
    if (text.empty()) {
        return parts;
    }
    std::size_t begin = 0;
    while (true) {
        const std::size_t end = text.find(delimiter, begin);
        if (end == std::string::npos) {
            parts.push_back(text.substr(begin));
            break;
        }
        parts.push_back(text.substr(begin, end - begin));
        begin = end + 1;
    }
    return parts;
}

// {
//   責務: [parse_cell_set: セル表記（x,y;x,y;...）を1つのセル集合へ変換する]
//   処理: [1: ;で分ける 2: 各要素を,で分けてxとyにする 3: 集合へ入れる]
//   引数: [text: x,y;x,y の文字列]
//   戻り値: [セル (x, y) の集合]
//   エラー: [形式が不正なら std::invalid_argument を送出する]
// }
CellSet parse_cell_set(const std::string& text) {
    CellSet cells;
    for (const std::string& item : split(text, ';')) {
        const std::vector<std::string> xy = split(item, ',');
        if (xy.size() != 2) {
            throw std::invalid_argument("セルの形式が不正: " + item);
        }
        cells.emplace(parse_int(xy[0]), parse_int(xy[1]));
    }
    return cells;
}

// {
//   責務: [parse_cell_sets: 旧版のセル集合の一覧（集合を | で区切った文字列）を読む]
//   処理: [1: |で分ける 2: 各集合を parse_cell_set で読む]
//   引数: [text: セル集合の一覧の文字列]
//   戻り値: [セル集合の一覧。空の文字列なら空の一覧]
//   エラー: [形式が不正なら std::invalid_argument を送出する]
// }
std::vector<CellSet> parse_cell_sets(const std::string& text) {
    std::vector<CellSet> sets;
    for (const std::string& item : split(text, '|')) {
        sets.push_back(parse_cell_set(item));
    }
    return sets;
}

// {
//   責務: [parse_kind: 種類の1文字の表記をPieceTypeへ変換する]
//   処理: [I、O、T、S、Z、J、Lのいずれかに対応させる]
//   引数: [text: 種類の表記]
//   戻り値: [対応するPieceType]
//   エラー: [未知の表記なら std::invalid_argument を送出する]
// }
PieceType parse_kind(const std::string& text) {
    if (text == "I") {
        return PieceType::I;
    }
    if (text == "O") {
        return PieceType::O;
    }
    if (text == "T") {
        return PieceType::T;
    }
    if (text == "S") {
        return PieceType::S;
    }
    if (text == "Z") {
        return PieceType::Z;
    }
    if (text == "J") {
        return PieceType::J;
    }
    if (text == "L") {
        return PieceType::L;
    }
    throw std::invalid_argument("未知の種類: " + text);
}

// {
//   責務: [lock_cell: 盤面の1セルを占有状態にする]
//   処理: [原点1点だけのミノを作り、Board::lockで固定する]
//   引数: [board: 更新する盤面 x: 列番号 y: C++座標の行番号]
//   戻り値: [なし]
//   副作用: [boardの占有セルを更新する]
//   エラー: [配置できない座標なら Board::lock から std::invalid_argument が伝播する]
//   補足: [4つの相対座標がすべて原点になるため、1セルだけを占有する]
// }
void lock_cell(Board& board, int x, int y) {
    const Tetromino cell{PieceType::O, {Offset{0, 0}, Offset{0, 0}, Offset{0, 0}, Offset{0, 0}}};
    board.lock(cell, Position{x, y});
}

// {
//   責務: [build_board: データの盤面のセル一覧からC++の盤面を作る]
//   処理: [1: 隠し行を含む空の盤面を作る 2: 各セルを占有する]
//   引数: [cells: C++座標の盤面のセル集合]
//   戻り値: [占有済みの盤面]
//   副作用: [なし]
//   エラー: [セルが盤面の外なら std::invalid_argument を送出する]
// }
Board build_board(const CellSet& cells) {
    Board board{kBoardWidth, kBoardHeight, kHiddenRows};
    for (const auto& [x, y] : cells) {
        if (x < 0 || x >= kBoardWidth || y < 0 || y >= board.height()) {
            throw std::invalid_argument("セルが盤面の外");
        }
        lock_cell(board, x, y);
    }
    return board;
}

// {
//   責務: [to_cell_set: 候補の最終セル集合を求める]
//   処理: [ActivePieceの回転済みの相対座標に候補の基準位置を加え、セル集合にする]
//   引数: [kind: ミノの種類 candidate: 候補]
//   戻り値: [C++座標の4セルの集合]
//   副作用: [なし]
// }
CellSet to_cell_set(PieceType kind, const PlacementCandidate& candidate) {
    const ActivePiece shape{kind, 0, 0, candidate.rotation};
    CellSet cells;
    for (const Offset& offset : shape.cells()) {
        cells.emplace(candidate.x + offset.x, candidate.y + offset.y);
    }
    return cells;
}

// {
//   責務: [print_cell_set: セル集合を差分表示用の文字列へ変換する]
//   処理: [x,y を ; で連結する]
//   引数: [cells: セル集合]
//   戻り値: [表示用の文字列]
//   副作用: [なし]
// }
std::string print_cell_set(const CellSet& cells) {
    std::string text;
    for (const auto& [x, y] : cells) {
        if (!text.empty()) {
            text += ";";
        }
        text += std::to_string(x) + "," + std::to_string(y);
    }
    return text;
}

// {
//   責務: [check_line: 1行の期待値とC++の列挙結果を比べ、不一致を標準エラーへ出す]
//   処理: [1: 行をタブで分けて種類・盤面・旧版のセル集合の数・セル集合を読む 2: 数が一致するか確認する 3: 盤面を作って列挙し、候補のセル集合（重複除去）を求める 4: 2つの集合の差分を求め、差分があれば行番号・種類・件数・代表を出す]
//   引数: [line: 1行の文字列 line_number: 1から始まる行番号]
//   戻り値: [一致すればtrue、不一致なら false]
//   副作用: [不一致の内容を標準エラーへ書く]
//   エラー: [行の形式が不正なら std::invalid_argument が伝播する]
//   補足: [旧版の生の候補数は比較しない。期待値はセル集合の集合として扱う]
// }
bool check_line(const std::string& line, std::size_t line_number) {
    const std::vector<std::string> fields = split(line, '\t');
    if (fields.size() != 4) {
        throw std::invalid_argument("項目数が4ではない");
    }
    const std::string& kind_text = fields[0];
    const std::string& board_text = fields[1];
    const std::size_t expected_count = static_cast<std::size_t>(parse_int(fields[2]));
    const std::vector<CellSet> expected_sets = parse_cell_sets(fields[3]);
    if (expected_sets.size() != expected_count) {
        throw std::invalid_argument("セル集合の数が一致しない");
    }

    const PieceType kind = parse_kind(kind_text);
    const Board board = build_board(parse_cell_set(board_text));
    const std::vector<PlacementCandidate> candidates = enumerate_reachable_placements(board, kind, kSpawnX, kSpawnY);

    std::set<CellSet> expected(expected_sets.begin(), expected_sets.end());
    std::set<CellSet> actual;
    for (const PlacementCandidate& candidate : candidates) {
        actual.insert(to_cell_set(kind, candidate));
    }

    std::vector<CellSet> missing;
    for (const CellSet& cells : expected) {
        if (actual.find(cells) == actual.end()) {
            missing.push_back(cells);
        }
    }
    std::vector<CellSet> extra;
    for (const CellSet& cells : actual) {
        if (expected.find(cells) == expected.end()) {
            extra.push_back(cells);
        }
    }

    if (missing.empty() && extra.empty()) {
        return true;
    }
    std::fprintf(stderr, "不一致: 行=%zu 種類=%s 期待セル集合数=%zu 実際セル集合数=%zu\n", line_number,
                 kind_text.c_str(), expected.size(), actual.size());
    std::fprintf(stderr, "  不足（期待にあり実際になし）: 件数=%zu", missing.size());
    if (!missing.empty()) {
        std::fprintf(stderr, " 代表=[%s]", print_cell_set(missing.front()).c_str());
    }
    std::fprintf(stderr, "\n");
    std::fprintf(stderr, "  余分（実際にあり期待になし）: 件数=%zu", extra.size());
    if (!extra.empty()) {
        std::fprintf(stderr, " 代表=[%s]", print_cell_set(extra.front()).c_str());
    }
    std::fprintf(stderr, "\n");
    return false;
}

} // namespace

// {
//   責務: [main: 到達可能配置の期待値データと、C++の列挙結果のセル集合を照合する]
//   処理: [1: データファイルを開く（argv[1]、無ければ既定のパス） 2: 各行を照合する 3: 不一致と読み取りエラーを数えて終了コードを決める]
//   引数: [argc: 引数の数 argv: 引数。argv[1]があればデータファイルのパス]
//   戻り値: [全行一致なら0、不一致または読み取りエラーがあれば1]
//   副作用: [標準出力に件数を、標準エラーに不一致を書く]
// }
int main(int argc, char** argv) {
    const std::string path = argc >= 2 ? argv[1] : kDefaultDataPath;
    std::ifstream input(path);
    if (!input) {
        std::fprintf(stderr, "データファイルを開けない: %s\n", path.c_str());
        return 1;
    }

    std::size_t checked = 0;
    std::size_t mismatches = 0;
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty() || line[0] == '#') {
            continue;
        }
        ++checked;
        try {
            if (!check_line(line, line_number)) {
                ++mismatches;
            }
        } catch (const std::exception& error) {
            std::fprintf(stderr, "読み取りエラー: 行=%zu %s\n", line_number, error.what());
            ++mismatches;
        }
    }

    std::printf("照合: 行数=%zu 不一致=%zu\n", checked, mismatches);
    return mismatches == 0 ? 0 : 1;
}
