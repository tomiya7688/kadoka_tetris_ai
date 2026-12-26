#include "kadoka/tetris/attack_rules.hpp"
#include "kadoka/tetris/game_state.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/versus_session.hpp"

#include <cstdint>
#include <cstdio>
#include <optional>
#include <utility>

using namespace kadoka::tetris;

namespace {

/*
{
  "責務": { "kSearchSeeds": "盤面と置き方の探索に使う GameState の乱数シードの上限" },
  "補足": ["シードごとに同じ操作を行うため、結果は毎回同じになる"]
}
*/
constexpr std::uint64_t kSearchSeeds = 50;

/*
{
  "責務": { "kMaxPiecesPerSeed": "1シードで置くピースの上限数" },
  "補足": ["上限内に目的の連続消去が出なければ、そのシードは諦めて次のシードを試す"]
}
*/
constexpr int kMaxPiecesPerSeed = 300;

/*
{
  "責務": { "kTargetScore": "目的の消去になる候補の評価点。通常候補の評価点より必ず大きい値" },
  "補足": ["通常候補の評価点は盤面の占有セルの y 合計（最大でも幅 × 高さ 程度）なので十分に小さい"]
}
*/
constexpr int kTargetScore = 1000000;

/*
{
  "責務": { "Choice": "1ピース分に選んだ操作（ホールドするかどうかと配置候補）を保持する" },
  "フィールド": {
    "found": "実行できる操作が見つかったか",
    "use_hold": "ホールドしてから配置するか",
    "candidate": "配置候補（回転数・基準列・基準行）"
  }
}
*/
struct Choice {
    bool found{};
    bool use_hold{};
    PlacementCandidate candidate{};
};

/*
{
  "責務": { "execute_candidate": "GameState の公開操作だけで配置候補の回転・横移動・ハードドロップを行う" },
  "処理": [
    "回転を最大3回まで行い、目標の回転数になったら止める",
    "基準列が目標になるまで横移動する",
    "移動や回転で目標に届かなければ失敗とする",
    "最後に hard_drop でロックまで進める"
  ],
  "引数": {
    "game": "操作する GameState（参照で変更する）",
    "target": "置きたい配置候補"
  },
  "戻り値": { "executed": "目標の配置でハードドロップまで行えたら true" },
  "副作用": { "game": "ピースを配置し、消去とスポーンを進める。失敗時も途中の操作が残る" },
  "補足": ["呼び出し元は必ず複製した GameState に対して呼ぶ（失敗時に盤面を戻せないため）"]
}
*/
bool execute_candidate(GameState& game, PlacementCandidate target) {
    for (int i = 0; i < 3 && game.active().rotation % 4 != target.rotation; ++i) {
        if (!game.rotate(1)) {
            return false;
        }
    }
    if (game.active().rotation % 4 != target.rotation) {
        return false;
    }
    while (game.active().x < target.x) {
        if (!game.move(1)) {
            return false;
        }
    }
    while (game.active().x > target.x) {
        if (!game.move(-1)) {
            return false;
        }
    }
    (void)game.hard_drop();
    return true;
}

/*
{
  "責務": { "simulate_option": "現在の GameState を複製し、ホールドの有無と配置候補を適用した結果を返す" },
  "処理": [
    "GameState を複製する",
    "use_hold なら複製に対して hold_piece を行う（失敗なら無効）",
    "execute_candidate で配置し、成功した複製を返す"
  ],
  "引数": {
    "game": "元の GameState（変更しない）",
    "use_hold": "ホールドしてから配置するか",
    "candidate": "配置候補"
  },
  "戻り値": { "after": "配置後の複製。操作できなければ空" },
  "副作用": { "なし": "元の GameState は変更しない" }
}
*/
std::optional<GameState> simulate_option(const GameState& game, bool use_hold, PlacementCandidate candidate) {
    GameState copy = game;
    if (use_hold && !copy.hold_piece()) {
        return std::nullopt;
    }
    if (!execute_candidate(copy, candidate)) {
        return std::nullopt;
    }
    return copy;
}

/*
{
  "責務": { "placement_score": "非目的の配置の評価点を求める。低く積むほど高く、穴列の列 0 を占有するほど大きく下げる" },
  "処理": [
    "占有セルの座標一覧を取得する",
    "列 0 以外の各セルは y を加える（低い行ほど大きい）",
    "列 0 の各セルは kWellPenalty を引く（穴列を塞がないため）"
  ],
  "引数": { "board": "評価する盤面" },
  "戻り値": { "score": "評価点。大きいほど良い" },
  "補足": ["列 0 は garbage 行の穴列であり、ここを塞ぐと目的の消去が出なくなる"]
}
*/
int placement_score(const Board& board) {
    constexpr int kWellPenalty = 1000;
    int score = 0;
    for (const Position& cell : board.occupied_cells()) {
        score += cell.x == 0 ? -kWellPenalty : cell.y;
    }
    return score;
}

/*
{
  "責務": { "choose_option": "1ピース分の操作を、目的の消去行数になる操作を優先して選ぶ" },
  "処理": [
    "通常の操作とホールドの操作（ホールド済みでなく保持ミノがある時のみ）を候補にする",
    "各候補を複製上で実行し、ロックの消去行数を調べる",
    "消去行数が target_lines の候補は kTargetScore を与え、それ以外は placement_score を評価点にする",
    "評価点が最も高い候補を選ぶ。同点なら列挙順で先頭の候補を残す"
  ],
  "引数": {
    "game": "現在の GameState（変更しない）",
    "target_lines": "目的の消去行数"
  },
  "戻り値": { "choice": "選んだ操作。実行可能な候補がなければ found が false" },
  "副作用": { "なし": "元の GameState は変更しない" }
}
*/
Choice choose_option(const GameState& game, int target_lines) {
    Choice best{};
    int best_score = -kTargetScore * 2;
    for (bool use_hold : {false, true}) {
        if (use_hold && (!game.hold().has_value() || game.hold_used())) {
            continue;
        }
        const PieceType kind = use_hold ? *game.hold() : game.active().kind;
        for (const PlacementCandidate candidate : enumerate_hard_drop_placements(game.board(), kind)) {
            const std::optional<GameState> after = simulate_option(game, use_hold, candidate);
            if (!after.has_value() || after->game_over() || !after->last_lock_event().has_value()) {
                continue;
            }
            const bool is_target = after->last_lock_event()->lines == target_lines;
            const int score = is_target ? kTargetScore : placement_score(after->board());
            if (!best.found || score > best_score) {
                best = Choice{true, use_hold, candidate};
                best_score = score;
            }
        }
    }
    return best;
}

/*
{
  "責務": { "run_pair_check": "実ロック経路（VersusSession）で、目的の消去が連続2回出た時に攻撃量が attack_for_clear と一致するかを確かめる" },
  "処理": [
    "シードごとに GameState を作り、底に穴列 0 の garbage 行を garbage_rows 行入れる",
    "VersusSession の player 0 の GameState を choose_option で選んだ操作で進め、advance で攻撃を集計する",
    "store_first_i が true なら、保持が空のときに最初の I を保持へ退避し、2回目の I を先に消去へ使えるようにする",
    "1連目（combo 1・消去行数 target_lines）の直後に 2連目（combo 2・消去行数 target_lines）が出たら、2回目の攻撃量を attack_for_clear の結果と比べる",
    "期待する B2B の有無と一致しない場合は失敗とする"
  ],
  "引数": {
    "label": "標準エラーへ出す項目名",
    "target_lines": "目的の消去行数（1 または 4）",
    "store_first_i": "最初の I を保持へ退避するか（テトリス用）",
    "garbage_rows": "最初に積む garbage 行の数",
    "expect_back_to_back": "2回目の消去で B2B が立っているべきか"
  },
  "戻り値": { "passed": "連続消去が見つかり、攻撃量が一致したら true" },
  "副作用": { "標準出力・標準エラー": "使ったシード、期待値、実測値、失敗理由を出力する" },
  "補足": [
    "2回目の combo は GameState::lock の規則により 2 になる（1連目が combo 1）",
    "テトリスの連続は I ミノが2つ必要なため、保持を使って2つ目の I を後から出す"
  ]
}
*/
bool run_pair_check(const char* label, int target_lines, bool store_first_i, int garbage_rows,
                    bool expect_back_to_back) {
    for (std::uint64_t seed = 1; seed <= kSearchSeeds; ++seed) {
        GameState first(seed);
        for (int row = 0; row < garbage_rows; ++row) {
            static_cast<void>(first.add_garbage({0}));
        }
        VersusSession session(std::move(first), GameState(seed + 1000), seed);
        GameState& game = session.game(0);

        bool stored = false;
        bool previous_was_first = false;
        for (int piece = 0; piece < kMaxPiecesPerSeed && !game.game_over(); ++piece) {
            if (store_first_i && !stored && !game.hold().has_value() && !game.hold_used() &&
                game.active().kind == PieceType::I) {
                // 最初の I は消去に使わず保持へ退避する。ホールドはロックを起こさない。
                static_cast<void>(game.hold_piece());
                stored = true;
            }

            const Choice choice = choose_option(game, target_lines);
            if (!choice.found) {
                break;
            }
            const int outgoing_before = session.result(0).outgoing_attack;
            if (choice.use_hold) {
                static_cast<void>(game.hold_piece());
            }
            if (!execute_candidate(game, choice.candidate)) {
                std::fprintf(stderr, "%s: 複製で成功した操作が実盤面で失敗した（seed %llu）\n", label,
                             static_cast<unsigned long long>(seed));
                return false;
            }
            const LockEvent event = *game.last_lock_event();
            session.advance();
            const int actual = session.result(0).outgoing_attack - outgoing_before;

            const bool is_target = event.lines == target_lines;
            if (is_target && event.combo == 2 && previous_was_first) {
                const int expected =
                    attack_for_clear(event.lines, event.combo, event.back_to_back, event.t_spin, event.perfect_clear);
                std::fprintf(stderr,
                             "%s: seed %llu, %d ピース目で 2 連目の %d 行消去（combo %d, B2B %s）、期待 %d / 実測 %d\n",
                             label, static_cast<unsigned long long>(seed), piece + 1, event.lines, event.combo,
                             event.back_to_back ? "true" : "false", expected, actual);
                if (event.back_to_back != expect_back_to_back) {
                    std::fprintf(stderr, "%s: B2B が期待 %s と異なる\n", label, expect_back_to_back ? "true" : "false");
                    return false;
                }
                return actual == expected;
            }
            previous_was_first = is_target && event.combo == 1;
        }
    }
    std::fprintf(stderr, "%s: %llu シードの探索で連続 %d 行消去の組に到達しなかった\n", label,
                 static_cast<unsigned long long>(kSearchSeeds), target_lines);
    return false;
}

} // namespace

