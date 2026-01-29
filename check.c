#include "head.h"
#include <string.h>
#include <math.h>

enum
{
    LINE_RADIUS = 4,
    LINE_LEN = LINE_RADIUS * 2 + 1
};


// 合法栈
static int legal_stack_count = 0;
static int legal_stack[MAX_MOVES][2];

static int legal_stack_contains(int row, int col)
{
    for (int i = 0; i < legal_stack_count; i++)
    {
        if (legal_stack[i][0] == row && legal_stack[i][1] == col)
            return 1;
    }
    return 0;
}

// 提取一行
static void extract_line(int row, int col, int dx, int dy, int color, char line[LINE_LEN + 1])
{
    int idx = 0;
    for (int k = -LINE_RADIUS; k <= LINE_RADIUS; k++)
    {
        int r = row + k * dy;
        int c = col + k * dx;
        char ch = '2';
        if (is_in_board(r, c))
        {
            if (board[r][c] == EMPTY)
                ch = '0';
            else if (board[r][c] == color)
                ch = '1';
            else
                ch = '2';
        }
        line[idx++] = ch;
    }
    line[idx] = '\0';
}

static int count_four_patterns_in_line(const char *line, int center)
{
    static const char *patterns[] = {
        "011110",
        "211110",
        "011112",
        "10111",
        "11011",
        "11101",
    };
    int count = 0;
    int n = (int)strlen(line);
    for (int i = 0; i < (int)(sizeof(patterns) / sizeof(patterns[0])); i++)
    {
        const char *p = patterns[i];
        int m = (int)strlen(p);
        for (int s = 0; s + m <= n; s++)
        {
            int ok = 1;
            for (int k = 0; k < m; k++)
            {
                if (line[s + k] != p[k])
                {
                    ok = 0;
                    break;
                }
            }
            if (!ok)
                continue;

            int center_in = 0;
            for (int k = 0; k < m; k++)
            {
                if (p[k] == '1' && (s + k) == center)
                {
                    center_in = 1;
                    break;
                }
            }
            if (center_in)
                count++;
        }
    }
    return count;
}

int is_in_board(int row, int col)
{
    return (row >= 0 && row < SIZE && col >= 0 && col < SIZE);
}

int count_continuous(int row, int col, int dx, int dy, int color)
{
    int count = 0;
    int r = row;
    int c = col;
    while (is_in_board(r, c) && board[r][c] == color)
    {
        count++;
        r += dy;
        c += dx;
    }
    r = row - dy;
    c = col - dx;
    while (is_in_board(r, c) && board[r][c] == color)
    {
        count++;
        r -= dy;
        c -= dx;
    }
    return count;
}

int five_check(int row, int col, int color)
{
    for (int i = 0; i < 4; i++)
    {
        int len = count_continuous(row, col, dirs[i][0], dirs[i][1], color);
        if (color == BLACK)
        {
            if (len == 5)
                return 1;
        }
        else
        {
            if (len >= 5)
                return 1;
        }
    }
    return 0;
}


int is_legal_move_fast(int row, int col, int color)
{
    if (!is_in_board(row, col))
        return 0;
    if (board[row][col] != EMPTY)
        return 0;
    if (color != BLACK)
        return 1;

    board[row][col] = color;
    int max_len = 0;
    for (int i = 0; i < 4; i++)
    {
        int len = count_continuous(row, col, dirs[i][0], dirs[i][1], color);
        if (len > max_len)
            max_len = len;
    }
    board[row][col] = EMPTY;
    if (max_len > 5)
        return 0;
    return 1;
}

int is_legal_move(int row, int col, int color)
{
    if (!is_in_board(row, col))
        return 0;
    if (board[row][col] != EMPTY)
        return 0;
    if (color != BLACK)
        return 1;

    if (legal_stack_contains(row, col))
        return 1;

    int skip_live_three = (legal_stack_count > 0);
    int pushed = 0;
    if (legal_stack_count < MAX_MOVES)
    {
        legal_stack[legal_stack_count][0] = row;
        legal_stack[legal_stack_count][1] = col;
        legal_stack_count++;
        pushed = 1;
    }

    int legal = 1;
    board[row][col] = color;

    int exists_five = 0;
    int max_len = 0;
    for (int i = 0; i < 4; i++)
    {
        int len = count_continuous(row, col, dirs[i][0], dirs[i][1], color);
        if (len == 5)
            exists_five = 1;
        if (len > max_len)
            max_len = len;
    }
    if (max_len > 5)
    {
        legal = 0;
        goto done;
    }
    if (exists_five)
    {
        legal = 1;
        goto done;
    }

    if (!skip_live_three)
    {
        PatternStat ps;
        analyze_point(row, col, color, &ps);
        if (ps.live_three >= 2)
        {
            legal = 0;
            goto done;
        }
    }

    int four_count = 0;
    char line[LINE_LEN + 1];
    for (int i = 0; i < 4; i++)
    {
        extract_line(row, col, dirs[i][0], dirs[i][1], color, line);
        four_count += count_four_patterns_in_line(line, LINE_RADIUS);
    }
    if (four_count >= 2)
    {
        legal = 0;
        goto done;
    }

done:
    board[row][col] = EMPTY;
    if (pushed)
        legal_stack_count--;
    return legal;
}
