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

/* 只在空点试走，每层保存一份并按相反顺序撤销。每个方向至多影响相邻 8 点。
 * 搜索不维护 near 和线路统计，候选范围用 nearby_empty 实时计算。 */
enum { MAX_AFFECTED = 4 * 8 };
typedef struct
{
    uint64_t win_mask[2][4], four_mask[2][4], fork_mask[2][4];
    unsigned short win_count[2];
    int potential[2];
    uint32_t shapes[MAX_AFFECTED];
    uint16_t windows[MAX_AFFECTED];
} SearchUndo;

void search_play(Board *board, Move move, Cell side, SearchUndo *undo);
void search_undo(Board *board, Move move, const SearchUndo *undo);
void nearby_empty(const Board *board, uint64_t mask[4]);
int pattern_priority(unsigned shape);
unsigned point_tiebreaker(int index);
unsigned line_completions(uint16_t window, Cell color);
void patterns_init(Board *board);
void patterns_update(Board *board, int index, Cell old, Cell cell);
/* 任意改子时重算受影响的窗口，near 和线路统计由 board_set 另行维护。 */
void search_set(Board *board, int row, int col, Cell cell);

#endif
