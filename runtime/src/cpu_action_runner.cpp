#include "kadoka/tetris/runtime/cpu_action_runner.hpp"

#include "kadoka/tetris/placement_actions.hpp"

#include <cstddef>
#include <stdexcept>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "cpu_decision_to_commands": "Hold を選ばない決定を、行動間隔つきの意味コマンドの列へ変換する純関数（6引数版）" },
  "処理": [
    "hold が真で配置がある時は、Hold後の出発点が無いため std::invalid_argument を送出する",
    "それ以外は7引数版へ、出発点 from を after_hold としても渡して委譲する（hold が偽なので after_hold は使わない）",
    "戻り値の列をそのまま返す"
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
    "std::invalid_argument": "action_interval_ticks が負、player が負、または hold が真で配置がある場合",
    "伝播": "placement_to_actions から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "hold が真の決定には、入れ替え後のミノの種別と出現位置が必要なので、7引数版を使う",
    "盤面は扱わない。配置の妥当性（置けるか）は decision.placement の有無だけで判定する",
    "操作列の最後は必ず HardDrop になる（placement_to_actions の仕様）",
    "間隔0の時は全操作が start_tick に割り当てられる",
    "配置が無い時は hold に関係なく空の列を返す（従来の挙動を維持）"
  ]
}
*/
std::vector<SemanticCommand> cpu_decision_to_commands(const CpuDecision& decision, const ActivePiece& from, int player,
                                                      std::uint64_t start_tick, std::uint64_t first_sequence,
                                                      std::uint64_t& next_sequence) {
    // Hold を選んだ決定は、Hold後に出現するミノの情報（7引数版の after_hold）が無いと組めないので拒否する
    if (decision.hold && decision.placement.has_value()) {
        throw std::invalid_argument("hold を選んだ決定には、Hold後のミノを渡す7引数版が必要");
    }
    // hold が偽なので after_hold は使われない。出発点として from をそのまま渡す。
    return cpu_decision_to_commands(decision, from, from, player, start_tick, first_sequence, next_sequence);
}

/*
{
  "責務": { "cpu_decision_to_commands": "CPUの1回分の配置決定を、Hold の有無に応じた意味コマンドの列へ変換する純関数（7引数版）" },
  "処理": [
    "決定に配置が無ければ、空の列を返して next_sequence を変えない",
    "hold が真なら、操作列の先頭へ Hold を追加し、配置の操作列の出発点を after_hold にする",
    "hold が偽なら、配置の操作列の出発点を従来どおり from にする",
    "placement_to_actions で出発点から目標配置までの操作列を得て、後ろへ続ける",
    "操作を先頭から順に、先頭は start_tick、以降は行動間隔ずつずらした tick へ割り当てる",
    "sequence は first_sequence から1ずつ増やして割り当てる",
    "使い終わった次の sequence を next_sequence へ返す"
  ],
  "引数": {
    "decision": "CPUの決定。placement が操作列の元、hold が Hold の有無、action_interval_ticks が操作間隔",
    "from": "Hold を使わない時の出発点となる現在の操作中ミノ",
    "after_hold": "Hold を使う時の出発点。Hold 後に操作するミノの種別（保有ミノ、保有が空なら次のミノ）と出現位置（GameState::spawn と同じ列・行0・回転0）",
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
    "after_hold の種別は decision.placement を作ったミノと同じである必要があり、この関数では検査しない（呼び出し側の責任）",
    "hold が偽の時は after_hold を使わない",
    "盤面は扱わない。配置の妥当性（置けるか）は decision.placement の有無だけで判定する",
    "操作列の最後は必ず HardDrop になる（placement_to_actions の仕様）",
    "間隔0の時は全操作が start_tick に割り当てられる",
    "配置が無い時は hold に関係なく空の列を返す（従来の挙動を維持）"
  ]
}
*/
std::vector<SemanticCommand> cpu_decision_to_commands(const CpuDecision& decision, const ActivePiece& from,
                                                      const ActivePiece& after_hold, int player,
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

    // hold が真なら Hold 後の出現位置を出発点にする。偽なら現在のミノの位置を出発点にする。
    const ActivePiece& origin = decision.hold ? after_hold : from;

    // hold が真なら、操作列の先頭へ Hold を置いてから配置の操作列を続ける
    std::vector<SemanticAction> actions;
    if (decision.hold) {
        actions.push_back(SemanticAction::Hold);
    }
    const std::vector<SemanticAction> placement_actions = placement_to_actions(origin, decision.placement->placement);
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
