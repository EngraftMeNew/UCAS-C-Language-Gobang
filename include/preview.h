#ifndef GOBANG_PREVIEW_H
#define GOBANG_PREVIEW_H

#include "types.h"

/* CUDA 排序模块的内部接口。设备缓冲区由 preview_prepare 独占，
 * 同一批结果供本手的 CPU 搜索线程只读使用。 */
enum
{
    PREVIEW_PATTERNS = 1277, /* 两个额外编号分别表示己子和对方棋子 */
    PREVIEW_ROOTS = 64,
    PREVIEW_REPLIES = 12,
    PREVIEW_CONTINUATIONS = 8,
    PREVIEW_CAPACITY = PREVIEW_ROOTS * (1 + PREVIEW_REPLIES * (1 + PREVIEW_CONTINUATIONS))
};

typedef struct
{
    uint16_t cells[GOBANG_CELLS][4];
    int side, stones, potential;
} PreviewPosition;

#ifdef __cplusplus
extern "C" {
#endif
void preview_encode(const Board *board, Cell side, PreviewPosition *out);
int preview_start(void);
int preview_infer(const PreviewPosition *positions, int count, int policy[][GOBANG_CELLS]);
#ifdef __cplusplus
}
#endif
#endif
