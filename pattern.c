#include "head.h"
#include <string.h>

static void eval_dir(int row, int col, int dx, int dy, int color, PatternStat *ps)
{
    int left = 0;
    int r = row - dy;
    int c = col - dx;
    while (is_in_board(r, c) && board[r][c] == color)
    {
        left++;
        r -= dy;
        c -= dx;
    }
    int open_left = (is_in_board(r, c) && board[r][c] == EMPTY);

    int right = 0;
    r = row + dy;
    c = col + dx;
    while (is_in_board(r, c) && board[r][c] == color)
    {
        right++;
        r += dy;
        c += dx;
    }
    int open_right = (is_in_board(r, c) && board[r][c] == EMPTY);

    int total = left + right + 1;
    if (total >= 5)
    {
        ps->five++;
        if (total > 5)
            ps->overline = 1;
        return;
    }

    if (total == 4)
    {
        if (open_left && open_right)
            ps->live_four++;
        else if (open_left || open_right)
            ps->rush_four++;
        return;
    }

    if (total == 3)
    {
        if (open_left && open_right)
            ps->live_three++;
        else if (open_left || open_right)
            ps->rush_three++;
        return;
    }

    if (total == 2)
    {
        if (open_left && open_right)
            ps->live_two++;
        else if (open_left || open_right)
            ps->rush_two++;
        return;
    }
}

void analyze_point(int row, int col, int color, PatternStat *out)
{
    if (!out)
        return;
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < 4; i++)
    {
        eval_dir(row, col, dirs[i][0], dirs[i][1], color, out);
    }
}

int score_patterns(const PatternStat *ps)
{
    int s = 0;
    s += ps->five * VALUE_FIVE;
    s += ps->live_four * VALUE_LIVE_FOUR;
    s += ps->rush_four * VALUE_RUSH_FOUR;
    s += ps->live_three * VALUE_LIVE_THREE;
    s += ps->rush_three * VALUE_RUSH_THREE;
    s += ps->live_two * VALUE_LIVE_TWO;
    s += ps->rush_two * VALUE_RUSH_TWO;
    return s;
}
