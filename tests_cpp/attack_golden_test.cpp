#include "kadoka/tetris/attack_rules.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace kadoka::tetris;

namespace {

// 引数を省略したときに読むデータファイルの既定パス。
constexpr const char* kDefaultDataPath = "tests_cpp/data/attack_golden.txt";

// 入力の組（lines, t_spin, back_to_back, combo, perfect_clear）を 0/1 と数字で並べたキー。
using Key = std::array<int, 5>;

// {
//   "責務": { "BodyRow": "本体の 1 行（入力の組と旧版の攻撃量）を保持する" },
//   "フィールド": { "key": "入力の組", "legacy": "旧版の攻撃量" }
// }
struct BodyRow {
    Key key{};
    int legacy = 0;
};

// {
//   "責務": { "DiffRow": "差分の節の 1 行（旧版と C++ の攻撃量）を保持する" },
//   "フィールド": { "legacy": "旧版の攻撃量", "cpp": "差分の節に記録された C++ の攻撃量" }
// }
struct DiffRow {
    int legacy = 0;
    int cpp = 0;
};

// {
//   "責務": { "MiniRow": "Mini 節の 1 行（入力の組と確定の攻撃量）を保持する" },
//   "フィールド": {
//     "lines": "消去したライン数（1 または 2）",
//     "back_to_back": "B2B か",
//     "combo": "消去後の連続数（1 連目で 1）",
//     "perfect_clear": "パーフェクトクリアか",
//     "expected": "確定の攻撃量（Mini の基本値に攻撃量の式を当てはめた値）"
//   }
// }
struct MiniRow {
    int lines = 0;
    bool back_to_back = false;
    int combo = 0;
    bool perfect_clear = false;
    int expected = 0;
};

// {
//   "責務": { "split_tabs": "タブ区切りの 1 行を欄ごとに分ける" },
//   "処理": ["タブの位置で切り、空の欄も残す"],
//   "引数": { "line": "タブ区切りの 1 行" },
//   "戻り値": { "fields": "欄の文字列の配列" },
//   "エラー": {},
//   "補足": ["末尾の改行は呼び出し元で取り除いてある"]
// }
std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find('\t', start);
        if (pos == std::string::npos) {
            fields.push_back(line.substr(start));
            break;
        }
        fields.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return fields;
}

