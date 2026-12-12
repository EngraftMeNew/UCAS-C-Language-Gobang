#include "book.h"

#include "board.h"
#include "rules.h"

/*
 * 极简 renju 开局库。坐标 1 基，按黑、白、黑、白……排列。
 * 只覆盖前几手，用于降低开局固定思考时间；纯 AI 强度实验可关闭。
 */
static const int BOOK_LINES[][12] = {
    {8, 8},
    {8, 8, 7, 8},
    {8, 8, 7, 8, 8, 7},
    {8, 8, 7, 8, 8, 7, 7, 7},
    {8, 8, 8, 9},
    {8, 8, 8, 9, 7, 7},
    {8, 8, 8, 9, 7, 7, 9, 8},
    {8, 8, 8, 7},
    {8, 8, 8, 7, 9, 8},
    {8, 8, 8, 7, 9, 8, 7, 9},
    {8, 8, 7, 7},
    {8, 8, 7, 7, 7, 8},
    {8, 8, 7, 7, 7, 8, 8, 7},
    {8, 8, 9, 8},
    {8, 8, 9, 8, 8, 7},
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

static int line_length(const int *line)
{
    int length = 0;
    while (length < 12 && line[length] != 0)
    {
        length += 2;
    }
    return length / 2;
}

int book_lookup(const Board *board, Cell color, RuleSet rules, Move *move)
{
    int stones = board_count_color(board, CELL_BLACK) + board_count_color(board, CELL_WHITE);
    if (stones >= 4)
    {
        return 0;
    }

    int line_count = (int)(sizeof BOOK_LINES / sizeof BOOK_LINES[0]);
    for (int symmetry = 0; symmetry < 8; symmetry++)
    {
        for (int i = 0; i < line_count; i++)
        {
            const int *line = BOOK_LINES[i];
            if (line_length(line) <= stones ||
                color != (stones % 2 ? CELL_WHITE : CELL_BLACK)) continue;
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
