#include "kadoka/tetris/perfect_clear_readiness.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [テスト盤面の寸法と探索範囲の定数を保持する]
//   フィールド: [kBoardWidth: 盤面の列数 kBoardHeight: 盤面の表示行数 kMaxCompletionPieces: 仮想ミノの最大数 kMaxTargetRows: 完成対象の下段の最大行数]
//   処理: [perfect_clear_readiness_score の引数として使う]
//   補足: [探索範囲の値は既定値 kDefaultMaxCompletionPieces と kDefaultMaxTargetRows に合わせる]
// }
constexpr int kBoardWidth = 10;
constexpr int kBoardHeight = 20;
constexpr int kMaxCompletionPieces = 3;
constexpr int kMaxTargetRows = 4;

// {
//   責務: [既定のデータファイルのパスを保持する]
//   処理: [argv[1] が無いときに使う]
//   補足: [実行ディレクトリはリポジトリのルートを想定する]
// }
constexpr const char* kDefaultDataPath = "tests_cpp/data/pc_golden.txt";

// {
//   責務: [1行分の解析結果を保持する]
//   フィールド: [cells: 占有セルの座標の列 expected: 期待する準備度の点数]
//   副作用: [なし]
//   補足: [解析に成功した行だけを表す]
// }
struct ParsedLine {
    std::vector<Position> cells;
    int expected = 0;
};

// {
//   責務: [parse_int: 文字列全体を整数として読み取る]
//   処理: [std::from_chars で読み、文字列の末尾まで消費できたかを確認する]
//   引数: {
//     "text": "読み取る文字列",
//     "out": "読み取った整数の書き込み先"
//   }
//   戻り値: [全体が整数として読めたら true、それ以外は false]
//   副作用: [成功時だけ out に値を書く]
//   エラー: [なし。失敗は false で返す]
//   補足: [先頭の + や空白は許さない]
// }
bool parse_int(std::string_view text, int& out) {
    if (text.empty()) {
        return false;
    }
    int value = 0;
    const char* first = text.data();
    const char* last = text.data() + text.size();
    const auto [ptr, ec] = std::from_chars(first, last, value);
    if (ec != std::errc() || ptr != last) {
        return false;
    }
    out = value;
    return true;
}

// {
//   責務: [parse_cells: "x,y;x,y;..." 形式の占有セル欄を座標の列に変換する]
//   処理: [1: 空欄なら空の盤面として成功する 2: ';' で区切り、各要素を ',' で x と y に分ける 3: 整数として読めた座標を追加する]
//   引数: {
//     "field": "占有セル欄の文字列",
//     "cells": "解析結果の追加先"
//   }
//   戻り値: [全要素を解析できたら true、一つでも不正なら false]
//   副作用: [成功・失敗にかかわらず、解析できた途中までの座標を cells に追加することがある]
//   エラー: [不正な形式は false で返す。例外は送出しない]
//   補足: [範囲の検査は呼び出し側で行う]
// }
bool parse_cells(std::string_view field, std::vector<Position>& cells) {
    if (field.empty()) {
        return true;
    }
    std::size_t start = 0;
    while (true) {
        const std::size_t end = field.find(';', start);
        const std::string_view token =
            field.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
        const std::size_t comma = token.find(',');
        if (comma == std::string_view::npos) {
            return false;
        }
        int x = 0;
        int y = 0;
        if (!parse_int(token.substr(0, comma), x) || !parse_int(token.substr(comma + 1), y)) {
            return false;
        }
        cells.push_back({x, y});
        if (end == std::string_view::npos) {
            return true;
        }
        start = end + 1;
    }
}

// {
//   責務: [parse_line: データ行を占有セルの列と期待値に分解する]
//   処理: [1: タブが1つだけあることを確認する 2: タブの前をセル欄として解析する 3: タブの後を期待値として整数に読む]
//   引数: {
//     "line": "改行を除いたデータ行",
//     "out": "解析結果の書き込み先"
//   }
//   戻り値: [解析に成功したら true、失敗したら false]
//   副作用: [成功時だけ out を書き換える。失敗時の out の内容は使わない]
//   エラー: [形式が不正なら false で返す]
//   補足: [盤面の範囲の検査は行わない]
// }
bool parse_line(std::string_view line, ParsedLine& out) {
    const std::size_t tab = line.find('\t');
    if (tab == std::string_view::npos || line.find('\t', tab + 1) != std::string_view::npos) {
        return false;
    }
    ParsedLine parsed;
    if (!parse_cells(line.substr(0, tab), parsed.cells)) {
        return false;
    }
    if (!parse_int(line.substr(tab + 1), parsed.expected)) {
        return false;
    }
    out = parsed;
    return true;
}

