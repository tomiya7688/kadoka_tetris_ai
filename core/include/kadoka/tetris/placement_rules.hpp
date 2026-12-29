#pragma once

#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris {

// {
//   責務: [ClearResult: 行消去後の占有セル集合と消去行数の組を保持する]
//   フィールド: [cells: 消去後に残ったセルの座標一覧 cleared_lines: 消去した可視行数]
//   処理: [clear_filled_visible_rowsの戻り値として、消去後の盤面状態を呼び出し元へ渡す]
// }
struct ClearResult {
    std::vector<Position> cells;
    int cleared_lines{};
};

// {
//   責務: [can_place_piece: ミノを指定位置に置けるかを、占有セル集合と盤面寸法から判定する純関数]
//   処理: [1: 盤面寸法と占有セルの範囲を検証する 2: 占有セルを盤面グリッドへ写す 3: ミノの各セルをoriginへ加えて壁・床・天井・既存セルとの衝突を調べる]
//   引数: [piece: 配置するミノのセル定義 origin: 相対座標の基準となる盤面座標 occupied: 占有セルの座標一覧 width: 盤面の列数（1以上） height: 隠し行を含む盤面の総行数（1以上）]
//   戻り値: [すべてのセルが盤面内かつ非占有ならtrue、盤面外または衝突があればfalse]
//   エラー: [std::invalid_argument: widthまたはheightが1未満、またはoccupiedのセルが盤面外]
//   補足: [y原点は盤面の上端で、Board::height と同じく隠し行を含む。ミノのセルが盤面外（天井より上を含む）に出る場合は衝突として扱う。入力は変更しない]
// }
[[nodiscard]] bool can_place_piece(const Tetromino& piece, Position origin, const std::vector<Position>& occupied,
                                   int width, int height);

// {
//   責務: [clear_filled_visible_rows: 埋まった可視行を消去し、残るセルを下へ詰める純関数]
//   処理: [1: 盤面寸法・隠し行数・占有セルの範囲を検証する 2: 占有セルを盤面グリッドへ写す 3: 隠し行より下の行のうち全列が埋まった行を集める 4: 消去行より上のセルを消去行数分だけ下へずらす]
//   引数: [occupied: 占有セルの座標一覧 width: 盤面の列数（1以上） height: 隠し行を含む盤面の総行数（1以上） hidden_rows: 上端から可視扱いしない隠し行数（0以上height以下）]
//   戻り値: [消去後のセル一覧と消去した可視行数を含むClearResult。埋まった可視行がなければ入力と同じセルと0]
//   エラー: [std::invalid_argument: widthまたはheightが1未満、hidden_rowsが範囲外、またはoccupiedのセルが盤面外]
//   補足: [隠し行は消去対象にしない。occupiedは変更せず、結果は新しい値として返す。重複したセルは1セルとして扱う]
// }
[[nodiscard]] ClearResult clear_filled_visible_rows(const std::vector<Position>& occupied, int width, int height,
                                                    int hidden_rows);

} // namespace kadoka::tetris
