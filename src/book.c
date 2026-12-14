#include "book.h"

#include "board.h"
#include "rules.h"

/* 1 基行列，黑白交替。相同前缀优先使用第一条，旋转和镜像由查找处理。 */
#define BOOK_PLIES 15
static const int BOOK_LINES[][2 * BOOK_PLIES] = {
    /* H8 G7 I8 J8 H9 I7 J7 G10 K8 L9 G8
     * 第 11 手后与下一条的旋转局面相同，共用后四手。 */
    {8, 8, 7, 7, 8, 9, 8, 10, 9, 8, 7, 9, 7, 10, 10, 7, 8, 11, 9, 12, 8, 7},
    /* H8 G7 I8 G9 H7 H6 G6 J9 H5 I4 H9 I5 F8 G8 G10 */
    {8, 8, 7, 7, 8, 9, 9, 7, 7, 8, 6, 8, 6, 7, 9, 10,
     5, 8, 4, 9, 9, 8, 5, 9, 8, 6, 8, 7, 10, 7},
    /* H8 G7 I8 H6 J7 K6 H9 G10 G9 */
    {8, 8, 7, 7, 8, 9, 6, 8, 7, 10, 6, 11, 9, 8, 10, 7, 9, 7},
    {8, 8, 7, 7, 7, 9, 9, 7, 6, 9, 9, 9, 6, 7},        /* H8 G7 I7 G9 I6 I9 G6 */
    {8, 8, 7, 7, 7, 9, 9, 7, 6, 8, 8, 10, 6, 7},       /* H8 G7 I7 G9 H6 J8 G6 */
    {8, 8, 7, 7, 7, 9, 9, 7, 6, 7, 6, 9, 6, 8, 8, 10}, /* H8 G7 I7 G9 G6 I6 H6 J8 */
    {8, 8, 7, 7, 7, 9, 9, 7, 6, 7, 6, 9, 5, 8, 6, 8},  /* H8 G7 I7 G9 G6 I6 H5 H6 */
    {8, 8, 7, 7, 7, 9, 9, 7, 6, 7, 6, 9, 9, 6, 8, 6},  /* H8 G7 I7 G9 G6 I6 F9 F8 */
    {8, 8, 7, 7, 7, 8, 8, 9, 9, 6, 8, 7, 10, 7},       /* H8 G7 H7 I8 F9 G8 G10 */
    {8, 8, 7, 8, 7, 7, 6, 6, 8, 9, 8, 7, 6, 9},        /* H8 H7 G7 F6 I8 G8 I6 */
    {8, 8, 7, 8, 7, 7, 6, 6, 8, 9, 7, 9, 8, 10},       /* H8 H7 G7 F6 I8 I7 J8 */
    {8, 8, 7, 8, 7, 7, 9, 9, 6, 7, 8, 7, 6, 9},        /* H8 H7 G7 I9 G6 G8 I6 */
    {8, 8, 7, 8, 7, 7, 8, 7, 6, 9, 6, 8, 5, 8},        /* H8 H7 G7 G8 I6 H6 H5 */
    {8, 8, 7, 8, 7, 7, 9, 8, 9, 9},                    /* H8 H7 G7 H9 I9 */
    {8, 8, 7, 8, 7, 7, 6, 7, 6, 6},                    /* H8 H7 G7 G6 F6 */
    {8, 8, 7, 8, 6, 7, 8, 7, 6, 9, 6, 8, 5, 8},        /* H8 H7 G6 G8 I6 H6 H5 */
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
