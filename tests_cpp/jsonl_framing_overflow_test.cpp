// NDEBUG が定義されていても検証を必ず有効にするため、assert より前に打ち消す
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/jsonl_framing.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

using namespace kadoka::tetris::runtime;

namespace {

using Owner = std::unique_ptr<kt_runtime, decltype(&kt_destroy)>;

/*
{
  "責務": { "create_runtime": "テスト用の kt_runtime を1つ作る" },
  "処理": ["seed を1つ渡して kt_create を呼び、成功を確かめてからハンドルを所有する"],
  "引数": { "seed": "乱数の種" },
  "戻り値": { "runtime": "kt_destroy で解放されるハンドル" },
  "エラー": { "作成失敗": "assert により終了する" }
}
*/
Owner create_runtime(uint64_t seed) {
    kt_runtime* pointer = nullptr;
    const int32_t status = kt_create(&seed, 1, &pointer);
    assert(status == KT_OK);
    assert(pointer != nullptr);
    return Owner(pointer, kt_destroy);
}

// 正しい1行の要求（応答は {"ok":true,"queued":true}）
const std::string kValidLine = R"({"player":0,"action":"move_left"})";

// 上限（4096 バイト）を1バイト超える行。改行は含まない
const std::string kOverflowLine =
    R"({"player":0,"action":"move_left","pad":")" + std::string(JsonlLineFramer::kDefaultMaxLineBytes, 'x') + R"("})";

/*
{
  "責務": { "submit_line": "1行を kt_submit_jsonl_line へ渡し、応答を呼び出し側バッファへ書く" },
  "処理": [
    "応答バッファの容量を指定して kt_submit_jsonl_line を呼ぶ",
    "戻り値の状態コードをそのまま返す",
    "成功時は応答を response へ、必要長は response_length へ書かれる"
  ],
  "引数": {
    "owner": "kt_create で作ったハンドル",
    "sequence": "呼び出し側が所有する次の sequence 番号",
    "line": "改行を除いた1行",
    "response": "応答を書く呼び出し側バッファ",
    "capacity": "response のバイト数（NUL を含む）",
    "response_length": "応答長（または必要長）の出力先"
  },
  "戻り値": { "status": "kt_submit_jsonl_line の状態コード" }
}
*/
int32_t submit_line(const Owner& owner, uint64_t& sequence, const std::string& line, char* response,
                    uint32_t capacity, uint32_t& response_length) {
    return kt_submit_jsonl_line(owner.get(), line.data(), static_cast<uint32_t>(line.size()), &sequence, response,
                                capacity, &response_length);
}

/*
{
  "責務": { "test_overflow_enters_rejected_state": "上限超過の行で LineTooLong の拒否状態になり、以降は行を確定しないことを検証する" },
  "処理": [
    "上限超過の行と改行を1回で追加し、拒否の状態になることを確かめる",
    "拒否後に追加した入力は読まれず、状態が LineTooLong のままであることを確かめる",
    "超過の行は pop_line で取り出せないことを確かめる"
  ],
  "補足": ["拒否後に同じ分割器で回復しないことは、JSONL_TCP待ち受け.md の行の上限（接続を閉じる）に従う"]
}
*/
void test_overflow_enters_rejected_state() {
    JsonlLineFramer framer;
    assert(framer.status() == JsonlFramingStatus::Ok);
    assert(framer.append(kOverflowLine + "\n") == JsonlFramingStatus::LineTooLong);
    assert(framer.status() == JsonlFramingStatus::LineTooLong);
    assert(!framer.pop_line().has_value());

    // 拒否後の入力は読まれず、拒否の状態が保持される
    assert(framer.append(kValidLine + "\n") == JsonlFramingStatus::LineTooLong);
    assert(framer.status() == JsonlFramingStatus::LineTooLong);
    assert(!framer.pop_line().has_value());
}

/*
{
  "責務": { "test_overflow_split_across_chunks": "分割受信で上限を超えた時点で拒否され、それ以前の断片は行にならないことを検証する" },
  "処理": [
    "改行の無い入力を上限の手前まで分けて追加し、Ok のままであることを確かめる",
    "上限を1バイト超えた追加で LineTooLong になることを確かめる",
    "拒否された未完の行は pop_line で取り出せないことを確かめる"
  ]
}
*/
void test_overflow_split_across_chunks() {
    JsonlLineFramer framer;
    const std::string_view body = kOverflowLine;
    const std::size_t half = body.size() / 2;
    assert(framer.append(body.substr(0, half)) == JsonlFramingStatus::Ok);
    assert(framer.status() == JsonlFramingStatus::Ok);

    // 残りを追加すると上限を超えるため、改行の有無にかかわらず拒否される
    assert(framer.append(body.substr(half)) == JsonlFramingStatus::LineTooLong);
    assert(framer.status() == JsonlFramingStatus::LineTooLong);
    assert(!framer.pop_line().has_value());
}

/*
{
  "責務": { "test_limit_boundary": "上限ちょうどの行は受け、上限を1バイト超えた行は拒否することを検証する" },
  "処理": [
    "内容が上限ちょうどの行は Ok のまま取り出せることを確かめる",
    "上限ちょうどに末尾の CR を足した行は CR を除いて上限内として扱うことを確かめる",
    "内容が上限を1バイト超える行は LineTooLong になることを確かめる"
  ]
}
*/
void test_limit_boundary() {
    const std::size_t limit = JsonlLineFramer::kDefaultMaxLineBytes;

    JsonlLineFramer exact;
    assert(exact.append(std::string(limit, 'a') + "\n") == JsonlFramingStatus::Ok);
    const std::optional<std::string> exact_line = exact.pop_line();
    assert(exact_line.has_value() && exact_line->size() == limit);

    JsonlLineFramer crlf;
    assert(crlf.append(std::string(limit, 'a') + "\r\n") == JsonlFramingStatus::Ok);
    assert(crlf.pop_line() == std::optional<std::string>(std::string(limit, 'a')));

    JsonlLineFramer over;
    assert(over.append(std::string(limit + 1, 'a') + "\n") == JsonlFramingStatus::LineTooLong);
    assert(!over.pop_line().has_value());
}

/*
{
  "責務": { "test_overflow_is_not_submitted": "上限超過の行が kt_submit_jsonl_line へ渡されず、next_sequence が進まないことを検証する" },
  "処理": [
    "正しい行と超過の行を1回で追加し、分割器から取り出した行だけを kt_submit_jsonl_line へ渡す",
    "取り出せた正しい行の1件だけが投入され、next_sequence が1だけ進むことを確かめる",
    "超過の行は取り出せず、追加の超過入力でも next_sequence が変わらないことを確かめる"
  ],
  "引数": { "なし": "テスト内で runtime と分割器を作る" }
}
*/
void test_overflow_is_not_submitted() {
    Owner owner = create_runtime(1);
    uint64_t sequence = 0;
    char response[1024] = {};
    uint32_t response_length = 0;

    JsonlLineFramer framer;
    assert(framer.append(kValidLine + "\n" + kOverflowLine + "\n") == JsonlFramingStatus::LineTooLong);

    // 接続処理と同じく、取り出せた行だけを投入する
    int submitted = 0;
    while (const std::optional<std::string> line = framer.pop_line()) {
        assert(submit_line(owner, sequence, *line, response, sizeof(response), response_length) == KT_OK);
        ++submitted;
    }
    assert(submitted == 1);
    assert(sequence == 1);
    assert(std::string(response) == R"({"ok":true,"queued":true})");

    // 拒否後の超過入力は取り出せず、sequence も変わらない
    assert(framer.append(kOverflowLine + "\n") == JsonlFramingStatus::LineTooLong);
    assert(!framer.pop_line().has_value());
    assert(sequence == 1);
}

/*
{
  "責務": { "test_recovery_with_new_connection": "超過で拒否された後も、新しい分割器（新しい接続）では正しい行が投入できることを検証する" },
  "処理": [
    "超過で拒否された分割器を捨て、新しい分割器で正しい行を追加する",
    "正しい行が取り出せ、kt_submit_jsonl_line が成功して sequence が進むことを確かめる"
  ],
  "補足": ["拒否された分割器は状態を戻さないため、回復は接続の入れ替えで行う"]
}
*/
void test_recovery_with_new_connection() {
    Owner owner = create_runtime(2);
    uint64_t sequence = 0;
    char response[1024] = {};
    uint32_t response_length = 0;

    JsonlLineFramer rejected;
    assert(rejected.append(kOverflowLine + "\n") == JsonlFramingStatus::LineTooLong);

    JsonlLineFramer fresh;
    assert(fresh.append(kValidLine + "\n") == JsonlFramingStatus::Ok);
    const std::optional<std::string> line = fresh.pop_line();
    assert(line == std::optional<std::string>(kValidLine));
    assert(submit_line(owner, sequence, *line, response, sizeof(response), response_length) == KT_OK);
    assert(sequence == 1);
    assert(std::string(response) == R"({"ok":true,"queued":true})");
}

/*
{
  "責務": { "test_out_of_range_keeps_state": "応答バッファ不足の KT_OUT_OF_RANGE で sequence が変わらず、必要長が返ることを検証する" },
  "処理": [
    "最小未満の 25 バイトの容量で正しい行を渡し、KT_OUT_OF_RANGE と必要長 26 を確かめる",
    "sequence が変わらないことを確かめる",
    "26 バイトの容量で同じ行を渡すと KT_OK になり、sequence が1進むことを確かめる"
  ]
}
*/
void test_out_of_range_keeps_state() {
    Owner owner = create_runtime(3);
    uint64_t sequence = 0;
    char response[64] = {};
    uint32_t response_length = 0;

    assert(submit_line(owner, sequence, kValidLine, response, 25, response_length) == KT_OUT_OF_RANGE);
    assert(response_length == 26);
    assert(sequence == 0);

    assert(submit_line(owner, sequence, kValidLine, response, 26, response_length) == KT_OK);
    assert(response_length == 25);
    assert(sequence == 1);
    assert(std::string(response) == R"({"ok":true,"queued":true})");
}

/*
{
  "責務": { "test_error_retry_is_not_duplicated": "エラー応答が KT_OUT_OF_RANGE になっても、必要長で再試行した時に二重投入にならないことを検証する" },
  "処理": [
    "不正な JSON を最小の容量で渡し、KT_OUT_OF_RANGE と必要長を得る",
    "必要長のバッファで同じ行を再度渡し、KT_OK とエラー応答の形を確かめる",
    "エラー応答は副作用を持たないため、sequence が変わらないことを確かめる"
  ]
}
*/
void test_error_retry_is_not_duplicated() {
    Owner owner = create_runtime(4);
    uint64_t sequence = 0;
    const std::string broken = R"({"player":0,"action":)";
    char small[26] = {};
    uint32_t needed = 0;

    assert(submit_line(owner, sequence, broken, small, sizeof(small), needed) == KT_OUT_OF_RANGE);
    assert(needed > sizeof(small));
    assert(sequence == 0);

    std::string wide(needed, '\0');
    uint32_t response_length = 0;
    assert(submit_line(owner, sequence, broken, wide.data(), needed, response_length) == KT_OK);
    assert(sequence == 0);
    assert(std::string(wide.c_str()).rfind(R"({"ok":false,"error":")", 0) == 0);
}

} // namespace

int main() {
    test_overflow_enters_rejected_state();
    test_overflow_split_across_chunks();
    test_limit_boundary();
    test_overflow_is_not_submitted();
    test_recovery_with_new_connection();
    test_out_of_range_keeps_state();
    test_error_retry_is_not_duplicated();
    return 0;
}
