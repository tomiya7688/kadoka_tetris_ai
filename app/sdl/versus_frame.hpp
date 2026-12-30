#pragma once

#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <array>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace kadoka::tetris::sdl {

// {
//   "責務": ["advance_human_frame: 停止中でなければ人間対 CPU の対戦を 1 フレーム進める"],
//   "引数": ["paused: 停止状態", "session: 対戦状態", "actions: このフレームの入力", "queue・plan: CPU の操作列と計画 ID", "strength: CPU の強さ"],
//   "戻り値": ["なし"],
//   "副作用": ["停止中も actions を破棄する。実行中は session と CPU の状態を更新する"],
//   "エラー": ["対戦処理の例外を呼び出し元へ伝播する"]
// }
void advance_human_frame(bool paused, VersusSession& session, std::vector<runtime::SemanticAction>& actions,
                         std::array<std::deque<runtime::SemanticAction>, 2>& queue,
                         std::array<std::optional<std::uint64_t>, 2>& plan, CpuStrength strength);

} // namespace kadoka::tetris::sdl
