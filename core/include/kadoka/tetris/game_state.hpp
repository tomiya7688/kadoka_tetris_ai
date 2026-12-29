#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/lock_event.hpp"
#include "kadoka/tetris/seven_bag.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace kadoka::tetris {

/*
{
  "責務": { "GameState": "1人分の対局状態（盤面・操作中ミノ・ネクスト・ホールド・消去記録）を保持し、操作と固定の規則を適用する" },
  "フィールド": {
    "board_": "固定済みセルを保持する盤面",
    "bag_": "次のミノ種を決める7-bag乱数列",
    "next_count_": "ネクストとして保持する個数",
    "next_queue_": "先頭から順に出現させるネクストのミノ種",
    "active_": "操作中のミノ",
    "hold_": "ホールド中のミノ種（空なら未使用）",
    "hold_used_": "現在のミノでホールドを使用済みか",
    "game_over_": "ゲームオーバー状態か",
    "lines_": "累計の消去ライン数",
    "combo_": "現在の連続消去数",
    "back_to_back_active_": "直前の難しい消去が続いているか",
    "pieces_locked_": "固定したミノの累計数",
    "last_lock_event_": "直近の固定イベント（未固定なら空）",
    "last_rotation_successful_": "直前の操作が回転に成功したか（T-Spin判定用）"
  },
  "処理": ["seedからネクストキューを埋め、最初のミノを出現させる", "移動・回転・ハードドロップ・ホールド・おじゃま追加の操作を受け付ける", "固定時に行消去・コンボ・B2B・パーフェクトクリアを更新する", "出現できないミノがあればゲームオーバーにする"],
  "補足": ["状態の変更はこのクラス内に閉じ、読み取りは const アクセサで行う"]
}
*/
class GameState {
  public:
    /*
    {
      "責務": { "GameState": "指定した盤面寸法と seed で対局状態を初期化する" },
      "処理": ["盤面を指定寸法で作る", "7-bag を seed で初期化する", "ネクストキューを next_count 個まで埋める", "最初のミノを出現させる"],
      "引数": {
        "seed": "7-bag の乱数 seed",
        "width": "盤面の列数",
        "visible_height": "表示領域の行数",
        "hidden_rows": "表示領域より上の隠し行数",
        "next_count": "ネクストとして保持する個数"
      },
      "戻り値": {},
      "エラー": { "std::invalid_argument": "盤面寸法が不正な場合、Board のコンストラクタの例外をそのまま伝播する" },
      "補足": ["既定値は列数10・表示20行・隠し2行・ネクスト5個の標準盤面"]
    }
    */
    explicit GameState(std::uint64_t seed = 0, int width = 10, int visible_height = 20, int hidden_rows = 2,
                       std::size_t next_count = 5);

    /*
    {
      "責務": { "board": "固定済みの盤面を読み取り専用で返す" },
      "処理": ["board_ への const 参照を返す"],
      "引数": {},
      "戻り値": { "board": "現在の盤面の const 参照" }
    }
    */
    [[nodiscard]] const Board& board() const noexcept {
        return board_;
    }
    /*
    {
      "責務": { "active": "操作中のミノを読み取り専用で返す" },
      "処理": ["active_ への const 参照を返す"],
      "引数": {},
      "戻り値": { "active": "操作中ミノの const 参照" }
    }
    */
    [[nodiscard]] const ActivePiece& active() const noexcept {
        return active_;
    }
    /*
    {
      "責務": { "hold": "ホールド中のミノ種を返す" },
      "処理": ["hold_ の値をそのまま返す"],
      "引数": {},
      "戻り値": { "hold": "ホールド中のミノ種（未使用なら空）" }
    }
    */
    [[nodiscard]] std::optional<PieceType> hold() const noexcept {
        return hold_;
    }
    /*
    {
      "責務": { "hold_used": "現在のミノでホールドを使用済みか返す" },
      "処理": ["hold_used_ の値をそのまま返す"],
      "引数": {},
      "戻り値": { "hold_used": "使用済みなら true" }
    }
    */
    [[nodiscard]] bool hold_used() const noexcept {
        return hold_used_;
    }
    /*
    {
      "責務": { "game_over": "ゲームオーバー状態か返す" },
      "処理": ["game_over_ の値をそのまま返す"],
      "引数": {},
      "戻り値": { "game_over": "ゲームオーバーなら true" }
    }
    */
    [[nodiscard]] bool game_over() const noexcept {
        return game_over_;
    }
    /*
    {
      "責務": { "lines": "累計の消去ライン数を返す" },
      "処理": ["lines_ の値をそのまま返す"],
      "引数": {},
      "戻り値": { "lines": "これまでに消去した行数" }
    }
    */
    [[nodiscard]] int lines() const noexcept {
        return lines_;
    }
    /*
    {
      "責務": { "combo": "現在の連続消去数を返す" },
      "処理": ["combo_ の値をそのまま返す"],
      "引数": {},
      "戻り値": { "combo": "連続して消去している回数（消去が無ければ0）" }
    }
    */
    [[nodiscard]] int combo() const noexcept {
        return combo_;
    }
    /*
    {
      "責務": { "back_to_back_active": "B2B 状態が続いているか返す" },
      "処理": ["back_to_back_active_ の値をそのまま返す"],
      "引数": {},
      "戻り値": { "back_to_back_active": "直前の難しい消去が続いていれば true" }
    }
    */
    [[nodiscard]] bool back_to_back_active() const noexcept {
        return back_to_back_active_;
    }
    /*
    {
      "責務": { "pieces_locked": "固定したミノの累計数を返す" },
      "処理": ["pieces_locked_ の値をそのまま返す"],
      "引数": {},
      "戻り値": { "pieces_locked": "これまでに固定したミノ数" }
    }
    */
    [[nodiscard]] std::uint64_t pieces_locked() const noexcept {
        return pieces_locked_;
    }
    /*
    {
      "責務": { "last_lock_event": "直近の固定イベントを読み取り専用で返す" },
      "処理": ["last_lock_event_ への const 参照を返す"],
      "引数": {},
      "戻り値": { "last_lock_event": "直近の固定結果（まだ固定していなければ空）" }
    }
    */
    [[nodiscard]] const std::optional<LockEvent>& last_lock_event() const noexcept {
        return last_lock_event_;
    }
    /*
    {
      "責務": { "next_pieces": "ネクストのミノ種一覧を読み取り専用で返す" },
      "処理": ["next_queue_ への const 参照を返す"],
      "引数": {},
      "戻り値": { "next_pieces": "先頭から出現順に並んだミノ種の一覧" }
    }
    */
    [[nodiscard]] const std::vector<PieceType>& next_pieces() const noexcept {
        return next_queue_;
    }

