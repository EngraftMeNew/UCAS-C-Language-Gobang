#ifndef GOBANG_POLICY_H
#define GOBANG_POLICY_H

#include "types.h"

enum { POLICY_CHANNELS = 16 };

typedef struct
{
    int16_t weight[POLICY_CHANNELS];
    int color;
} MovePolicy;

/* 与棋形表共同初始化。每个搜索节点只需准备一次排序权重。 */
void policy_init(void);
void policy_prepare(const Board *board, Cell side, MovePolicy *policy);
int policy_score(const Board *board, int index, const MovePolicy *policy);

#endif
