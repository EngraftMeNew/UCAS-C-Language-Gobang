#include "board.h"
#include <string.h>
#include "lines.h"
#include "patterns.h"

#define NEAR_RADIUS 2

static int color_index(Cell color)
{
    return (color == CELL_BLACK) ? 0 : 1;
}

static int count_same(const Board *board, int row, int col, int dr, int dc, Cell color)
{
    int count = 0;
    int r = row + dr;
    int c = col + dc;

    while (board_in_bounds(r, c) && board->cells[r][c] == color)
    {
        count++;
        r += dr;
        c += dc;
    }

    return count;
}

int board_count_through(const Board *board, int row, int col,
                        int dr, int dc, Cell color)
{
    return 1 + count_same(board, row, col, dr, dc, color) +
           count_same(board, row, col, -dr, -dc, color);
}

void board_init(Board *board)
{
    lines_init();
    memset(board, 0, sizeof *board);
    patterns_init(board);
}

int board_in_bounds(int row, int col)
{
    return row >= 0 && row < GOBANG_SIZE && col >= 0 && col < GOBANG_SIZE;
}

Cell board_get(const Board *board, int row, int col)
{
    return board->cells[row][col];
}

void search_set(Board *board, int row, int col, Cell cell)
{
    Cell old = board->cells[row][col];

    if (old == cell)
    {
        return;
    }

    int delta = (cell != CELL_EMPTY) - (old != CELL_EMPTY);

    for (int dr = -NEAR_RADIUS; dr <= NEAR_RADIUS; dr++)
    {
        for (int dc = -NEAR_RADIUS; dc <= NEAR_RADIUS; dc++)
        {
            if (dr == 0 && dc == 0)
            {
                continue;
            }

            int r = row + dr;
            int c = col + dc;
            if (board_in_bounds(r, c))
            {
                board->near[r][c] = (unsigned char)(board->near[r][c] + delta);
            }
        }
    }

    board->cells[row][col] = cell;

    if (old != CELL_EMPTY)
    {
        int old_color = (old == CELL_BLACK) ? 0 : 1;
        int index = row * GOBANG_SIZE + col;
        board->stones[old_color][index / 64] &= ~(1ULL << (index % 64));
    }
    if (cell != CELL_EMPTY)
    {
        int new_color = (cell == CELL_BLACK) ? 0 : 1;
        int index = row * GOBANG_SIZE + col;
        board->stones[new_color][index / 64] |= 1ULL << (index % 64);
    }

    patterns_update(board, row * GOBANG_SIZE + col, old, cell);
}

void board_set(Board *board, int row, int col, Cell cell)
{
    if (board->cells[row][col] == cell)
        return;
    search_set(board, row, col, cell);
#ifndef GOBANG_DISABLE_LINE_CACHE
    lines_update(board, row * GOBANG_SIZE + col);
#endif
}

int board_is_empty(const Board *board, int row, int col)
{
    return board->cells[row][col] == CELL_EMPTY;
}

int board_has_neighbor(const Board *board, int row, int col)
{
    return board->near[row][col] > 0;
}

const uint64_t *board_win_mask(const Board *board, Cell color)
{
    return board->win_mask[color_index(color)];
}

int board_win_count(const Board *board, Cell color)
{
    return (int)board->win_count[color_index(color)];
}

int64_t board_line_score(const Board *board, Cell color)
{
    return board->line_score[color_index(color)];
}

int board_line_open_fours(const Board *board, Cell color)
{
    return board->line_open_fours[color_index(color)];
}

int board_line_open_threes(const Board *board, Cell color)
{
    return board->line_open_threes[color_index(color)];
}

int board_count_color(const Board *board, Cell color)
{
    int index = color_index(color);
    int count = 0;
    for (int word = 0; word < 4; word++)
    {
        count += __builtin_popcountll(board->stones[index][word]);
    }
    return count;
}

int board_has_color_stone(const Board *board, Cell color)
{
    return board_count_color(board, color) > 0;
}

int board_is_full(const Board *board)
{
    for (int row = 0; row < GOBANG_SIZE; row++)
    {
        for (int col = 0; col < GOBANG_SIZE; col++)
        {
            if (board->cells[row][col] == CELL_EMPTY)
            {
                return 0;
            }
        }
    }

    return 1;
}
