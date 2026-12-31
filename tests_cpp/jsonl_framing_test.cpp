// NDEBUG が定義されていても検証を必ず有効にするため、assert より前に打ち消す
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "kadoka/tetris/runtime/jsonl_framing.hpp"

#include <cassert>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

using namespace kadoka::tetris::runtime;

// {
//   責務: [main: JSONL の行分割（複数行・分割受信・CRLF・空行・上限超過の拒否と拒否後の状態）を検証する]
//   処理: [1: 1回で複数行を取り出す 2: 行の途中で分割された入力を保持する 3: CRLF と途中の CR を扱う 4: 空行を読み飛ばさない 5: 上限ちょうどは受け、超えると拒否する 6: 上限超過後の状態と取り出しを検証する 7: 1バイトずつの入力と一括入力の結果が同じことを検証する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0。失敗時は assert により非0で終了する]
// }
int main() {
    // 1回の追加で複数行を到着順に取り出せる
    {
        JsonlLineFramer framer;
        assert(framer.max_line_bytes() == JsonlLineFramer::kDefaultMaxLineBytes);
        assert(framer.append("a\nbb\nccc\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("a"));
        assert(framer.pop_line() == std::optional<std::string>("bb"));
        assert(framer.pop_line() == std::optional<std::string>("ccc"));
        assert(!framer.pop_line().has_value());
        assert(framer.status() == JsonlFramingStatus::Ok);
    }

    // 行の途中で分割された入力は、改行が届くまで保持される
    {
        JsonlLineFramer framer;
        assert(framer.append("ab") == JsonlFramingStatus::Ok);
        assert(!framer.pop_line().has_value());
        assert(framer.append("c\nd") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("abc"));
        // 改行が無い "d" は取り出せない
        assert(!framer.pop_line().has_value());
        assert(framer.append("\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("d"));
        assert(!framer.pop_line().has_value());
    }

    // CRLF の CR は取り除き、行の途中の CR は残す
    {
        JsonlLineFramer framer;
        assert(framer.append("x\r\ny\r\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("x"));
        assert(framer.pop_line() == std::optional<std::string>("y"));
        assert(!framer.pop_line().has_value());

        // 途中の CR は内容として残る
        assert(framer.append("a\rb\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("a\rb"));

        // CR と LF が別の追加で届いても CR を取り除く
        assert(framer.append("z\r") == JsonlFramingStatus::Ok);
        assert(!framer.pop_line().has_value());
        assert(framer.append("\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("z"));
    }

    // 空行は読み飛ばさず、空文字列の行として返す
    {
        JsonlLineFramer framer;
        assert(framer.append("\n\r\n\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>(""));
        assert(framer.pop_line() == std::optional<std::string>(""));
        assert(framer.pop_line() == std::optional<std::string>(""));
        assert(!framer.pop_line().has_value());
    }

    // 上限ちょうどの行は受け、上限を超える行は拒否する（改行と CR は内容に数えない）
    {
        JsonlLineFramer framer(4);
        assert(framer.max_line_bytes() == 4);
        assert(framer.append("abcd\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("abcd"));
        assert(framer.append("abcd\r\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("abcd"));

        // CR を除いて上限ちょうどなら、CR が分割されても受ける
        assert(framer.append("abcd\r") == JsonlFramingStatus::Ok);
        assert(framer.append("\n") == JsonlFramingStatus::Ok);
        assert(framer.pop_line() == std::optional<std::string>("abcd"));
    }

    // LF で終わる行が上限を超えたら拒否する（CR を除いても超える場合）
    {
        JsonlLineFramer framer(4);
        assert(framer.append("abcde\n") == JsonlFramingStatus::LineTooLong);
        assert(framer.status() == JsonlFramingStatus::LineTooLong);
        assert(!framer.pop_line().has_value());
    }

    // 改行が来る前に上限を超えた未完の行は、次の追加で拒否する
    {
        JsonlLineFramer framer(4);
        assert(framer.append("abcde") == JsonlFramingStatus::Ok);
        assert(framer.append("f") == JsonlFramingStatus::LineTooLong);
        assert(framer.status() == JsonlFramingStatus::LineTooLong);
        assert(!framer.pop_line().has_value());
    }

    // 上限超過後の状態: 拒否前に確定した行は取り出せ、以降の入力は読まれない
    {
        JsonlLineFramer framer(4);
        assert(framer.append("ok\nabcde\nxyz") == JsonlFramingStatus::LineTooLong);
        assert(framer.status() == JsonlFramingStatus::LineTooLong);
        // 拒否前の "ok" は取り出せる
        assert(framer.pop_line() == std::optional<std::string>("ok"));
        // 超過行より後の "xyz" は確定しない
        assert(!framer.pop_line().has_value());

        // 拒否後の追加は状態を変えず、行も生まない
        assert(framer.append("\n") == JsonlFramingStatus::LineTooLong);
        assert(framer.append("ab\n") == JsonlFramingStatus::LineTooLong);
        assert(!framer.pop_line().has_value());
        assert(framer.status() == JsonlFramingStatus::LineTooLong);
    }

    // 1バイトずつの入力と一括入力は、同じ行列を作る
    {
        const std::string input = "one\r\n\ntwo\nthree\r\n";
        JsonlLineFramer whole;
        assert(whole.append(input) == JsonlFramingStatus::Ok);

        JsonlLineFramer bytewise;
        for (char c : input) {
            assert(bytewise.append(std::string_view(&c, 1)) == JsonlFramingStatus::Ok);
        }

        const std::string expected[] = {"one", "", "two", "three"};
        for (const std::string& expected_line : expected) {
            assert(whole.pop_line() == std::optional<std::string>(expected_line));
            assert(bytewise.pop_line() == std::optional<std::string>(expected_line));
        }
        assert(!whole.pop_line().has_value());
        assert(!bytewise.pop_line().has_value());
    }

    return 0;
}
