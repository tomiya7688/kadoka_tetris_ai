#pragma once

#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "JsonlFramingStatus": "行分割の状態（継続可能または1行の上限超過による拒否）を表す列挙型" },
  "処理": ["Ok は受信を続けられる状態を表す", "LineTooLong は1行の上限超過で拒否された状態を表す（終端状態）"],
  "補足": ["LineTooLong の後は受信を受け付けず、拒否の状態が保持される"]
}
*/
enum class JsonlFramingStatus {
    Ok,
    LineTooLong,
};

/*
{
  "責務": { "JsonlLineFramer": "TCP で受けたバイト列を、改行（LF）で区切られた完全な JSONL の行へ分割する" },
  "フィールド": {
    "max_line_bytes_": "1行の上限バイト数（改行と末尾の CR を除く）",
    "pending_": "まだ改行で終わっていない未完の行（末尾の CR を含みうる）",
    "lines_": "分割済みで未取り出しの完全な行の列（到着順）",
    "status_": "現在の分割状態。LineTooLong になったら戻らない"
  },
  "処理": [
    "append でバイト列を追加し、LF ごとに行を確定する",
    "確定時に末尾の CR を1つ取り除く",
    "上限を超える行を検出したら LineTooLong に移行し、未完の行を破棄する",
    "pop_line で確定済みの行を到着順に取り出す"
  ],
  "補足": [
    "ソケットは扱わない純粋なバイト列の処理であり、テストで直接使える",
    "空行は読み飛ばさず、空文字列の行として返す",
    "LineTooLong になる前に確定した行は、拒否後も pop_line で取り出せる",
    "既定の上限 4096 バイトは JSONL_TCP待ち受け.md の案の値"
  ]
}
*/
class JsonlLineFramer {
  public:
    /*
    {
      "責務": { "kDefaultMaxLineBytes": "1行の既定の上限バイト数（改行と CR を除く）" },
      "補足": ["JSONL_TCP待ち受け.md の 1 行の上限（案: 4096 バイト）に合わせる"]
    }
    */
    static constexpr std::size_t kDefaultMaxLineBytes = 4096;

    /*
    {
      "責務": { "JsonlLineFramer": "上限バイト数を指定して分割器を作る" },
      "処理": ["上限を保持する", "未完の行を空にし、状態を Ok にする"],
      "引数": { "max_line_bytes": "1行の上限バイト数（改行と末尾の CR を除く）" },
      "補足": ["上限 0 のときは、CR を除いて 1 バイトでも内容のある行を拒否する"]
    }
    */
    explicit JsonlLineFramer(std::size_t max_line_bytes = kDefaultMaxLineBytes);

    /*
    {
      "責務": { "append": "受信したバイト列を追加し、完全な行を確定する" },
      "処理": [
        "状態が LineTooLong なら何もせず、その状態を返す",
        "LF の位置で区切り、区切られた部分を未完の行へ連結する",
        "連結後の長さが上限 + 1 を超えたら、改行の有無にかかわらず拒否する",
        "LF で終わった行は末尾の CR を1つ取り除き、上限を超えていれば拒否する",
        "上限内の行は完成行の列へ移す",
        "LF で終わらない末尾は未完の行として保持する"
      ],
      "引数": { "bytes": "TCP から受けた任意の長さのバイト列（分割位置は問わない）" },
      "戻り値": { "status": "追加後の状態。拒否されたら LineTooLong" },
      "副作用": {
        "pending_": "未完の行を更新する",
        "lines_": "確定した行を追加する",
        "status_": "上限超過で LineTooLong に変える"
      },
      "エラー": { "LineTooLong": "1行の内容（改行と CR を除く）が上限を超えた" },
      "補足": ["拒否時は未完の行を破棄し、それ以降の入力を読まない"]
    }
    */
    JsonlFramingStatus append(std::string_view bytes);

    /*
    {
      "責務": { "pop_line": "確定済みの行を到着順に1つ取り出す" },
      "処理": [
        "完成行の列が空なら nullopt を返す",
        "先頭の行を取り出して列から除く"
      ],
      "戻り値": { "line": "改行と末尾の CR を除いた1行。取り出せる行が無ければ nullopt" },
      "副作用": { "lines_": "先頭の行を除く" },
      "補足": ["LineTooLong の後でも、拒否前に確定した行は取り出せる"]
    }
    */
    std::optional<std::string> pop_line();

    /*
    {
      "責務": { "status": "現在の分割状態を返す" },
      "処理": ["status_ をそのまま返す"],
      "戻り値": { "status": "Ok または LineTooLong" }
    }
    */
    JsonlFramingStatus status() const noexcept;

    /*
    {
      "責務": { "max_line_bytes": "設定された1行の上限バイト数を返す" },
      "処理": ["max_line_bytes_ をそのまま返す"],
      "戻り値": { "max_line_bytes": "改行と CR を除く1行の上限バイト数" }
    }
    */
    std::size_t max_line_bytes() const noexcept;

  private:
    /*
    {
      "責務": { "reject": "上限超過を記録し、未完の行を破棄する" },
      "処理": ["未完の行を解放する", "状態を LineTooLong にする"],
      "戻り値": { "status": "常に LineTooLong" },
      "副作用": { "pending_": "空にする", "status_": "LineTooLong にする" }
    }
    */
    JsonlFramingStatus reject();

    std::size_t max_line_bytes_;
    std::string pending_;
    std::deque<std::string> lines_;
    JsonlFramingStatus status_ = JsonlFramingStatus::Ok;
};

} // namespace kadoka::tetris::runtime
