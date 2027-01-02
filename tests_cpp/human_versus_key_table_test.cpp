#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/runtime/input_bindings.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

using namespace kadoka::tetris;
using runtime::SemanticAction;

namespace {

// 人間対 CPU の既定キー表の一致テスト。文書（SDL2画面設計.md の「操作と割り当て」表、14件）と
// runtime の既定表（input_bindings の default_key_bindings）が同じであることを固定する。
// 文書かコードのどちらかが変わると失敗する。テストは文書を読むため、カレントディレクトリから親へ順に文書を探す。

// 既定キーの1件を表す。並びは（プレイヤー番号、操作名、キー名）。
using KeyEntry = std::tuple<std::size_t, std::string, std::string>;

// リポジトリのルートからの文書の相対パス。この文書の対象節の表を読む。
const char* const kDocRelPath = "docs/機能説明/SDL2画面設計.md";
// 文書の対象節の見出し。この見出しの直後の表を読む。
const char* const kSectionTitle = "### 操作と割り当て";

int g_failures = 0;

/*
{
  "責務": { "expect": "条件が偽のとき、失敗を標準エラーへ1行出して失敗数を増やす" },
  "処理": [
    "条件が真なら何もしない",
    "偽なら理由を標準エラーへ出し、失敗数を1増やす"
  ],
  "引数": {
    "ok": "確かめる条件",
    "message": "失敗時に出す理由"
  },
  "戻り値": [],
  "副作用": "失敗時に標準エラーへ出力し、g_failures を増やす"
}
*/
void expect(bool ok, std::string_view message) {
    if (!ok) {
        ++g_failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

/*
{
  "責務": { "trim_ascii": "文字列の前後のASCIIの空白を除いた文字列を返す" },
  "処理": [
    "先頭と末尾の空白文字（空白・タブ・改行など）の位置を探す",
    "空白だけなら空の文字列を返す",
    "その間の部分を返す"
  ],
  "引数": { "text": "整形する文字列。変更しない" },
  "戻り値": { "trimmed": "前後の空白を除いた文字列" },
  "副作用": "なし"
}
*/
std::string trim_ascii(std::string_view text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n\f\v");
    if (first == std::string_view::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t\r\n\f\v");
    return std::string(text.substr(first, last - first + 1));
}

/*
{
  "責務": { "split_table_row": "Markdown の表の1行を、前後の空白を除いたセルの列へ分ける" },
  "処理": [
    "先頭と末尾の '|' を外す",
    "残りを '|' で区切り、各セルの前後の空白を除く"
  ],
  "引数": { "line": "表の1行。変更しない" },
  "戻り値": { "cells": "セルの列。'|' で始まらない行は空の列" },
  "副作用": "なし"
}
*/
std::vector<std::string> split_table_row(std::string_view line) {
    std::vector<std::string> cells;
    const std::string trimmed = trim_ascii(line);
    if (trimmed.empty() || trimmed.front() != '|') {
        return cells;
    }
    // 先頭の '|' を外し、残りを区切る
    std::string_view rest = std::string_view(trimmed).substr(1);
    while (true) {
        const std::size_t bar = rest.find('|');
        if (bar == std::string_view::npos) {
            // 末尾の '|' の後ろは空なので、残りが空でなければセルとして加える
            const std::string last = trim_ascii(rest);
            if (!last.empty()) {
                cells.push_back(last);
            }
            break;
        }
        cells.push_back(trim_ascii(rest.substr(0, bar)));
        rest = rest.substr(bar + 1);
    }
    return cells;
}

/*
{
  "責務": { "strip_backticks": "バッククォートで囲まれた値から、囲みを外した文字列を取り出す" },
  "処理": [
    "前後が '`' で囲まれているかを確かめる",
    "囲まれていれば、内側の文字列を返す"
  ],
  "引数": { "cell": "表のセルの文字列。変更しない" },
  "戻り値": { "value": "内側の文字列。囲まれていない時は空" },
  "副作用": "なし"
}
*/
std::string strip_backticks(const std::string& cell) {
    if (cell.size() < 3 || cell.front() != '`' || cell.back() != '`') {
        return {};
    }
    return cell.substr(1, cell.size() - 2);
}

/*
{
  "責務": { "find_doc_path": "カレントディレクトリから親へ順にたどり、文書が存在する最初の場所の絶対パスを返す" },
  "処理": [
    "KADOKA_TEST_SOURCE_ROOT が定義されていれば、そのルートに kDocRelPath があるかを先に調べる",
    "カレントディレクトリを起点にする",
    "その場所に kDocRelPath の通常ファイルがあれば、そのパスを返す",
    "なければ親ディレクトリへ進み、同じ確認を繰り返す",
    "親がこれ以上ない（ルートに達した）時は空のパスを返す"
  ],
  "引数": [],
  "戻り値": { "path": "見つかった文書のパス。見つからなければ空" },
  "副作用": "ファイルの存在を調べるだけで、読み書きはしない"
}
*/
std::filesystem::path find_doc_path() {
    std::error_code ec;
    // ビルド用ディレクトリからも文書を見つけられるよう、CMake が渡すソースルートを先に調べる
#ifdef KADOKA_TEST_SOURCE_ROOT
    {
        const std::filesystem::path root_candidate = std::filesystem::path(KADOKA_TEST_SOURCE_ROOT) / kDocRelPath;
        if (std::filesystem::is_regular_file(root_candidate, ec)) {
            return root_candidate;
        }
    }
#endif
    std::filesystem::path dir = std::filesystem::current_path(ec);
    if (ec) {
        return {};
    }
    // 親へ順にたどり、文書が存在するディレクトリを探す
    while (true) {
        const std::filesystem::path candidate = dir / kDocRelPath;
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
  "責務": { "read_doc_key_table": "文書の対象節の表から、プレイヤー別の既定キーを読み出す" },
  "処理": [
    "find_doc_path で文書の場所を得る。見つからなければ「文書が見つからない」と標準エラーへ出して空を返す",
    "文書を開き、見出しの行を探す。開けなければ失敗として空を返す",
    "見出しの直後から、次の見出しまでの表の行を読む",
    "操作名・プレイヤー0のキー・プレイヤー1のキーがすべてバッククォートで囲まれた行だけを採る",
    "採った行ごとに、プレイヤー0とプレイヤー1の2件を作る"
  ],
  "引数": [],
  "戻り値": {
    "found": "見出しと表が見つかれば true",
    "entries": "読み出した既定キーの列（プレイヤー0の全操作、続けてプレイヤー1の全操作）"
  },
  "副作用": "文書を読むだけで、書き換えない"
}
*/
std::pair<bool, std::vector<KeyEntry>> read_doc_key_table() {
    std::vector<KeyEntry> entries;
    const std::filesystem::path doc_path = find_doc_path();
    if (doc_path.empty()) {
        std::cerr << "FAIL: 文書が見つからない: " << kDocRelPath << '\n';
        return {false, entries};
    }
    std::ifstream in(doc_path);
    if (!in) {
        return {false, entries};
    }
    bool in_section = false;
    bool in_table = false;
    std::string line;
    // 文書を1行ずつ読み、対象節の表を探す
    while (std::getline(in, line)) {
        if (!in_section) {
            if (trim_ascii(line) == kSectionTitle) {
                in_section = true;
            }
            continue;
        }
        // 次の見出しに達したら、対象節の終わり
        if (trim_ascii(line).rfind("#", 0) == 0) {
            break;
        }
        const std::vector<std::string> cells = split_table_row(line);
        if (cells.size() < 3) {
            // 表が始まった後の空行や本文で、表を終える
            if (in_table) {
                break;
            }
            continue;
        }
        in_table = true;
        // 見出しの行や区切りの行は、バッククォートで囲まれていないので除かれる
        const std::string action = strip_backticks(cells[0]);
        const std::string key0 = strip_backticks(cells[1]);
        const std::string key1 = strip_backticks(cells[2]);
        if (action.empty() || key0.empty() || key1.empty()) {
            continue;
        }
        entries.emplace_back(std::size_t{0}, action, key0);
        entries.emplace_back(std::size_t{1}, action, key1);
    }
    // プレイヤー0の全操作を先に、プレイヤー1の全操作を後にそろえる
    std::stable_sort(entries.begin(), entries.end(), [](const KeyEntry& a, const KeyEntry& b) {
        return std::get<0>(a) < std::get<0>(b);
    });
    return {in_section && in_table, entries};
}

/*
{
  "責務": { "read_code_key_table": "runtime の既定キー表を、文書と同じ形（プレイヤー、操作名、キー名）へ写す" },
  "処理": [
    "default_key_bindings で既定表を得る",
    "各要素の操作を semantic_action_name で操作名へ変換する",
    "（プレイヤー、操作名、キー名）の列を作る"
  ],
  "引数": [],
  "戻り値": { "entries": "既定表の件数（14件）と同じ長さの、キーの列" },
  "副作用": "なし"
}
*/
std::vector<KeyEntry> read_code_key_table() {
    std::vector<KeyEntry> entries;
    // 既定表の各要素を文書と同じ形へ写す
    for (const runtime::ActionKeyBinding& binding : runtime::default_key_bindings()) {
        entries.emplace_back(binding.player, std::string(runtime::semantic_action_name(binding.action)),
                             binding.key_name);
    }
    return entries;
}

/*
{
  "責務": { "test_doc_table_has_14_entries": "文書の既定キー表が、プレイヤー0と1の各7操作、計14件であることを確かめる" },
  "処理": [
    "文書の対象節と表が見つかることを調べる",
    "読み出した件数が14件で、プレイヤー0と1がそれぞれ7件であることを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。失敗は expect で記録する"
}
*/
void test_doc_table_has_14_entries() {
    const auto [found, entries] = read_doc_key_table();
    expect(found, "文書の「操作と割り当て」表が見つからない（文書の場所と見出しを確かめる）");
    expect(entries.size() == 14, "文書の既定キーが14件ではない");
    const auto player0 = std::count_if(entries.begin(), entries.end(),
                                       [](const KeyEntry& e) { return std::get<0>(e) == 0; });
    const auto player1 = std::count_if(entries.begin(), entries.end(),
                                       [](const KeyEntry& e) { return std::get<0>(e) == 1; });
    expect(player0 == 7, "文書のプレイヤー0の既定キーが7件ではない");
    expect(player1 == 7, "文書のプレイヤー1の既定キーが7件ではない");
}

/*
{
  "責務": { "test_code_table_has_14_entries": "runtime の既定キー表が、プレイヤー0と1の各7操作、計14件であることを確かめる" },
  "処理": [
    "default_key_bindings の件数が14件であることを調べる",
    "プレイヤーごとの件数が7件ずつであることを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。失敗は expect で記録する"
}
*/
void test_code_table_has_14_entries() {
    const std::vector<KeyEntry> entries = read_code_key_table();
    expect(entries.size() == 14, "既定表の件数が14件ではない");
    const auto player0 = std::count_if(entries.begin(), entries.end(),
                                       [](const KeyEntry& e) { return std::get<0>(e) == 0; });
    const auto player1 = std::count_if(entries.begin(), entries.end(),
                                       [](const KeyEntry& e) { return std::get<0>(e) == 1; });
    expect(player0 == 7, "既定表のプレイヤー0が7件ではない");
    expect(player1 == 7, "既定表のプレイヤー1が7件ではない");
}

/*
{
  "責務": { "test_doc_matches_code": "文書の既定キー表と runtime の既定表が、同じ組（プレイヤー、操作名、キー名）を同じ数だけ持つことを確かめる" },
  "処理": [
    "文書と既定表の両方を読み出す",
    "両方を同じ順序（並べ替え後）にそろえる",
    "14件の組が1件ずつ一致することを調べる"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。失敗は expect で記録する"
}
*/
void test_doc_matches_code() {
    std::vector<KeyEntry> doc = read_doc_key_table().second;
    std::vector<KeyEntry> code = read_code_key_table();
    std::sort(doc.begin(), doc.end());
    std::sort(code.begin(), code.end());
    expect(doc == code, "文書の既定キーと input_bindings の既定表が一致しない");
}

/*
{
  "責務": { "test_doc_keys_resolve_to_actions": "文書の各キーを action_for_key に渡すと、文書の操作名に対応する意味操作が返ることを確かめる" },
  "処理": [
    "文書の各行について、操作名を semantic_action_from_name で意味操作にする",
    "同じプレイヤーとキー名を action_for_key に渡し、その結果が一致することを調べる",
    "操作名が既知の7種でない場合は失敗として記録する"
  ],
  "引数": [],
  "戻り値": [],
  "副作用": "なし。失敗は expect で記録する"
}
*/
void test_doc_keys_resolve_to_actions() {
    const std::vector<KeyEntry> doc = read_doc_key_table().second;
    // 文書の各キーを、既定表の照会で引けることを調べる
    for (const KeyEntry& entry : doc) {
        const std::size_t player = std::get<0>(entry);
        const std::string& action_name = std::get<1>(entry);
        const std::string& key_name = std::get<2>(entry);
        try {
            const SemanticAction expected = runtime::semantic_action_from_name(action_name);
            const std::optional<SemanticAction> actual = runtime::action_for_key(player, key_name);
            expect(actual.has_value() && *actual == expected,
                   "文書のキーが action_for_key で文書の操作に対応しない");
        } catch (const std::invalid_argument&) {
            expect(false, "文書の操作名が既知の7種ではない");
        }
    }
}

} // namespace

int main() {
    test_doc_table_has_14_entries();
    test_code_table_has_14_entries();
    test_doc_matches_code();
    test_doc_keys_resolve_to_actions();
    return g_failures == 0 ? 0 : 1;
}
