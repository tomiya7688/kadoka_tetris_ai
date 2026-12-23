#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/reachable_placement.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cstddef>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <exception>
#include <tuple>
#include <utility>
#include <vector>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [テスト盤面の寸法と出発点の定数を保持する]
//   フィールド: [kBoardWidth: 盤面の列数 kBoardHeight: 表示行数 kHiddenRows: 隠し行数 kSpawnX: 出発点の列 kSpawnY: C++座標での出発点の行 kVisibleOffset: 旧版の可視座標からC++座標への行の加算]
//   処理: [旧版の可視座標（y=0が可視の上端）で書かれた期待値を、隠し行を含むC++の盤面へ写す]
//   補足: [kSpawnYは旧版の出発点y=0に対応し、C++では隠し行が2行あるため2になる]
// }
constexpr int kBoardWidth = 10;
constexpr int kBoardHeight = 20;
constexpr int kHiddenRows = 2;
constexpr int kSpawnX = 3;
constexpr int kSpawnY = 0 + kHiddenRows;
constexpr int kVisibleOffset = kHiddenRows;

// {
//   責務: [kDefaultDataPath: argv[1] が無いときに読むデータファイルのパス]
//   処理: [リポジトリのルートからの相対パスとして使う]
//   補足: [実行ディレクトリはリポジトリのルートを想定する]
// }
constexpr const char* kDefaultDataPath = "tests_cpp/data/reachable_golden.txt";

// {
//   責務: [Candidate: 比較用の (x, y, rotation) の組]
//   処理: [集合に入れて差分を取るため、辞書順の比較を持つ組として扱う]
// }
using Candidate = std::tuple<int, int, int>;

// {
//   責務: [parse_int: 10進数の文字列を整数へ変換する]
//   処理: [1: 先頭から整数の区切りまで読む 2: 全文字が数字で、値が int に収まるか確認する]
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
//   責務: [parse_cells: 盤面のセル表記（x,y;...）を旧版の可視座標の組へ変換する]
//   処理: [1: ;で分ける 2: 各要素を,で分けてxとyにする]
//   引数: [text: x,y;x,y の文字列]
//   戻り値: [(x, y) の一覧]
//   エラー: [形式が不正なら std::invalid_argument を送出する]
// }
std::vector<std::pair<int, int>> parse_cells(const std::string& text) {
    std::vector<std::pair<int, int>> cells;
    for (const std::string& item : split(text, ';')) {
        const std::vector<std::string> xy = split(item, ',');
        if (xy.size() != 2) {
            throw std::invalid_argument("セルの形式が不正: " + item);
        }
        cells.emplace_back(parse_int(xy[0]), parse_int(xy[1]));
    }
    return cells;
}