// {
//   "責務": { "parse_int": "欄の文字列を整数に変換する（全体が数字でなければ失敗）" },
//   "処理": ["std::stoi で変換し、途中で止まった場合や例外の場合は false を返す"],
//   "引数": {
//     "text": "変換する欄の文字列",
//     "value": "変換結果の書き込み先"
//   },
//   "戻り値": { "ok": "変換に成功したか" },
//   "副作用": { "value": "成功時に値を書き込む" },
//   "エラー": {},
//   "補足": ["不正な欄で例外を投げずに読み込みを失敗させるために使う"]
// }
bool parse_int(const std::string& text, int& value) {
    try {
        std::size_t used = 0;
        value = std::stoi(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}

// {
//   "責務": { "parse_key": "欄の並びの先頭 5 つを入力の組に変換する" },
//   "処理": ["先頭 5 欄を整数にする", "失敗した欄があれば false を返す"],
//   "引数": {
//     "fields": "タブで分けた欄",
//     "key": "変換結果の書き込み先"
//   },
//   "戻り値": { "ok": "5 欄すべて整数に変換できたか" },
//   "副作用": { "key": "変換できた場合に値を書き込む" },
//   "エラー": {},
//   "補足": ["欄の順番は lines, t_spin, back_to_back, combo, perfect_clear"]
// }
bool parse_key(const std::vector<std::string>& fields, Key& key) {
    if (fields.size() < 5) {
        return false;
    }
    for (std::size_t i = 0; i < 5; ++i) {
        if (!parse_int(fields[i], key[i])) {
            return false;
        }
    }
    return true;
}

// {
//   "責務": { "load_golden": "データファイルの本体・差分の節・Mini の節を読み込む" },
//   "処理": [
//     "ファイルを開けなければ false を返す",
//     "空行と # の行を飛ばす",
//     "[本体]・[差分]・[Mini] の節の見出しで読み先を切り替える",
//     "本体は 6 欄、差分は 7 欄、Mini は 5 欄として解析する",
//     "解析できない行があれば false を返す"
//   ],
//   "引数": {
//     "path": "データファイルのパス",
//     "body": "本体の行を追加する先",
//     "diffs": "差分の行を追加する先（キーで引く）",
//     "mini": "Mini の行を追加する先"
//   },
//   "戻り値": { "ok": "読み込みに成功したか" },
//   "副作用": { "body": "本体の行を追加する", "diffs": "差分の行を追加する", "mini": "Mini の行を追加する" },
//   "エラー": {},
//   "補足": ["同じキーが本体に2回あれば読み込みを失敗にする"]
// }
bool load_golden(const std::string& path, std::vector<BodyRow>& body, std::map<Key, DiffRow>& diffs,
                 std::vector<MiniRow>& mini) {
    std::ifstream in(path);
    if (!in) {
        std::fprintf(stderr, "データファイルを開けない: %s\n", path.c_str());
        return false;
    }
    // 0 は読み込み前、1 は本体、2 は差分の節、3 は Mini の節。
    int section = 0;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        if (line == "[本体]") {
            section = 1;
            continue;
        }
        if (line == "[差分]") {
            section = 2;
            continue;
        }
        if (line == "[Mini]") {
            section = 3;
            continue;
        }
        const std::vector<std::string> fields = split_tabs(line);
        Key key{};
        if (section == 1) {
            if (!parse_key(fields, key) || fields.size() != 6) {
                std::fprintf(stderr, "本体の行を解析できない: %s\n", line.c_str());
                return false;
            }
            BodyRow row;
            row.key = key;
            if (!parse_int(fields[5], row.legacy)) {
                std::fprintf(stderr, "本体の攻撃量を解析できない: %s\n", line.c_str());
                return false;
            }
            body.push_back(row);
        } else if (section == 2) {
            if (!parse_key(fields, key) || fields.size() != 7) {
                std::fprintf(stderr, "差分の行を解析できない: %s\n", line.c_str());
                return false;
            }
            DiffRow row;
            if (!parse_int(fields[5], row.legacy) || !parse_int(fields[6], row.cpp)) {
                std::fprintf(stderr, "差分の攻撃量を解析できない: %s\n", line.c_str());
                return false;
            }
            diffs[key] = row;
        } else if (section == 3) {
            // Mini の行は 5 欄（lines, back_to_back, combo, perfect_clear, 確定の攻撃量）。
            Key values{};
            if (!parse_key(fields, values) || fields.size() != 5) {
                std::fprintf(stderr, "Mini の行を解析できない: %s\n", line.c_str());
                return false;
            }
            MiniRow row;
            row.lines = values[0];
            row.back_to_back = values[1] != 0;
            row.combo = values[2];
            row.perfect_clear = values[3] != 0;
            row.expected = values[4];
            mini.push_back(row);
        } else {
            std::fprintf(stderr, "節の前に行がある: %s\n", line.c_str());
            return false;
        }
    }
    return true;
}

} // namespace

