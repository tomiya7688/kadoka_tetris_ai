#ifndef KADOKA_TETRIS_RUNTIME_C_API_H
#define KADOKA_TETRIS_RUNTIME_C_API_H

#include <stdint.h>

#if defined(_WIN32)
#define KT_CALL __cdecl
#if defined(KADOKA_TETRIS_C_API_BUILD)
#define KT_API __declspec(dllexport)
#else
#define KT_API __declspec(dllimport)
#endif
#else
#define KT_CALL
#define KT_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kt_runtime kt_runtime;

enum kt_status { KT_OK = 0, KT_INVALID_ARGUMENT = 1, KT_OUT_OF_RANGE = 2, KT_OUT_OF_MEMORY = 3, KT_INTERNAL_ERROR = 4 };

enum kt_action {
    KT_MOVE_LEFT = 0,
    KT_MOVE_RIGHT = 1,
    KT_ROTATE_CLOCKWISE = 2,
    KT_ROTATE_COUNTERCLOCKWISE = 3,
    KT_SOFT_DROP = 4,
    KT_HARD_DROP = 5,
    KT_HOLD = 6
};

/* ABI v1 uses the default 10x20 visible board and five visible NEXT pieces.
   Piece codes: I=0, O=1, T=2, S=3, Z=4, J=5, L=6; absent=-1.
   Board masks are row-major boolean bytes; hidden rows are never exported. */
typedef struct kt_observation {
    uint64_t tick;
    uint64_t pieces_locked;
    int32_t active_kind;
    int32_t active_x;
    int32_t active_y;
    int32_t active_rotation;
    int32_t hold_kind;
    int32_t lines;
    int32_t combo;
    int32_t next_pieces[5];
    uint32_t hold_used;
    uint32_t game_over;
    uint32_t back_to_back_active;
    uint8_t locked_cells[200];
    uint8_t active_cells[200];
} kt_observation;

typedef struct kt_proposal {
    uint32_t player;
    uint64_t first_sequence;
    uint32_t action_offset;
    uint32_t action_count;
} kt_proposal;

KT_API uint32_t KT_CALL kt_abi_version(void);
KT_API uint32_t KT_CALL kt_observation_size(void);
/* On failure *output is NULL. Seeds count is 1..64. */
KT_API int32_t KT_CALL kt_create(const uint64_t* seeds, uint32_t count, kt_runtime** output);
/* NULL is allowed. A successful create must be paired with exactly one destroy. */
KT_API void KT_CALL kt_destroy(kt_runtime* runtime);
/* Output is changed only on success. size must match kt_observation_size(). */
KT_API int32_t KT_CALL kt_observe(const kt_runtime* runtime, uint32_t player, kt_observation* output, uint32_t size);
/* Count must match the runtime's player count (1..64); output changes only on success. */
KT_API int32_t KT_CALL kt_observe_many(const kt_runtime* runtime, kt_observation* outputs, uint32_t count);
/* Proposal length is 0..4096. Empty proposal permits NULL actions. */
KT_API int32_t KT_CALL kt_submit(kt_runtime* runtime, uint32_t player, uint64_t tick, uint64_t first_sequence,
                                 const uint8_t* actions, uint32_t count);
/* Up to 64 proposal descriptors and 4096 flattened actions; all validate atomically. */
KT_API int32_t KT_CALL kt_submit_many(kt_runtime* runtime, uint64_t tick, const kt_proposal* proposals,
                                      uint32_t proposal_count, const uint8_t* actions, uint32_t action_count);
/* Returns the processed tick and command count; output pointers are required. */
KT_API int32_t KT_CALL kt_advance(kt_runtime* runtime, uint64_t* tick, uint64_t* commands);

/*
{
  "責務": { "kt_submit_jsonl_line": "JSONL 1行の要求を既存の runtime へ投入し、応答 JSON を呼び出し側バッファへ書く" },
  "処理": [
    "runtime・line・next_sequence・response・response_length の NULL を検査し、NULL なら KT_INVALID_ARGUMENT を返す",
    "response_capacity が 26 未満なら、状態を変えずに response_length へ 26 を書いて KT_OUT_OF_RANGE を返す",
    "handle_jsonl_line で1行を処理する（成功時だけ runtime と next_sequence が変わる）",
    "応答+NUL が response_capacity に収まれば response へ書き、末尾に NUL を置き、response_length へ応答長（NUL を除く）を書く",
    "収まらなければ response は書かず、response_length へ必要長（NUL を含む）を書いて KT_OUT_OF_RANGE を返す"
  ],
  "引数": {
    "runtime": "kt_create で作成したハンドル。同じハンドルへの同時呼び出しはしない",
    "line": "改行を除いた1行の UTF-8 JSONL 要求。NULL 不可（空文字列は line_length 0 で表す）",
    "line_length": "line のバイト数",
    "next_sequence": "呼び出し側が所有する次の sequence 番号へのポインタ。成功時だけ1進む",
    "response": "応答 JSON を書く呼び出し側バッファ。成功時は NUL 終端される",
    "response_capacity": "response のバイト数（NUL を含む）",
    "response_length": "成功時に応答のバイト数（NUL を除く）を書く出力先。KT_OUT_OF_RANGE 時は必要長を書く"
  },
  "戻り値": {
    "KT_OK": "応答を書いた。不正な JSON や範囲外 player は KT_OK のまま {\"ok\":false,...} を返す",
    "KT_OUT_OF_RANGE": "応答バッファが不足。response_length に必要長が入り、ハンドルの状態は変わらない",
    "KT_INVALID_ARGUMENT": "NULL の引数がある。出力は書かない"
  },
  "エラー": { "例外": "内部の例外は guarded 経由で KT_OUT_OF_MEMORY または KT_INTERNAL_ERROR になる" },
  "副作用": {
    "runtime": "成功時のみ、現在 tick の入力として1件の操作が投入される",
    "next_sequence": "成功時のみ1進む。ハンドルには sequence を保持しない"
  },
  "補足": [
    "sequence は呼び出し側が所有する。同じ runtime に対して、呼び出し側が番号の重複を防ぐ責任を持つ",
    "成功応答 {\"ok\":true,\"queued\":true} は25バイトなので、最小バッファを26バイト（NUL込み）に固定した。成功時に応答が収まらないことはない",
    "エラー応答は副作用を持たないので、バッファ不足で再試行しても二重投入にならない"
  ]
}
*/
KT_API int32_t KT_CALL kt_submit_jsonl_line(kt_runtime* runtime, const char* line, uint32_t line_length,
                                            uint64_t* next_sequence, char* response, uint32_t response_capacity,
                                            uint32_t* response_length);

#ifdef __cplusplus
}
#endif
#endif
