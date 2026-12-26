#include "kadoka/tetris/tspin_readiness.hpp"

#include "kadoka/tetris/tetromino.hpp"

#include <charconv>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace kadoka::tetris;
using namespace kadoka::tetris::tspin_readiness;

namespace {

// 照合に使う盤面の寸法。best_attack の呼び出しと範囲確認の両方で使う。
constexpr int kBoardWidth = 10;
constexpr int kBoardHeight = 20;

// 引数を省略したときに読むデータファイルの既定パス。
constexpr const char* kDefaultDataPath = "tests_cpp/data/tspin_golden.txt";

// {
//   責務: [ParsedLine: 1データ行を解析した結果を保持する]
//   処理: [解析に成功した行の占有セルと期待値を入れる]
//   フィールド: [ok: 解析に成功したか cells: 占有セルの座標 expected: 期待する攻撃量]
//   副作用: [なし]
//   補足: [ok が false のとき cells と expected は使わない]
// }
struct ParsedLine {
    bool ok{false};
    std::vector<Position> cells{};
    int expected{0};
};

// {
//   責務: [parse_cell: 'x,y' 形式の1セルを読み、盤面の範囲内か確かめる]
//   処理: [1: ',' で2つに分ける 2: 各部分を整数として全文字消費で読む 3: 0<=x<幅 かつ 0<=y<高さ を確かめる]
//   引数: [token: 1セル分の文字列 out: 読めたセルの格納先]
//   戻り値: [形式が正しく盤面の範囲内なら true]
//   副作用: [out へ読んだ座標を書く（失敗時は書き換えない）]
//   エラー: [形式不正や範囲外は false を返す。例外は使わない]
//   補足: [重複したセルは許すため、ここでは扱わない]
// }
bool parse_cell(std::string_view token, Position& out) {
    const std::size_t comma = token.find(',');
    if (comma == std::string_view::npos) {
        return false;
    }
    const std::string_view x_text = token.substr(0, comma);
    const std::string_view y_text = token.substr(comma + 1);

    int x = 0;
    const auto x_result = std::from_chars(x_text.data(), x_text.data() + x_text.size(), x);
    if (x_result.ec != std::errc{} || x_result.ptr != x_text.data() + x_text.size()) {
        return false;
    }

    int y = 0;
    const auto y_result = std::from_chars(y_text.data(), y_text.data() + y_text.size(), y);
    if (y_result.ec != std::errc{} || y_result.ptr != y_text.data() + y_text.size()) {
        return false;
    }

    // 盤面の外にあるセルは解析エラーとして扱う。
    if (x < 0 || x >= kBoardWidth || y < 0 || y >= kBoardHeight) {
        return false;
    }

    out = Position{x, y};
    return true;
}

// {
//   責務: [parse_line: データ1行を占有セルの列と期待値に分ける]
//   処理: [1: タブで2つに分ける 2: セル列を ';' で分けて parse_cell に渡す 3: 結果を整数として全文字消費で読む]
//   引数: [line: 改行を除いた1行の文字列]
//   戻り値: [解析に成功した ParsedLine（ok が true）。失敗なら ok が false]
//   副作用: [なし]
//   エラー: [タブが無い・余分なタブがある・セルが不正・結果が整数でない場合は ok を false にする]
//   補足: [占有セルが空の行は空盤面として扱う]
// }
ParsedLine parse_line(std::string_view line) {
    ParsedLine result{};

    const std::size_t tab = line.find('\t');
    if (tab == std::string_view::npos) {
        return result;
    }
    const std::string_view cells_text = line.substr(0, tab);
    const std::string_view value_text = line.substr(tab + 1);

    // 期待値の部分にタブが残っている行は形式不正とする。
    if (value_text.find('\t') != std::string_view::npos) {
        return result;
    }

    int expected = 0;
    const auto value_result = std::from_chars(value_text.data(), value_text.data() + value_text.size(), expected);
    if (value_result.ec != std::errc{} || value_result.ptr != value_text.data() + value_text.size()) {
        return result;
    }

    std::vector<Position> cells;
    std::size_t start = 0;
    while (!cells_text.empty() && start <= cells_text.size()) {
        const std::size_t semi = cells_text.find(';', start);
        const std::size_t end = (semi == std::string_view::npos) ? cells_text.size() : semi;
        Position cell{};
        if (!parse_cell(cells_text.substr(start, end - start), cell)) {
            return result;
        }
        cells.push_back(cell);
        if (semi == std::string_view::npos) {
            break;
        }
        start = semi + 1;
    }

    result.ok = true;
    result.cells = std::move(cells);
    result.expected = expected;
    return result;
}

} // namespace

// {
//   責務: [main: 期待値データファイルの各行を best_attack の結果と照合する]
//   処理: [1: データファイルを開く 2: '#' 以外の各行を解析する 3: 解析できた行で best_attack を呼び期待値と比べる 4: 件数を表示する]
//   引数: [argc: 引数の数 argv: argv[1] にデータファイルのパス。省略時は既定パスを使う]
//   戻り値: [解析エラーも不一致も無ければ0、1件でもあれば1]
//   副作用: [標準エラーへ解析エラー・不一致の行を書く。標準出力へ件数を書く]
//   エラー: [ファイルを開けない、有効なデータ行が1件も無い場合は1を返す]
//   補足: [期待値非0の件数は偏りの確認用に表示する。最後の行は不一致件数]
// }
int main(int argc, char** argv) {
    const char* path = (argc >= 2) ? argv[1] : kDefaultDataPath;

    std::ifstream in{path};
    if (!in) {
        std::fprintf(stderr, "データファイルを開けません: %s\n", path);
        return 1;
    }

    int line_no = 0;
    int parsed_count = 0;
    int parse_errors = 0;
    int nonzero_count = 0;
    int mismatches = 0;

    std::string line;
    while (std::getline(in, line)) {
        ++line_no;

        // 先頭が '#' の行はコメントとして読み飛ばす。
        if (!line.empty() && line.front() == '#') {
            continue;
        }

        // 末尾の CR（CRLF 改行）は除く。
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        const ParsedLine parsed = parse_line(line);
        if (!parsed.ok) {
            std::fprintf(stderr, "解析エラー: 行 %d\n", line_no);
            ++parse_errors;
            continue;
        }

        ++parsed_count;
        if (parsed.expected != 0) {
            ++nonzero_count;
        }

        const int actual = best_attack(parsed.cells, kBoardWidth, kBoardHeight);
        if (actual != parsed.expected) {
            std::fprintf(stderr, "不一致: 行 %d 期待値=%d 実際=%d\n", line_no, parsed.expected, actual);
            ++mismatches;
        }
    }

    if (parsed_count == 0 && parse_errors == 0) {
        std::fprintf(stderr, "有効なデータ行がありません: %s\n", path);
        return 1;
    }

    std::printf("解析エラー件数: %d\n", parse_errors);
    std::printf("期待値非0の件数: %d（判定行 %d 件中）\n", nonzero_count, parsed_count);
    std::printf("不一致件数: %d\n", mismatches);

    return (parse_errors > 0 || mismatches > 0) ? 1 : 0;
}
