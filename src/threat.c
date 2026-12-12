#include "threat.h"
#include "board.h"
#include "rules.h"

/* Classify only windows containing the hypothetical move. Bits identify
 * completion squares, so overlapping windows cannot duplicate a win. */
MoveThreat threat_analyze(const Board *board, int row, int col, Cell color, RuleSet rules)
{
    MoveThreat t = {0};
    if (!board_in_bounds(row,col) || !board_is_empty(board,row,col) ||
        (color == CELL_BLACK && rules_forbidden_type_rule(board,row,col,rules) != FORBIDDEN_NONE))
    {
        t.forbidden = 1;
        return t;
    }
    int exact = color == CELL_BLACK && rules == RULE_RENJU;
    for (int d = 0; d < 4; d++)
    {
        int line[11];
        for (int k = 0; k < 11; k++)
        {
            int r = row + (k-5)*DIRECTIONS[d][0], c = col + (k-5)*DIRECTIONS[d][1];
            line[k] = board_in_bounds(r,c) ? (int)board->cells[r][c] : -1;
        }
        line[5] = (int)color;
        unsigned wins = 0;
        int three = 0, broken = 0;
        for (int s = 1; s <= 5; s++)
        {
            if (exact && (line[s-1] == (int)color || line[s+5] == (int)color)) continue;
            int stones = 0, gap = -1;
            for (int k = s; k < s+5; k++)
            {
                stones += line[k] == (int)color;
                if (line[k] == CELL_EMPTY) gap = k;
            }
            if (stones == 5) t.five = 1;
            if (stones == 4 && gap >= 0) wins |= 1u << gap;
        }
        for (int s = 2; s <= 5; s++)
        {
            if (line[s-1] != CELL_EMPTY || line[s+4] != CELL_EMPTY) continue;
            if (exact && (line[s-2] == (int)color || line[s+5] == (int)color)) continue;
            int stones = 0, gap = -1;
            for (int k = s; k < s+4; k++)
            {
                stones += line[k] == (int)color;
                if (line[k] == CELL_EMPTY) gap = k;
            }
            if (stones == 3 && gap >= 0)
            {
                three = 1;
                broken |= gap > s && gap < s+3;
            }
        }
        t.open_three += three;
        t.broken_three += broken;
        t.winning_points += __builtin_popcount(wins);
        /* Endpoints of the same straight four are five cells apart. */
        t.open_four |= (wins & (wins >> 5)) != 0;
    }
    t.four = t.winning_points > 0 && !t.open_four;
    t.composite = t.winning_points >= 2 || (t.four && t.open_three) || t.open_three >= 2;
    t.score = t.five ? 100000000 : t.winning_points >= 2 ? 10000000 :
              t.four ? 1000000 : 0;
    t.score += t.open_three >= 2 ? 500000 : 50000*t.open_three;
    if (t.composite) t.score += 100000;
    return t;
}