/*
{
  "責務": { "main": "攻撃量の実ロック経路テストを実行し、1件でも不一致なら終了コード 1 を返す" },
  "処理": [
    "(a) 1行消去の連続（combo 1 → 2）で、2回目の攻撃量を attack_for_clear と比べる",
    "(b) テトリスの連続（combo 1 → 2、B2B あり）で、2回目の攻撃量を attack_for_clear と比べる",
    "どちらか失敗なら終了コード 1 を返す"
  ],
  "引数": { "なし": "コマンドライン引数は使わない" },
  "戻り値": { "exit_code": "全件一致で 0、不一致または到達失敗で 1" }
}
*/
int main() {
    // (a) 1行消去の連続。1行の攻撃量は combo によらず基本表で 0 のため、一致は「余計な攻撃が積まれない」ことの確認になる。
    const bool single_ok = run_pair_check("(a) 1行→1行", 1, false, 2, false);
    // (b) テトリスの連続。ホールドで I を2回に分けて使い、2回目は combo 2 と B2B で攻撃量が増える。
    const bool tetris_ok = run_pair_check("(b) テトリス→テトリス（B2B）", 4, true, 8, true);
    if (!single_ok || !tetris_ok) {
        std::fprintf(stderr, "versus_attack_pipeline_test: 失敗\n");
        return 1;
    }
    std::printf("versus_attack_pipeline_test: 全件一致\n");
    return 0;
}