// {
//   "責務": { "main": "旧版の期待値データと C++ の attack_for_clear を全件照合し、差分の節と一致するか確かめる" },
//   "処理": [
//     "データファイルのパスを引数または既定値から決める",
//     "本体と差分の節を読み込む",
//     "本体の各組で C++ の攻撃量を求める",
//     "差分の節に載っている組は C++ の値と差分の記録の両方を照合する",
//     "差分の節に無い組は旧版と C++ が一致することを確かめる",
//     "差分の節の各行が本体に存在し、旧版と C++ が実際に違うことを確かめる",
//     "Mini の節の各行で、mini を true にした C++ の値が確定の攻撃量と一致することを確かめる",
//     "件数と結果を表示する"
//   ],
//   "引数": { "argv[1]": "データファイルのパス（省略時は既定値）" },
//   "戻り値": { "exit_code": "全件一致（差分を含む）なら 0、それ以外は 1" },
//   "副作用": { "標準出力": "件数を表示する", "標準エラー": "不一致の内容を表示する" },
//   "エラー": { "読み込み失敗": "データファイルを開けない、または解析できない" },
//   "補足": ["差分は隠さず、差分の節の一覧と完全に一致することを求める"]
// }
int main(int argc, char** argv) {
    const std::string path = argc > 1 ? argv[1] : kDefaultDataPath;

    std::vector<BodyRow> body;
    std::map<Key, DiffRow> diffs;
    std::vector<MiniRow> mini;
    if (!load_golden(path, body, diffs, mini)) {
        return 1;
    }
    if (body.empty()) {
        std::fprintf(stderr, "本体の行が無い\n");
        return 1;
    }
    if (mini.empty()) {
        std::fprintf(stderr, "Mini の行が無い\n");
        return 1;
    }

    int matched = 0;
    int diff_matched = 0;
    int failures = 0;
    // 本体に現れた差分の組を数え、差分の節の全行が本体に対応しているか確かめる。
    std::map<Key, bool> seen_diff;

    for (const BodyRow& row : body) {
        const int cpp = attack_for_clear(row.key[0], row.key[3], row.key[2] != 0, row.key[1] != 0, row.key[4] != 0);

        const auto it = diffs.find(row.key);
        if (it == diffs.end()) {
            // 差分の節に無い組は、旧版と C++ が一致していなければならない。
            if (cpp == row.legacy) {
                ++matched;
            } else {
                ++failures;
                std::fprintf(stderr, "差分の節に無い不一致: lines=%d t=%d b2b=%d combo=%d pc=%d legacy=%d cpp=%d\n",
                             row.key[0], row.key[1], row.key[2], row.key[3], row.key[4], row.legacy, cpp);
            }
            continue;
        }

        // 差分の節に載っている組は、記録が本体と C++ の実際の値の両方に一致し、本当に違っていなければならない。
        const DiffRow& recorded = it->second;
        seen_diff[row.key] = true;
        if (recorded.legacy == row.legacy && recorded.cpp == cpp && row.legacy != cpp) {
            ++diff_matched;
        } else {
            ++failures;
            std::fprintf(stderr, "差分の記録が一致しない: lines=%d t=%d b2b=%d combo=%d pc=%d legacy=%d/%d cpp=%d/%d\n",
                         row.key[0], row.key[1], row.key[2], row.key[3], row.key[4], row.legacy, recorded.legacy, cpp,
                         recorded.cpp);
        }
    }

    // 差分の節の行がすべて本体に現れていること。
    for (const auto& entry : diffs) {
        if (seen_diff.find(entry.first) == seen_diff.end()) {
            ++failures;
            std::fprintf(stderr, "差分の節の行が本体に無い: lines=%d t=%d b2b=%d combo=%d pc=%d\n", entry.first[0],
                         entry.first[1], entry.first[2], entry.first[3], entry.first[4]);
        }
    }

    // Mini の節は、mini 引数を true にした C++ の値が確定の攻撃量と一致することを確かめる。
    int mini_matched = 0;
    for (const MiniRow& row : mini) {
        const int cpp = attack_for_clear(row.lines, row.combo, row.back_to_back, true, row.perfect_clear, true);
        if (cpp == row.expected) {
            ++mini_matched;
        } else {
            ++failures;
            std::fprintf(stderr, "Mini の不一致: lines=%d b2b=%d combo=%d pc=%d expected=%d cpp=%d\n", row.lines,
                         row.back_to_back, row.combo, row.perfect_clear, row.expected, cpp);
        }
    }

    std::printf("総数: %zu, 一致: %d, 差分: %zu（差分の一致: %d）, Mini: %zu（一致: %d）\n", body.size(), matched,
                diffs.size(), diff_matched, mini.size(), mini_matched);
    if (failures != 0) {
        std::fprintf(stderr, "失敗: %d 件\n", failures);
        return 1;
    }
    return 0;
}
