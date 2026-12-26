// NDEBUG が定義されていても検証を必ず有効にするため、assert より前に打ち消す
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "kadoka/tetris/runtime/jsonl_dispatch.hpp"

#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/runtime/jsonl_request.hpp"

using namespace kadoka::tetris::runtime;

// {
//   責務: [main: JSONL の1行要求を HeadlessRuntime へ流す handle_jsonl_line を検証する]
//   処理: [1: 正常な move_left で成功応答と sequence 増加を検証する 2: JSON 不正で応答と sequence 不変を検証する 3: 存在しない player でエラー応答と sequence 不変を検証する 4: 未知の操作名 NOPE でエラー応答と sequence・tick 不変を検証する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0。失敗時は assert により非0で終了する]
// }
int main() {
    // 2プレイヤーの runtime を用意する（player 0 と 1 が有効）
    const std::vector<std::uint64_t> seeds = {11, 29};

    // 正常な move_left は成功応答を返し、sequence を1進める
    {
        HeadlessRuntime runtime(seeds);
        std::uint64_t next_sequence = 0;
        const std::string response = handle_jsonl_line(runtime, next_sequence, R"({"player":0,"action":"move_left"})");
        assert(response == jsonl_success_response());
        assert(next_sequence == 1);
        assert(runtime.current_tick() == 0);
    }

    // JSON 不正な行はエラー応答を返し、sequence を変えない
    {
        HeadlessRuntime runtime(seeds);
        std::uint64_t next_sequence = 5;
        const std::string response = handle_jsonl_line(runtime, next_sequence, R"({"player":0,"action":)");
        assert(response.rfind(R"({"ok":false,"error":")", 0) == 0);
        assert(response == jsonl_error_response(parse_jsonl_request(R"({"player":0,"action":)").error));
        assert(next_sequence == 5);
    }

    // 存在しない player（9）はエラー応答を返し、submit せず sequence を変えない
    {
        HeadlessRuntime runtime(seeds);
        std::uint64_t next_sequence = 7;
        const std::string response = handle_jsonl_line(runtime, next_sequence, R"({"player":9,"action":"move_left"})");
        assert(response.rfind(R"({"ok":false,"error":")", 0) == 0);
        assert(response != jsonl_success_response());
        assert(next_sequence == 7);
        assert(runtime.current_tick() == 0);
    }

    // 未知の操作名 NOPE はエラー応答を返し、submit せず sequence と tick を変えない
    {
        HeadlessRuntime runtime(seeds);
        std::uint64_t next_sequence = 3;
        const std::string response = handle_jsonl_line(runtime, next_sequence, R"({"player":0,"action":"NOPE"})");
        assert(response.rfind(R"({"ok":false,"error":")", 0) == 0);
        assert(response == jsonl_error_response(parse_jsonl_request(R"({"player":0,"action":"NOPE"})").error));
        assert(next_sequence == 3);
        assert(runtime.current_tick() == 0);
    }

    return 0;
}
