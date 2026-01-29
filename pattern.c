#include "head.h"
#include <string.h>

enum
{
    LINE_RADIUS = 4,
    LINE_LEN = LINE_RADIUS * 2 + 1
};

static int origin_in_segment(int start_r, int start_c, int dx, int dy, int len,
                             int origin_r, int origin_c)
{
    int r = start_r;
    int c = start_c;
    for (int i = 0; i < len; i++)
    {
        if (r == origin_r && c == origin_c)
            return 1;
        r += dy;
        c += dx;
    }
    return 0;
}

static int count_five_points_for_origin(int origin_r, int origin_c, int dx, int dy, int color)
{
    int count = 0;
    for (int k = -LINE_RADIUS; k <= LINE_RADIUS; k++)
    {
        int r = origin_r + k * dy;
        int c = origin_c + k * dx;
        if (!is_in_board(r, c))
            continue;
        if (board[r][c] != EMPTY)
            continue;
        if (!is_legal_move_fast(r, c, color))
            continue;

        board[r][c] = color;
        int left = 0;
        int rr = r - dy;
        int cc = c - dx;
        while (is_in_board(rr, cc) && board[rr][cc] == color)
        {
            left++;
            rr -= dy;
            cc -= dx;
        }
        int right = 0;
        rr = r + dy;
        cc = c + dx;
        while (is_in_board(rr, cc) && board[rr][cc] == color)
        {
            right++;
            rr += dy;
            cc += dx;
        }
        int total = left + right + 1;
        int start_r = r - dy * left;
        int start_c = c - dx * left;
        if (total >= 5 && origin_in_segment(start_r, start_c, dx, dy, total, origin_r, origin_c))
            count++;
        board[r][c] = EMPTY;
    }
    return count;
}

static int would_make_live_four(int origin_r, int origin_c, int dx, int dy, int color)
{
    for (int k = -LINE_RADIUS; k <= LINE_RADIUS; k++)
    {
        int r = origin_r + k * dy;
        int c = origin_c + k * dx;
        if (!is_in_board(r, c))
            continue;
        if (board[r][c] != EMPTY)
            continue;
        if (!is_legal_move_fast(r, c, color))
            continue;

        board[r][c] = color;
        int win_pts = count_five_points_for_origin(origin_r, origin_c, dx, dy, color);
        board[r][c] = EMPTY;
        if (win_pts >= 2)
            return 1;
    }
    return 0;
}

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

    int win_pts = count_five_points_for_origin(row, col, dx, dy, color);
    int is_live_four = 0;
    int is_rush_four = 0;
    if (win_pts >= 2)
        is_live_four = 1;
    else if (win_pts == 1)
        is_rush_four = 1;
    else if (total == 4)
    {
        if (open_left && open_right)
            is_live_four = 1;
        else if (open_left || open_right)
            is_rush_four = 1;
    }
    if (is_live_four)
        ps->live_four++;
    else if (is_rush_four)
        ps->rush_four++;

    if (total <= 3)
    {
        if (would_make_live_four(row, col, dx, dy, color))
            ps->live_three++;
        else if (total == 3 && (open_left || open_right))
            ps->rush_three++;
    }

    if (total == 2)
    {
        if (open_left && open_right)
            ps->live_two++;
        else if (open_left || open_right)
            ps->rush_two++;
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
