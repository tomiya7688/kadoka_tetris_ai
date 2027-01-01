#include "kadoka/tetris/search_profile.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace kadoka::tetris;

namespace {

/*
{
  "責務": { "check": "条件が偽なら失敗を表示し、失敗件数を1増やす" },
  "処理": ["条件が偽なら名前付きで標準エラーに出す", "失敗件数を加算する"],
  "引数": {
    "ok": "検査結果",
    "name": "検査の名前",
    "failures": "失敗件数の集計先"
  },
  "戻り値": {},
  "副作用": { "標準エラー": "条件が偽のとき失敗の内容を出力する" }
}
*/
void check(bool ok, const std::string& name, int& failures) {
    // 条件が偽のときだけ失敗として数える
    if (!ok) {
        std::cerr << "FAIL: " << name << "\n";
        ++failures;
    }
}

/*
{
  "責務": { "find_decision_doc": "カレントディレクトリから親へ順にたどり、配布入口の切替計画の文書を探す" },
  "処理": [
    "現在のディレクトリを起点に、docs/機能説明/配布入口の切替計画.md が存在するかを調べる",
    "存在しなければ親ディレクトリへ移り、ルートに達するまで繰り返す"
  ],
  "引数": {},
  "戻り値": { "path": "見つかった文書のパス。見つからなければ空のパス" },
  "エラー": { "std::filesystem_error": "カレントディレクトリの取得に失敗した場合（外へは投げず空のパスを返す）" },
  "副作用": { "ファイルシステム": "読み取りのみを行う" },
  "補足": ["リポジトリのルートから実行することを前提にしない"]
}
*/
std::filesystem::path find_decision_doc() {
    // 実行場所から親へ順に、決定の文書を含むディレクトリを探す
    const std::filesystem::path relative =
        std::filesystem::path("docs") / "機能説明" / "配布入口の切替計画.md";
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::current_path(ec);
    if (ec) {
        return {};
    }
    while (true) {
        const std::filesystem::path candidate = dir / relative;
        if (std::filesystem::is_regular_file(candidate, ec)) {
            return candidate;
        }
        const std::filesystem::path parent = dir.parent_path();
        if (parent == dir) {
            return {};
        }
        dir = parent;
    }
}

/*
{
  "責務": { "read_file": "文書の全文を文字列として読む" },
  "処理": ["ファイルをバイナリモードで開く", "全体を文字列に読み込んで返す"],
  "引数": { "path": "読むファイルのパス" },
  "戻り値": { "text": "ファイルの内容。開けなければ空文字" },
  "副作用": { "ファイルシステム": "読み取りのみを行う" }
}
*/
std::string read_file(const std::filesystem::path& path) {
    // 開けない場合は空文字を返し、後段の検査で検出させる
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

/*
{
  "責務": { "section_between": "文書の「### 段階 1」節の本文を、次の「### 段階 2」までの範囲で切り出す" },
  "処理": [
    "段階 1 の見出しの位置を探す。無ければ空文字を返す",
    "段階 2 の見出しを段階 1 の後ろから探す。無ければ文末までを対象にする",
    "二つの位置の間の文字列を返す"
  ],
  "引数": { "text": "文書の全文" },
  "戻り値": { "section": "段階 1 の節の本文。見出しが無ければ空文字" },
  "副作用": "なし",
  "補足": ["見出しの文字列は文書の現行の表記に合わせている"]
}
*/
std::string section_stage1(const std::string& text) {
    // 段階 1 の節だけを対象にして、別の段階の記述を誤って数えないようにする
    const std::string head = "### 段階 1";
    const std::string next = "### 段階 2";
    const std::size_t begin = text.find(head);
    if (begin == std::string::npos) {
        return {};
    }
    const std::size_t end = text.find(next, begin + head.size());
    if (end == std::string::npos) {
        return text.substr(begin);
    }
    return text.substr(begin, end - begin);
}

/*
{
  "責務": { "default_strength_is_easy": "既定の CPU 強さ（Easy）の探索プロファイルが、決定どおりの値のままかを確かめる" },
  "処理": [
    "既定の強さを Easy として定義する",
    "search_profile_for の結果が、深さ 1・行動間隔 6・割引率 0.35 であることを確かめる"
  ],
  "引数": { "failures": "失敗件数の集計先" },
  "戻り値": {},
  "副作用": { "標準エラー": "値が変わっていれば失敗を出力する" },
  "補足": ["SDL 側の kVersusStrength（main_sdl.cpp）は読むだけで、ここでは参照しない"]
}
*/
void default_strength_is_easy(int& failures) {
    // 既定の強さ（Easy）の値が変わっていないことを固定する
    constexpr CpuStrength kDefaultStrength = CpuStrength::Easy;
    const SearchProfile profile = search_profile_for(kDefaultStrength);
    check(profile.search_depth == 1, "既定の強さ Easy の探索の深さは 1 のまま", failures);
    check(profile.action_interval_ticks == 6, "既定の強さ Easy の行動間隔は 6 のまま", failures);
    check(std::abs(profile.lookahead_discount - 0.35) < 1e-9, "既定の強さ Easy の先読み割引率は 0.35 のまま", failures);
}

/*
{
  "責務": { "decision_doc_states_default": "決定の文書の段階 1 の節に「対戦 CPU の強さは既定のまま」と書かれていることを確かめる" },
  "処理": [
    "文書を親へたどって探し、見つからなければ失敗とする",
    "文書を読み、段階 1 の節を切り出す",
    "節に決定の文言が含まれることを確かめる"
  ],
  "引数": { "failures": "失敗件数の集計先" },
  "戻り値": {},
  "副作用": { "標準エラー": "文書が無い、または文言が無い場合に失敗を出力する" }
}
*/
void decision_doc_states_default(int& failures) {
    // 決定の文言が段階 1 の節にあることを、文書から直接確かめる
    const std::filesystem::path doc = find_decision_doc();
    check(!doc.empty(), "決定の文書（配布入口の切替計画.md）が親ディレクトリに見つかる", failures);
    if (doc.empty()) {
        return;
    }
    const std::string section = section_stage1(read_file(doc));
    check(!section.empty(), "文書に「### 段階 1」の節がある", failures);
    check(section.find("対戦 CPU の強さは既定のまま") != std::string::npos,
          "段階 1 の節に「対戦 CPU の強さは既定のまま」と書かれている", failures);
}

} // namespace

int main() {
    int failures = 0;
    decision_doc_states_default(failures);
    default_strength_is_easy(failures);
    if (failures != 0) {
        std::cerr << failures << " 件の検査に失敗しました\n";
        return 1;
    }
    std::cout << "sdl_cpu_strength_default_test: OK\n";
    return 0;
}
