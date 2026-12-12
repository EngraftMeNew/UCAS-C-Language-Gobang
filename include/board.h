#ifndef GOBANG_BOARD_H
#define GOBANG_BOARD_H

#include "types.h"

static const int DIRECTIONS[4][2] = {
    {0, 1},
    {1, 0},
    {1, 1},
    {1, -1}
};

void board_init(Board *board);
int board_in_bounds(int row, int col);
Cell board_get(const Board *board, int row, int col);
void board_set(Board *board, int row, int col, Cell cell);
int board_count_through(const Board *board, int row, int col, int dr, int dc, Cell color);
int board_is_empty(const Board *board, int row, int col);
int board_has_neighbor(const Board *board, int row, int col);
const uint64_t *board_win_mask(const Board *board, Cell color);
int board_win_count(const Board *board, Cell color);
int board_count_color(const Board *board, Cell color);
int board_has_color_stone(const Board *board, Cell color);
int64_t board_line_score(const Board *board, Cell color);
int board_line_open_fours(const Board *board, Cell color);
int board_line_open_threes(const Board *board, Cell color);
int board_is_full(const Board *board);

#endif /* GOBANG_BOARD_H */
