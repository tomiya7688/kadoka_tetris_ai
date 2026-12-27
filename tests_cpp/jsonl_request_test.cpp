// NDEBUG が定義されていても検証を必ず有効にするため、assert より前に打ち消す
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "kadoka/tetris/runtime/jsonl_request.hpp"

#include <cassert>
#include <cstddef>
#include <string>

using namespace kadoka::tetris::runtime;

// {
//   責務: [main: JSONL の1行要求の解析と応答文字列を検証する]
//   処理: [1: 正常な7 action を検証する 2: 不正な action を拒否する 3: player 欠落を拒否する 4: JSON 不正を拒否する 5: 閉じ括弧欠落と末尾余分文字を拒否する 6: 応答文字列を検証する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0。失敗時は assert により非0で終了する]
// }
int main() {
    // 正常な7 action を解析できる
    {
        const std::string names[] = {"move_left", "move_right", "rotate_cw", "rotate_ccw", "soft_drop", "hard_drop", "hold"};
        const JsonlAction expected[] = {
            JsonlAction::MoveLeft,
            JsonlAction::MoveRight,
            JsonlAction::RotateCw,
            JsonlAction::RotateCcw,
            JsonlAction::SoftDrop,
            JsonlAction::HardDrop,
            JsonlAction::Hold,
        };
        for (std::size_t i = 0; i < 7; ++i) {
            const std::string line = R"({"player":1,"action":")" + names[i] + R"("})";
            const JsonlParseResult result = parse_jsonl_request(line);
            assert(result.ok);
            assert(result.error.empty());
            assert(result.request.player == 1);
            assert(result.request.action == expected[i]);
            assert(jsonl_action_name(expected[i]) == names[i]);
        }
    }

    // player の境界値（0 は有効、負数は無効）
    {
        const JsonlParseResult zero = parse_jsonl_request(R"({"player":0,"action":"hold"})");
        assert(zero.ok && zero.request.player == 0);
        const JsonlParseResult negative = parse_jsonl_request(R"({"player":-1,"action":"hold"})");
        assert(!negative.ok);
        assert(negative.error == "player must be a nonnegative integer");
    }

    // 不正な action を拒否する（未知の文字列・大文字・非文字列）
    {
        const JsonlParseResult unknown = parse_jsonl_request(R"({"player":0,"action":"jump"})");
        assert(!unknown.ok);
        assert(unknown.error == "unknown action");

        const JsonlParseResult upper = parse_jsonl_request(R"({"player":0,"action":"HOLD"})");
        assert(!upper.ok);
        assert(upper.error == "unknown action");

        const JsonlParseResult not_string = parse_jsonl_request(R"({"player":0,"action":3})");
        assert(!not_string.ok);
        assert(not_string.error == "unknown action");
    }

    // parse_jsonl_action は大文字の操作名を拒否する（完全一致）
    {
        assert(!parse_jsonl_action("HOLD").has_value());
        assert(!parse_jsonl_action("Move_Left").has_value());
        assert(parse_jsonl_action("hold").has_value());
    }

    // parse_jsonl_action は前後の空白を含む操作名を拒否する（完全一致）
    {
        assert(!parse_jsonl_action(" hold").has_value());
        assert(!parse_jsonl_action("hold ").has_value());
    }

    // parse_jsonl_request は大文字と前後の空白を含む action を unknown action として拒否する
    {
        const JsonlParseResult title = parse_jsonl_request(R"({"player":0,"action":"Hold"})");
        assert(!title.ok);
        assert(title.error == "unknown action");

        const JsonlParseResult padded = parse_jsonl_request(R"({"player":0,"action":" hold "})");
        assert(!padded.ok);
        assert(padded.error == "unknown action");
    }

    // player 欠落を拒否する
    {
        const JsonlParseResult result = parse_jsonl_request(R"({"action":"hold"})");
        assert(!result.ok);
        assert(result.error == "missing input action fields: player");
    }

    // JSON 不正と形式違いを拒否する
    {
        const JsonlParseResult broken = parse_jsonl_request(R"({"player":0,"action":)");
        assert(!broken.ok);
        assert(broken.error.rfind("invalid input action JSON: ", 0) == 0);

        const JsonlParseResult blank = parse_jsonl_request("   ");
        assert(!blank.ok);
        assert(blank.error == "input action must not be empty");

        const JsonlParseResult array = parse_jsonl_request(R"([1,2])");
        assert(!array.ok);
        assert(array.error == "input action must be an object");

        const JsonlParseResult extra = parse_jsonl_request(R"({"player":0,"action":"hold","x":1})");
        assert(!extra.ok);
        assert(extra.error == "unknown input action fields: x");
    }

    // 閉じ括弧の欠落と末尾の余分な文字を拒否する（値は完結しているが文法が崩れた行）
    {
        const JsonlParseResult no_close = parse_jsonl_request(R"({"player":0,"action":"hold")");
        assert(!no_close.ok);
        assert(no_close.error.rfind("invalid input action JSON: ", 0) == 0);

        const JsonlParseResult trailing = parse_jsonl_request(R"({"player":0,"action":"hold"}x)");
        assert(!trailing.ok);
        assert(trailing.error.rfind("invalid input action JSON: ", 0) == 0);
    }

    // 応答文字列の形式
    {
        assert(jsonl_success_response() == R"({"ok":true,"queued":true})");
        assert(jsonl_error_response("unknown action") == R"({"ok":false,"error":"unknown action"})");
        assert(jsonl_error_response("a\"b\\c\n") == R"({"ok":false,"error":"a\"b\\c\n"})");
    }

    return 0;
}