// {
//   責務: [cells_in_board: 全てのセルが盤面の範囲内にあるかを確認する]
//   処理: [各座標の x が 0 以上 kBoardWidth 未満、y が 0 以上 kBoardHeight 未満かを調べる]
//   引数: {
//     "cells": "検査する座標の列"
//   }
//   戻り値: [全てのセルが範囲内なら true、一つでも外れていれば false]
//   副作用: [なし]
//   エラー: [なし]
//   補足: [重複する座標は検査に影響しない]
// }
bool cells_in_board(const std::vector<Position>& cells) {
    return std::all_of(cells.begin(), cells.end(), [](const Position& cell) {
        return cell.x >= 0 && cell.x < kBoardWidth && cell.y >= 0 && cell.y < kBoardHeight;
    });
}

}  // namespace

// {
//   責務: [main: 準備度の点数をデータファイルの期待値と照合する]
//   処理: [1: データファイルを開く 2: 各データ行を解析して盤面の範囲を検査する 3: perfect_clear_readiness_score の結果を期待値と比べる 4: 分布と不一致件数を表示する]
//   引数: {
//     "argc": "引数の個数",
//     "argv": "argv[1] にデータファイルのパスを受け取る。無ければ既定のパスを使う"
//   }
//   戻り値: [全行が解析でき、範囲内で、全て一致すれば0、それ以外は1]
//   副作用: [標準出力に分布を、標準エラーに不一致と解析失敗の行を出力する]
//   エラー: [ファイルを開けない場合は標準エラーに出して1を返す。解析失敗や範囲外の行は行番号を出して1を返す]
//   補足: [先頭が # の行は読み飛ばす。行番号は # 行を含むファイル上の行番号]
// }
int main(int argc, char* argv[]) {
    const std::string path = argc >= 2 ? argv[1] : kDefaultDataPath;
    std::ifstream input(path);
    if (!input) {
        std::fprintf(stderr, "cannot open data file: %s\n", path.c_str());
        return 1;
    }

    int line_number = 0;
    int parse_errors = 0;
    int mismatches = 0;
    int zero_count = 0;
    int positive_count = 0;
    int max_actual = 0;
    std::string line;
    while (std::getline(input, line)) {
        ++line_number;
        // Windows 形式の改行の \r を取り除く。
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        // # で始まる行はコメントとして読み飛ばす。
        if (!line.empty() && line.front() == '#') {
            continue;
        }

        ParsedLine parsed;
        if (!parse_line(line, parsed)) {
            std::fprintf(stderr, "PARSE ERROR: line %d\n", line_number);
            ++parse_errors;
            continue;
        }
        if (!cells_in_board(parsed.cells)) {
            std::fprintf(stderr, "OUT OF BOARD: line %d\n", line_number);
            ++parse_errors;
            continue;
        }

        const int actual = perfect_clear_readiness_score(parsed.cells, kBoardWidth, kBoardHeight,
                                                         kMaxCompletionPieces, kMaxTargetRows);
        if (actual == 0) {
            ++zero_count;
        } else {
            ++positive_count;
        }
        max_actual = std::max(max_actual, actual);
        if (actual != parsed.expected) {
            std::fprintf(stderr, "MISMATCH: line %d expected %d actual %d\n", line_number, parsed.expected, actual);
            ++mismatches;
        }
    }

    std::printf("distribution: zero=%d, nonzero=%d, max=%d\n", zero_count, positive_count, max_actual);
    if (parse_errors != 0) {
        std::fprintf(stderr, "parse or range errors: %d\n", parse_errors);
    }
    std::printf("mismatches: %d\n", mismatches);
    return (parse_errors != 0 || mismatches != 0) ? 1 : 0;
}
