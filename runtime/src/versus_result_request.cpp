#include "kadoka/tetris/runtime/versus_result_request.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "kadoka/tetris/runtime/json_min.hpp"
#include "kadoka/tetris/runtime/versus_autoplay.hpp"
#include "kadoka/tetris/runtime/versus_response.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/versus_session.hpp"

namespace kadoka::tetris::runtime {

namespace {

// 対戦結果要求の action の値
constexpr std::string_view kVersusResultAction = "versus_result";
// 対戦結果要求のフィールド名（action 以外に許されるのは seed と max_pieces だけ）
constexpr std::string_view kActionField = "action";
constexpr std::string_view kSeedField = "seed";
constexpr std::string_view kMaxPiecesField = "max_pieces";
// 対戦結果要求で使う CPU の強さ。要求に含まれないため固定し、ベンチマークの既定（Easy）と同じにする
constexpr CpuStrength kVersusResultStrength = CpuStrength::Easy;

/*
{
  "責務": { "join_sorted_names": "名前一覧を昇順に並べ、カンマと空白で連結する（既存の拒否理由と同じ形式）" },
  "処理": ["値渡しの一覧を昇順に並べる", "先頭以外の要素の前に ', ' を付けて連結する"],
  "引数": { "names": "連結する名前の一覧（並べ替えるため値渡し）" },
  "戻り値": { "joined": "連結後の文字列" },
  "副作用": { "なし": "引数の複製だけを並べ替え、外部状態を変えない" },
  "エラー": { "なし": "例外を送出しない" }
}
*/
std::string join_sorted_names(std::vector<std::string> names) {
    std::sort(names.begin(), names.end());
    std::string joined;
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i > 0) {
            joined += ", ";
        }
        joined += names[i];
    }
    return joined;
}

/*
{
  "責務": { "to_match_result": "run_versus_autoplay の結果を、応答生成用の MatchResult に写す" },
  "処理": ["勝者があれば winner の状態と勝者番号を持つ MatchResult を作る", "勝者が無ければ draw の状態の MatchResult を作る"],
  "引数": { "autoplay": "run_versus_autoplay が返した1局の結果" },
  "戻り値": { "result": "勝者があれば winner、無ければ draw の MatchResult" },
  "副作用": { "なし": "引数を変更せず、新しい値を返す" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["run_versus_autoplay は上限到達による引き分けも勝者なしで返すため、勝者なしは draw として扱う"]
}
*/
VersusSession::MatchResult to_match_result(const VersusAutoplayResult& autoplay) {
    // 勝者が無いのは上限到達による引き分けを含むため、draw として扱う
    if (autoplay.winner.has_value()) {
        return VersusSession::MatchResult{VersusSession::MatchStatus::winner, autoplay.winner};
    }
    return VersusSession::MatchResult{VersusSession::MatchStatus::draw, std::nullopt};
}

} // namespace

VersusResultParse parse_versus_result_request(std::string_view line) {
    VersusResultParse result;

    // JSON として読めない行は、既存の解析に任せて拒否理由を作らせる
    JsonValue data;
    try {
        data = parse_json(line);
    } catch (const std::invalid_argument&) {
        return result;
    }
    if (data.type() != JsonType::Object) {
        return result;
    }

    // action が対戦結果要求でなければ、通常の要求として扱う
    const JsonValue* action_value = find_member(data, kActionField);
    if (action_value == nullptr || action_value->type() != JsonType::String ||
        action_value->as_string() != kVersusResultAction) {
        return result;
    }
    result.is_versus_result = true;

    // 許されないフィールドを先に、欠落したフィールドを後に判定する（既存の要求と同じ順序）
    const JsonObject& object = data.as_object();
    std::vector<std::string> unknown_fields;
    for (const std::string& key : object.keys) {
        if (key != kActionField && key != kSeedField && key != kMaxPiecesField) {
            unknown_fields.push_back(key);
        }
    }
    if (!unknown_fields.empty()) {
        result.error = "unknown versus_result fields: " + join_sorted_names(unknown_fields);
        return result;
    }

    std::vector<std::string> missing_fields;
    if (find_member(data, kSeedField) == nullptr) {
        missing_fields.emplace_back(kSeedField);
    }
    if (find_member(data, kMaxPiecesField) == nullptr) {
        missing_fields.emplace_back(kMaxPiecesField);
    }
    if (!missing_fields.empty()) {
        result.error = "missing versus_result fields: " + join_sorted_names(missing_fields);
        return result;
    }

    // seed は0以上の整数だけを受け付ける（小数・真偽値・負数は拒否）
    const JsonValue* seed_value = find_member(data, kSeedField);
    if (seed_value->type() != JsonType::Integer || seed_value->as_integer() < 0) {
        result.error = "seed must be a nonnegative integer";
        return result;
    }

    // max_pieces は1以上 INT_MAX 以下の整数だけを受け付ける
    const JsonValue* max_pieces_value = find_member(data, kMaxPiecesField);
    constexpr std::int64_t kMaxPieces = std::numeric_limits<int>::max();
    if (max_pieces_value->type() != JsonType::Integer || max_pieces_value->as_integer() < 1 ||
        max_pieces_value->as_integer() > kMaxPieces) {
        result.error = "max_pieces must be a positive integer";
        return result;
    }

    result.ok = true;
    result.request.seed = static_cast<std::uint64_t>(seed_value->as_integer());
    result.request.max_pieces = static_cast<int>(max_pieces_value->as_integer());
    return result;
}

std::string run_versus_result_request(const VersusResultRequest& request) {
    // 対戦1局を既存の自動対戦で走らせ、その結果を平らな応答へ写す
    const VersusAutoplayResult autoplay = run_versus_autoplay(request.seed, kVersusResultStrength, request.max_pieces);
    return versus_response_to_json(to_match_result(autoplay));
}

} // namespace kadoka::tetris::runtime
