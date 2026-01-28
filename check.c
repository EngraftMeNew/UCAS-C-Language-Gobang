#include "config.h"
#include "head.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

// row,col shoule be [0,15)
int is_in_board(int row, int col)
{
    return (row >= 0 && row < BOARD_SIZE && col >= 0 && col < BOARD_SIZE);
}

int g_strict_legal = 1;

// 判断某个落子是否合法
// 黑棋有五连解禁
int is_legal_move(int row, int col, int color)
{
    int exists_five = 0;
    if (!is_in_board(row, col))
        return 0;
    if (board[row][col] != 0)
        return 0;
    if (color == BLACK && !g_strict_legal)
        return 1;
    // 黑棋的禁手判断
    if (color == BLACK)
    {
        int max_len = 0;
        board[row][col] = color;
        for (int i = 0; i < 4; i++)
        {
            int len = count_continuous(row, col, dirs[i][0], dirs[i][1], color);
            if (len == 5)
            {
                exists_five = 1;
            }
            max_len = fmax(len, max_len);
        }
        if (exists_five)
        {
            board[row][col] = 0;
            return 1; // 有五连不禁手
        }
        if (max_len > 5)
        {
            board[row][col] = 0;
            return 0;
        }
        PatternStat *stat = &ps[color][row][col];
        analyze_point_shapes(row, col, color, stat);
        board[row][col] = 0;
        // 禁手判断
        if (stat->live_four + stat->rush_four >= 2)
            return 0; // 四四禁手
        if (stat->live_three + stat->jump_three >= 2)
            return 0; // 双活三禁手
    }
    return 1;
}

int count_continuous(int row, int col, int dx, int dy, int color)
{
    int r = row;
    int c = col;
    int cnt = 0;
    while (is_in_board(r, c) && board[r][c] == color)
    {
        cnt++;
        r += dy;
        c += dx;
    }
    r = row - dy;
    c = col - dx;
    while (is_in_board(r, c) && board[r][c] == color)
    {
        cnt++;
        r -= dy;
        c -= dx;
    }
    return cnt;
}

int five_check(int row, int col, int color)
{
    for (int i = 0; i < 4; i++)
    {
        int len = count_continuous(row, col, dirs[i][0], dirs[i][1], color);
        if (color == BLACK)
        {
            // 黑棋不能长连
            if (len == 5)
                return 1;
        }
        else if (len >= 5)
            return 1;
    }
    return 0;
}

// 提取出一个方向上左右各四个到Line数组，center_idx为当前子坐标
