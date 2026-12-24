#include "kadoka/tetris/runtime/cpu_action_runner.hpp"

#include "kadoka/tetris/placement_actions.hpp"

#include <cstddef>
#include <stdexcept>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "cpu_decision_to_commands": "CPUの1回分の配置決定を、行動間隔つきの意味コマンドの列へ変換する純関数" },
  "処理": [
    "決定に配置が無ければ、空の列を返して next_sequence を変えない",
    "placement_to_actions で出発点から目標配置までの操作列を得る",
    "hold が真なら、操作列の先頭へ Hold を追加する",
    "操作を先頭から順に、先頭は start_tick、以降は行動間隔ずつずらした tick へ割り当てる",
    "sequence は first_sequence から1ずつ増やして割り当てる",
    "使い終わった次の sequence を next_sequence へ返す"
  ],
  "引数": {
    "decision": "CPUの決定。placement が操作列の元、action_interval_ticks が操作間隔",
    "from": "出発点の操作中ミノ。placement_to_actions へそのまま渡す",
    "player": "コマンドの対象プレイヤー番号。0以上",
    "start_tick": "先頭の操作を割り当てる tick",
    "first_sequence": "先頭の操作へ割り当てる sequence",
    "next_sequence": "次に使う sequence を書き戻す出力。配置が無い時は変更しない"
  },
  "戻り値": { "commands": "操作順に並んだ意味コマンドの列。配置が無ければ空" },
  "副作用": { "next_sequence": "配置がある時だけ、使い終わった次の sequence へ更新する" },
  "エラー": {
    "std::invalid_argument": "action_interval_ticks が負、または player が負の場合",
    "伝播": "placement_to_actions から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "盤面は扱わない。配置の妥当性（置けるか）は decision.placement の有無だけで判定する",
    "操作列の最後は必ず HardDrop になる（placement_to_actions の仕様）",
    "間隔0の時は全操作が start_tick に割り当てられる",
    "hold が偽の時は従来どおり placement_to_actions の操作列だけを返す",
    "配置が無い時は hold が真でも空の列を返す（従来の挙動を維持）"
  ]
}
*/
std::vector<SemanticCommand> cpu_decision_to_commands(const CpuDecision& decision, const ActivePiece& from, int player,
                                                      std::uint64_t start_tick, std::uint64_t first_sequence,
                                                      std::uint64_t& next_sequence) {
    if (decision.action_interval_ticks < 0) {
        throw std::invalid_argument("cpu action interval must not be negative");
    }
    if (player < 0) {
        throw std::invalid_argument("cpu player index must not be negative");
    }
    // 置ける候補が無い時は、何も指令せず sequence も進めない
    if (!decision.placement.has_value()) {
        return {};
    }

    // hold が真なら、操作列の先頭へ Hold を置いてから配置の操作列を続ける
    std::vector<SemanticAction> actions;
    if (decision.hold) {
        actions.push_back(SemanticAction::Hold);
    }
    const std::vector<SemanticAction> placement_actions = placement_to_actions(from, decision.placement->placement);
    actions.insert(actions.end(), placement_actions.begin(), placement_actions.end());

    const auto player_index = static_cast<std::size_t>(player);
    const auto interval = static_cast<std::uint64_t>(decision.action_interval_ticks);

    std::vector<SemanticCommand> commands;
    commands.reserve(actions.size());
    std::uint64_t sequence = first_sequence;
    for (std::size_t index = 0; index < actions.size(); ++index) {
        // 先頭は start_tick、以降は行動間隔ずつ後ろの tick へ割り当てる
        SemanticCommand command{};
        command.player = player_index;
        command.tick = start_tick + static_cast<std::uint64_t>(index) * interval;
        command.sequence = sequence;
        command.action = actions[index];
        commands.push_back(command);
        ++sequence;
    }
    next_sequence = sequence;
    return commands;
}

} // namespace kadoka::tetris::runtime
