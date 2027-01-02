#include "kadoka/tetris/runtime/jsonl_dispatch.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/runtime/jsonl_request.hpp"
#include "kadoka/tetris/runtime/versus_result_request.hpp"

namespace kadoka::tetris::runtime {

namespace {

// JSONL の操作種類を、HeadlessRuntime が受け付ける SemanticAction に対応づける
// 引数 action: 解析済みの JSONL 操作種類
// 戻り値: 対応する SemanticAction
SemanticAction to_semantic_action(JsonlAction action) {
    switch (action) {
    case JsonlAction::MoveLeft:
        return SemanticAction::MoveLeft;
    case JsonlAction::MoveRight:
        return SemanticAction::MoveRight;
    case JsonlAction::RotateCw:
        return SemanticAction::RotateClockwise;
    case JsonlAction::RotateCcw:
        return SemanticAction::RotateCounterClockwise;
    case JsonlAction::SoftDrop:
        return SemanticAction::SoftDrop;
    case JsonlAction::HardDrop:
        return SemanticAction::HardDrop;
    case JsonlAction::Hold:
        return SemanticAction::Hold;
    }
    // 列挙子が追加された場合の防御。通常の入力では到達しない
    return SemanticAction::Hold;
}

} // namespace

std::string handle_jsonl_line(HeadlessRuntime& runtime, std::uint64_t& next_sequence, std::string_view line) {
    // action が versus_result の行は、対戦1局を実行して平らな応答を返す（S106。runtime と sequence は変えない）
    const VersusResultParse versus = parse_versus_result_request(line);
    if (versus.is_versus_result) {
        if (!versus.ok) {
            return jsonl_error_response(versus.error);
        }
        return run_versus_result_request(versus.request);
    }

    // 1行を解析し、拒否理由があればエラー応答で返す（状態は変えない）
    const JsonlParseResult parsed = parse_jsonl_request(line);
    if (!parsed.ok) {
        return jsonl_error_response(parsed.error);
    }

    // parse_jsonl_request は負数を拒否するため、ここでの変換は安全
    const auto player = static_cast<std::size_t>(parsed.request.player);
    if (player >= runtime.player_count()) {
        return jsonl_error_response("player が範囲外です");
    }

    // 現在 tick と次の sequence を付けて投入し、sequence を1進める
    const SemanticCommand command{
        player,
        runtime.current_tick(),
        next_sequence,
        to_semantic_action(parsed.request.action),
    };
    runtime.submit(command);
    ++next_sequence;
    return jsonl_success_response();
}

} // namespace kadoka::tetris::runtime