    /*
    {
      "責務": { "move": "操作中のミノを指定方向へ平行移動する" },
      "処理": ["移動後の候補位置を作る", "候補が盤面に置けるか判定する", "置ける時だけ active_ を更新する", "横移動に成功したら回転成功フラグを下げる"],
      "引数": {
        "dx": "横方向の移動量（負で左、正で右）",
        "dy": "縦方向の移動量（既定は0、正で下）"
      },
      "戻り値": { "success": "移動できたら true、置けなければ false" },
      "副作用": {
        "active_": "移動に成功した時だけ位置を更新する",
        "last_rotation_successful_": "dx が0以外の移動に成功した時 false にする"
      }
    }
    */
    bool move(int dx, int dy = 0);
    /*
    {
      "責務": { "rotate": "操作中のミノを回転させ、壁や床からの蹴りを試す" },
      "処理": ["回転後の候補を作る", "その位置に置けるか判定する", "置ければ確定して回転成功フラグを立てる", "置けなければ左右へ1・2セルずらした位置を順に試す"],
      "引数": { "direction": "回転数の増減量（既定は1）" },
      "戻り値": { "success": "いずれかの位置で回転できたら true" },
      "副作用": {
        "active_": "回転に成功した時だけ回転状態と位置を更新する",
        "last_rotation_successful_": "回転に成功した時 true にする"
      },
      "補足": ["蹴りの候補は dx = -1, 1, -2, 2 の順に試す"]
    }
    */
    bool rotate(int direction = 1);
    /*
    {
      "責務": { "hard_drop": "操作中のミノを落下させて固定する" },
      "処理": ["move(0, 1) が失敗するまで1行ずつ落下させ、落下した行数を数える", "lock() で固定する"],
      "引数": {},
      "戻り値": { "distance": "落下した行数" },
      "副作用": { "盤面・消去記録・ネクスト": "lock() による状態変更をすべて含む" }
    }
    */
    [[nodiscard]] int hard_drop();
    /*
    {
      "責務": { "lock": "操作中のミノを盤面へ固定し、行消去と次のミノへの交代を行う" },
      "処理": [
        "操作中のミノを盤面へ固定する前に T-Spin 判定を行う",
        "満たされた行を消去し lines_ へ加算する",
        "pieces_locked_ を増やす",
        "消去があれば combo_ を増やし、無ければ0にする",
        "4ライン消去または T-Spin 付き消去を難しい消去として B2B を更新する",
        "パーフェクトクリアを判定する",
        "固定結果を last_lock_event_ へ保存し、ホールド使用フラグを戻す",
        "次のミノを出現させる"
      ],
      "引数": {},
      "戻り値": { "event": "今回の固定結果（消去数・T-Spin・コンボ・B2B・パーフェクトクリア）" },
      "副作用": {
        "board_": "ミノを固定し、満たされた行を消す",
        "lines_": "消去行数を加算する",
        "combo_": "連続消去数を更新する",
        "back_to_back_active_": "難しい消去の判定に応じて更新する",
        "last_lock_event_": "固定結果で置き換える",
        "hold_used_": "false に戻す",
        "active_": "次のミノに置き換える",
        "game_over_": "次のミノを置けない時 true にする"
      },
      "補足": ["hard_drop() からも呼ばれる"]
    }
    */
    [[nodiscard]] LockEvent lock();
    /*
    {
      "責務": { "add_garbage": "相手から受けたおじゃま行を盤面下端へ追加する" },
      "処理": ["board_ へ穴付きのおじゃま行を追加し、上端からのあふれを受け取る", "回転成功フラグを下げる", "あふれた時、または現在のミノを置けない時はゲームオーバーにする"],
      "引数": { "hole_columns": "おじゃま行に空けておく穴の列番号一覧" },
      "戻り値": { "overflow": "盤面の上端からあふれた時 true" },
      "副作用": {
        "board_": "おじゃま行を追加する",
        "last_rotation_successful_": "false にする",
        "game_over_": "あふれた時、または現在のミノを置けない時 true にする"
      }
    }
    */
    [[nodiscard]] bool add_garbage(const std::vector<int>& hole_columns);
    /*
    {
      "責務": { "hold_piece": "操作中のミノをホールドへ退避し、ホールド済みのミノ、または次のミノと交換する" },
      "処理": [
        "ホールドを使用済みなら何もせず false を返す",
        "操作中のミノ種をホールドへ入れ、使用済みにする",
        "以前のホールドが無ければ次のミノを出現させる",
        "以前のホールドがあれば、そのミノ種を盤面上端中央へ出現させる",
        "出現位置に置けなければゲームオーバーにする"
      ],
      "引数": {},
      "戻り値": { "held": "ホールドを実行したら true" },
      "副作用": {
        "hold_": "操作中のミノ種で置き換える",
        "hold_used_": "true にする",
        "last_rotation_successful_": "false にする",
        "active_": "交換または出現させたミノで置き換える",
        "next_queue_": "次のミノを出現させた時に変わる",
        "bag_": "次のミノを出現させた時に変わる",
        "game_over_": "出現位置に置けない時 true にする"
      }
    }
    */
    bool hold_piece();

