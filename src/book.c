#include "book.h"

#include "board.h"
#include "rules.h"

/* 1 基行列，黑白交替。相同前缀优先使用第一条，旋转和镜像由查找处理。 */
#define BOOK_PLIES 5
static const int BOOK_LINES[][2 * BOOK_PLIES] = {
    {8, 8, 7, 8, 7, 7, 6, 6, 8, 9},  /* H8 H7 G7 F6 I8 */
    {8, 8, 7, 8, 7, 7, 9, 9, 6, 7},  /* H8 H7 G7 I9 G6 */
    {8, 8, 7, 8, 6, 7, 7, 7},
    {8, 8, 7, 7, 7, 9, 9, 7},
    {8, 8, 7, 7, 7, 8, 8, 9},
    {8, 8, 7, 7, 8, 9, 8, 10},
};

static Move book_point(const int *entry, int symmetry)
{
    int r = entry[0]-1, c = entry[1]-1;
    if (symmetry >= 4) c = GOBANG_SIZE-1-c;
    for (int i = 0; i < symmetry%4; i++)
    {
        int old = r;
        r = c;
        c = GOBANG_SIZE-1-old;
    }
    return (Move){r,c};
}

int book_lookup(const Board *board, Cell color, RuleSet rules, Move *move)
{
    int stones = GOBANG_CELLS - board->empty_count;
    if (stones >= BOOK_PLIES || color != (stones % 2 ? CELL_WHITE : CELL_BLACK))
        return 0;

    int line_count = (int)(sizeof BOOK_LINES / sizeof BOOK_LINES[0]);
    for (int symmetry = 0; symmetry < 8; symmetry++)
    {
        for (int i = 0; i < line_count; i++)
        {
            const int *line = BOOK_LINES[i];
            if (!line[2 * stones])
                continue;
            int ply = 0;
            for (; ply < stones; ply++)
            {
                Move p = book_point(line + ply*2, symmetry);
                if (board_get(board, p.row, p.col) != (ply % 2 ? CELL_WHITE : CELL_BLACK))
                    break;
            }
            if (ply != stones) continue;
            Move p = book_point(line + ply*2, symmetry);
            if (!board_is_empty(board,p.row,p.col)) continue;
            if (color == CELL_BLACK && rules_forbidden_type_rule(board,p.row,p.col,rules))
                continue;
            *move = p;
            return 1;
        }
    }
    return 0;
}
