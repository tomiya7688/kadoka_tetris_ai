#include "kadoka/tetris/runtime/jsonl_framing.hpp"

#include <utility>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "JsonlLineFramer::JsonlLineFramer": "上限バイト数を指定して空の分割器を作る" },
  "処理": ["上限を保持する", "未完の行と完成行を空にする", "状態を Ok にする"],
  "引数": { "max_line_bytes": "1行の上限バイト数（改行と末尾の CR を除く）" }
}
*/
JsonlLineFramer::JsonlLineFramer(std::size_t max_line_bytes) : max_line_bytes_(max_line_bytes) {}

/*
{
  "責務": { "JsonlLineFramer::append": "受信したバイト列を追加し、完全な行を確定する" },
  "処理": [
    "状態が LineTooLong なら何もせず返す",
    "LF の位置で区切り、区切った部分を未完の行へ連結する",
    "連結前に、未完の行と部分の合計が上限 + 1 を超えるなら拒否する",
    "LF で終わるなら末尾の CR を除いた長さを確かめ、上限内なら完成行へ移す",
    "LF が無い末尾は未完の行として保持する"
  ],
  "引数": { "bytes": "TCP から受けた任意の長さのバイト列" },
  "戻り値": { "status": "追加後の状態。拒否されたら LineTooLong" },
  "副作用": { "pending_": "未完の行を更新する", "lines_": "完成行を追加する", "status_": "上限超過で LineTooLong にする" },
  "エラー": { "LineTooLong": "1行の内容が上限を超えた" }
}
*/
JsonlFramingStatus JsonlLineFramer::append(std::string_view bytes) {
    // 拒否された後は入力を読まない
    if (status_ != JsonlFramingStatus::Ok) {
        return status_;
    }

    std::size_t start = 0;
    while (start < bytes.size()) {
        // 次の LF の位置。無ければ末尾まで
        const std::size_t lf = bytes.find('\n', start);
        const bool has_lf = lf != std::string_view::npos;
        const std::size_t end = has_lf ? lf : bytes.size();
        const std::size_t segment_size = end - start;

        // CR は内容に含めないため、合計が上限 + 1 を超えれば必ず上限を超える。メモリを抑えるため連結前に判定する
        if (pending_.size() + segment_size > max_line_bytes_ + 1) {
            return reject();
        }
        pending_.append(bytes.substr(start, segment_size));

        if (!has_lf) {
            // 改行で終わっていない末尾は次の追加まで保持する
            break;
        }

        // 末尾の CR を1つ除いた内容の長さで、上限を確かめる
        std::size_t content_size = pending_.size();
        if (content_size > 0 && pending_.back() == '\r') {
            --content_size;
        }
        if (content_size > max_line_bytes_) {
            return reject();
        }
        pending_.resize(content_size);
        lines_.push_back(std::move(pending_));
        pending_.clear();

        start = lf + 1;
    }
    return status_;
}

/*
{
  "責務": { "JsonlLineFramer::pop_line": "確定済みの行を到着順に1つ取り出す" },
  "処理": ["完成行が無ければ nullopt を返す", "先頭の行を取り出して列から除く"],
  "戻り値": { "line": "改行と末尾の CR を除いた1行。取り出せなければ nullopt" },
  "副作用": { "lines_": "先頭の行を除く" }
}
*/
std::optional<std::string> JsonlLineFramer::pop_line() {
    // 完成行が無いときは何も返さない
    if (lines_.empty()) {
        return std::nullopt;
    }
    std::string line = std::move(lines_.front());
    lines_.pop_front();
    return line;
}

/*
{
  "責務": { "JsonlLineFramer::status": "現在の分割状態を返す" },
  "処理": ["status_ をそのまま返す"],
  "戻り値": { "status": "Ok または LineTooLong" }
}
*/
JsonlFramingStatus JsonlLineFramer::status() const noexcept {
    return status_;
}

/*
{
  "責務": { "JsonlLineFramer::max_line_bytes": "設定された1行の上限バイト数を返す" },
  "処理": ["max_line_bytes_ をそのまま返す"],
  "戻り値": { "max_line_bytes": "改行と CR を除く1行の上限バイト数" }
}
*/
std::size_t JsonlLineFramer::max_line_bytes() const noexcept {
    return max_line_bytes_;
}

/*
{
  "責務": { "JsonlLineFramer::reject": "上限超過を記録し、未完の行を破棄する" },
  "処理": ["未完の行を解放する", "状態を LineTooLong にする"],
  "戻り値": { "status": "常に LineTooLong" },
  "副作用": { "pending_": "解放して空にする", "status_": "LineTooLong にする" }
}
*/
JsonlFramingStatus JsonlLineFramer::reject() {
    // 上限を超えた行は保持せず、メモリを解放する
    std::string().swap(pending_);
    status_ = JsonlFramingStatus::LineTooLong;
    return status_;
}

} // namespace kadoka::tetris::runtime