  private:
    /*
    {
      "責務": { "spawn": "次のミノを盤面上端中央に出現させる" },
      "処理": [
        "ネクストキューが空でなければ先頭を取り出し、bag_ から1つ補充する",
        "ネクストキューが空なら bag_ から直接取り出す",
        "盤面上端中央（x は (width - 4) / 2、y は0、回転は0）へ配置する",
        "回転成功フラグを下げる",
        "配置位置に置けなければゲームオーバーにする"
      ],
      "引数": {},
      "戻り値": {},
      "副作用": {
        "active_": "出現させたミノで置き換える",
        "next_queue_": "先頭を取り出して補充することがある",
        "bag_": "補充時に次のミノ種を取り出す",
        "last_rotation_successful_": "false にする",
        "game_over_": "出現位置に置けない時 true にする"
      }
    }
    */
    void spawn();
    /*
    {
      "責務": { "can_place": "指定したミノの位置が盤面内の空きセルに収まるか判定する" },
      "処理": ["ミノを Tetromino へ変換する", "盤面の can_place へ座標を渡して判定する"],
      "引数": { "piece": "判定対象のミノ（種類・位置・回転）" },
      "戻り値": { "placeable": "置けるなら true" },
      "補足": ["盤面と active_ は変更しない"]
    }
    */
    [[nodiscard]] bool can_place(const ActivePiece& piece) const noexcept;
    /*
    {
      "責務": { "is_t_spin": "指定したミノを固定した時に T-Spin の条件を満たすか判定する" },
      "処理": ["ミノ種・回転・位置・盤面寸法を is_t_spin_placement へ渡す", "占有判定を盤面の occupied へつなぐ", "直前の回転成功フラグを渡す"],
      "引数": { "piece": "判定対象のミノ" },
      "戻り値": { "t_spin": "T-Spin として扱うなら true" },
      "補足": ["判定の詳細は is_t_spin_placement の規則に従う"]
    }
    */
    [[nodiscard]] bool is_t_spin(const ActivePiece& piece) const;
    /*
    {
      "責務": { "as_tetromino": "操作中のミノを盤面用の Tetromino へ変換する" },
      "処理": ["ミノ種と現在の4セル相対座標を Tetromino へ詰める"],
      "引数": { "piece": "変換元の操作中ミノ" },
      "戻り値": { "tetromino": "種類と4セル相対座標を持つ Tetromino" },
      "補足": ["盤面上の位置は含まない。配置位置は呼び出し側で別に渡す"]
    }
    */
    [[nodiscard]] static Tetromino as_tetromino(const ActivePiece& piece);

    Board board_;
    SevenBag bag_;
    std::size_t next_count_{};
    std::vector<PieceType> next_queue_;
    ActivePiece active_{};
    std::optional<PieceType> hold_;
    bool hold_used_{};
    bool game_over_{};
    int lines_{};
    int combo_{};
    bool back_to_back_active_{};
    std::uint64_t pieces_locked_{};
    std::optional<LockEvent> last_lock_event_;
    bool last_rotation_successful_{};
};

} // namespace kadoka::tetris