// {
//   責務: [parse_candidates: 候補の表記（x,y,r;...）を比較用の組の集合へ変換する]
//   処理: [1: ;で分ける 2: 各要素を,で分けて3つの整数にする 3: 集合へ入れる]
//   引数: [text: x,y,r;x,y,r の文字列]
//   戻り値: [(x, y, rotation) の集合]
//   エラー: [形式が不正なら std::invalid_argument を送出する]
// }
std::set<Candidate> parse_candidates(const std::string& text) {
    std::set<Candidate> candidates;
    for (const std::string& item : split(text, ';')) {
        const std::vector<std::string> values = split(item, ',');
        if (values.size() != 3) {
            throw std::invalid_argument("候補の形式が不正: " + item);
        }
        candidates.emplace(parse_int(values[0]), parse_int(values[1]), parse_int(values[2]));
    }
    return candidates;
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
//   責務: [build_board: 旧版の可視座標のセル一覧からC++の盤面を作る]
//   処理: [1: 隠し行を含む空の盤面を作る 2: 各セルのyへ隠し行数を加えて占有する]
//   引数: [cells: 旧版の可視座標 (x, y) の一覧]
//   戻り値: [占有済みの盤面]
//   副作用: [なし]
//   エラー: [セルが可視盤面の外なら std::invalid_argument を送出する]
// }
Board build_board(const std::vector<std::pair<int, int>>& cells) {
    Board board{kBoardWidth, kBoardHeight, kHiddenRows};
    for (const auto& [x, y] : cells) {
        if (x < 0 || x >= kBoardWidth || y < 0 || y >= kBoardHeight) {
            throw std::invalid_argument("セルが可視盤面の外");
        }
        lock_cell(board, x, y + kVisibleOffset);
    }
    return board;
}

// {
//   責務: [to_legacy_set: C++の候補一覧を旧版の座標の集合へ写す]
//   処理: [各候補のyから隠し行数を引き、(x, y, rotation)の組にして集合へ入れる]
//   引数: [candidates: C++の候補一覧]
//   戻り値: [旧版の可視座標の (x, y, rotation) の集合]
//   副作用: [なし]
// }
std::set<Candidate> to_legacy_set(const std::vector<PlacementCandidate>& candidates) {
    std::set<Candidate> result;
    for (const PlacementCandidate& candidate : candidates) {
        result.emplace(candidate.x, candidate.y - kVisibleOffset, candidate.rotation);
    }
    return result;
}

// {
//   責務: [print_candidates: 候補の集合を差分表示用の文字列へ変換する]
//   処理: [x,y,r を ; で連結する]
//   引数: [candidates: 候補の集合]
//   戻り値: [表示用の文字列。空なら"なし"]
//   副作用: [なし]
// }
std::string print_candidates(const std::set<Candidate>& candidates) {
    if (candidates.empty()) {
        return "なし";
    }
    std::string text;
    for (const auto& [x, y, rotation] : candidates) {
        if (!text.empty()) {
            text += ";";
        }
        text += std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(rotation);
    }
    return text;
}

// {
//   責務: [check_line: 1行の期待値とC++の列挙結果を比べ、不一致を標準エラーへ出す]
//   処理: [1: 行をタブで分けて種類・盤面・候補を読む 2: 盤面を作って列挙する 3: 集合の差分を求める 4: 差分があれば行番号・種類・差分を出す]
//   引数: [line: 1行の文字列 line_number: 1から始まる行番号]
//   戻り値: [一致すればtrue、不一致なら false]
//   副作用: [不一致の内容を標準エラーへ書く]
//   エラー: [行の形式が不正なら std::invalid_argument が伝播する]
// }
bool check_line(const std::string& line, std::size_t line_number) {
    const std::size_t tab = line.find('\t');
    if (tab == std::string::npos) {
        throw std::invalid_argument("タブ区切りがない");
    }
    const std::string left = line.substr(0, tab);
    const std::string expected_text = line.substr(tab + 1);

    const std::size_t space = left.find(' ');
    const std::string kind_text = left.substr(0, space);
    const std::string cells_text = space == std::string::npos ? std::string{} : left.substr(space + 1);

    const PieceType kind = parse_kind(kind_text);
    const Board board = build_board(parse_cells(cells_text));
    const std::set<Candidate> expected = parse_candidates(expected_text);
    const std::set<Candidate> actual = to_legacy_set(enumerate_reachable_placements(board, kind, kSpawnX, kSpawnY));

    std::set<Candidate> missing;
    for (const Candidate& candidate : expected) {
        if (actual.find(candidate) == actual.end()) {
            missing.insert(candidate);
        }
    }
    std::set<Candidate> extra;
    for (const Candidate& candidate : actual) {
        if (expected.find(candidate) == expected.end()) {
            extra.insert(candidate);
        }
    }

    if (missing.empty() && extra.empty()) {
        return true;
    }
    std::fprintf(stderr, "不一致: 行=%zu 種類=%s 期待数=%zu 実際数=%zu\n", line_number, kind_text.c_str(),
                 expected.size(), actual.size());
    std::fprintf(stderr, "  不足（期待にあり実際になし）: %s\n", print_candidates(missing).c_str());
    std::fprintf(stderr, "  余分（実際にあり期待になし）: %s\n", print_candidates(extra).c_str());
    return false;
}

} // namespace

// {
//   責務: [main: 到達可能配置の期待値データと、C++の列挙結果を照合する]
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
