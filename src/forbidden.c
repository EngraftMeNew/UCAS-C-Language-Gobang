#include "rules.h"
#include <string.h>

#include "board.h"
#include "patterns.h"

#define RULES_WALL (-1)
#define RULES_LINE_SIZE 11
#define RULES_LINE_CENTER 5

static void build_line(const Board *board, int row, int col, int dr, int dc, int line[11])
{
    for (int i = 0; i < RULES_LINE_SIZE; i++)
    {
        int r = row + (i - RULES_LINE_CENTER) * dr;
        int c = col + (i - RULES_LINE_CENTER) * dc;
        line[i] = board_in_bounds(r, c) ? (int)board_get(board, r, c) : RULES_WALL;
    }
}

/* A four is identified by its stones. Two windows for .XXXX. share
 * those stones, whereas the two broken fours in X.XXX.X do not. */
static int count_fours(const int line[RULES_LINE_SIZE])
{
    unsigned previous = 0;
    int count = 0;
    for (int start = 1; start <= RULES_LINE_CENTER; start++)
    {
        if (line[start - 1] == CELL_BLACK || line[start + 5] == CELL_BLACK)
            continue;
        unsigned stones = 0;
        int empty = 0;
        for (int i = start; i < start + 5; i++)
        {
            if (line[i] == CELL_BLACK)
                stones |= 1u << i;
            else if (line[i] == CELL_EMPTY)
                empty++;
            else
            {
                empty = -1;
                break;
            }
        }
        if (empty == 1 && stones != previous)
        {
            previous = stones;
            count++;
        }
    }
    return count;
}

typedef struct
{
    unsigned stones;
    unsigned extensions;
    int direction;
} Three;

/* Each four-cell segment must contain the anchor. Both end points
 * must finish exactly five on this line after extending the three. */
static int collect_threes(const int line[RULES_LINE_SIZE], int direction, Three *out)
{
    int count = 0;
    for (int start = 2; start <= RULES_LINE_CENTER; start++)
    {
        if (line[start - 1] != CELL_EMPTY || line[start + 4] != CELL_EMPTY ||
            line[start - 2] == CELL_BLACK || line[start + 5] == CELL_BLACK)
            continue;

        unsigned stones = 0;
        int extension = -1;
        for (int i = start; i < start + 4; i++)
        {
            if (line[i] == CELL_BLACK)
                stones |= 1u << i;
            else if (line[i] == CELL_EMPTY && extension == -1)
                extension = i;
            else
            {
                extension = -1;
                break;
            }
        }
        if (extension < 0)
            continue;
        if (count == 0 || out[count - 1].stones != stones)
            out[count++] = (Three){stones, 0, direction};
        out[count - 1].extensions |= 1u << extension;
    }
    return count;
}

/* Only cells are read on this private simulation board. Each recursive
 * step fills a previously empty square and restores it before returning. */
static ForbiddenType classify_placed(Board *board, int row, int col)
{
    int overline = 0;
    for (int d = 0; d < 4; d++)
    {
        int run = board_count_through(board, row, col, DIRECTIONS[d][0],
                                      DIRECTIONS[d][1], CELL_BLACK);
        if (run == 5)
            return FORBIDDEN_NONE;
        overline |= run > 5;
    }
    if (overline)
        return FORBIDDEN_OVERLINE;

    Three threes[16]; /* four anchored segments per direction */
    int candidates = 0;
    int fours = 0;
    for (int d = 0; d < 4; d++)
    {
        int line[RULES_LINE_SIZE];
        build_line(board, row, col, DIRECTIONS[d][0], DIRECTIONS[d][1], line);
        fours += count_fours(line);
        if (fours >= 2)
            return FORBIDDEN_DOUBLE_FOUR;
        candidates += collect_threes(line, d, threes + candidates);
    }

    int live = 0;
    for (int i = 0; live + candidates - i >= 2; i++)
    {
        const Three *three = &threes[i];
        for (unsigned bits = three->extensions; bits; bits &= bits - 1)
        {
            int step = __builtin_ctz(bits) - RULES_LINE_CENTER;
            int r = row + step * DIRECTIONS[three->direction][0];
            int c = col + step * DIRECTIONS[three->direction][1];
            board->cells[r][c] = CELL_BLACK;
            ForbiddenType result = classify_placed(board, r, c);
            board->cells[r][c] = CELL_EMPTY;
            if (result == FORBIDDEN_NONE)
            {
                if (++live == 2)
                    return FORBIDDEN_DOUBLE_THREE;
                break;
            }
        }
    }
    return FORBIDDEN_NONE;
}

ForbiddenType rules_forbidden_type_rule(const Board *board, int row, int col, RuleSet rules)
{
    if (rules != RULE_RENJU || !board_in_bounds(row, col) ||
        !board_is_empty(board, row, col))
        return FORBIDDEN_NONE;
    /* 窗口表忽略了长连和假活三限制，因此只会高估威胁数量。
     * 可疑点仍交给下面的完整递归判定。 */
    unsigned shape = shape_at(board, row * GOBANG_SIZE + col, CELL_BLACK);
    if (shape < 2 * SHAPE_FOUR && shape % SHAPE_FOUR < 2 * SHAPE_THREE)
        return FORBIDDEN_NONE;

    Board copy;
    memcpy(copy.cells, board->cells, sizeof copy.cells);
    copy.cells[row][col] = CELL_BLACK;
    return classify_placed(&copy, row, col);
}

ForbiddenType rules_forbidden_type(const Board *board, int row, int col)
{
    return rules_forbidden_type_rule(board, row, col, RULE_RENJU);
}

const char *rules_forbidden_name(ForbiddenType type)
{
    switch (type)
    {
    case FORBIDDEN_DOUBLE_THREE:
        return "三三禁手";
    case FORBIDDEN_DOUBLE_FOUR:
        return "四四禁手";
    case FORBIDDEN_OVERLINE:
        return "长连禁手";
    default:
        return "无禁手";
    }
}
