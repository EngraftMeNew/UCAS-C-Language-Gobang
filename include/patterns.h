#ifndef GOBANG_PATTERNS_H
#define GOBANG_PATTERNS_H

#include "types.h"

/* 每色 16 位，四个方向可直接相加。由低到高分别为弱棋形分、
 * 活三数、成四后的胜点数和五连方向数。边界按阻挡处理。 */
enum { SHAPE_THREE = 16, SHAPE_FOUR = 256, SHAPE_FIVE = 8192 };

static inline unsigned shape_at(const Board *board, int index, Cell color)
{
    return (uint16_t)(board->shapes[index] >> (color == CELL_BLACK ? 0 : 16));
}

void nearby_empty(const Board *board, uint64_t mask[4]);
int pattern_priority(unsigned shape);
unsigned line_completions(uint16_t window, Cell color);
void patterns_init(Board *board);
void patterns_update(Board *board, int index, Cell old, Cell cell);
/* 试走跳过 near 计数与线路统计，搜索用 nearby_empty 取候选，必须原路撤子。 */
void search_set(Board *board, int row, int col, Cell cell);

#endif
