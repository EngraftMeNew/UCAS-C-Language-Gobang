/*
AI下棋
*/

#include "head.h"
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <math.h>

// 把棋子真正落到棋盘上
static int apply_move(int row, int col, int color)
{
    board[row][col] = color;
    if (color == BLACK)
    {
        last_row_black = row;
        last_col_black = col;
    }
    else
    {
        last_row_white = row;
        last_col_white = col;
    }
    last_color = color;
    return 1;
}

static int ai_random_move(int color, int *out_row, int *out_col)
{
    int candidates[SIZE * SIZE][2];
    int count = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (is_legal_move(r, c, color))
            {
                candidates[count][0] = r;
                candidates[count][1] = c;
                count++;
            }
        }
    }
    if (count == 0)
        return 0;

    int idx = rand() % count;
    int row = candidates[idx][0];
    int col = candidates[idx][1];
    if (out_row)
        *out_row = row;
    if (out_col)
        *out_col = col;
    return apply_move(row, col, color);
}

static int pattern_score(const PatternStat *ps)
{
    int s = 0;
    s += ps->live_four * 1000000;
    s += ps->rush_four * 200000;
    s += ps->live_three * 20000;
    s += ps->sleep_three * 2000;
    return s;
}

// 对某点给分：进攻分 + 防守分(对手在这里能有多强)
int eval_move(int row, int col, int color)
{
    if (!is_legal_move(row, col, color))
        return INT_MIN / 4;

    // 试落子
    board[row][col] = color;

    // 直接成五：最高分
    if (five_check(row, col, color))
    {
        board[row][col] = 0;
        return INT_MAX / 4;
    }

    PatternStat *me = &ps[color][row][col];
    analyze_point_patterns(row, col, color, me);

    // 撤销
    board[row][col] = 0;

    // 防守：如果对手在这里下很强，我也应该优先占掉
    int opp = opposite_color(color);
    int def = 0;
    if (is_legal_move(row, col, opp))
    {
        board[row][col] = opp;
        PatternStat *him = &ps[opp][row][col];
        analyze_point_patterns(row, col, opp, him);
        board[row][col] = 0;
        def = pattern_score(him);
    }

    return pattern_score(me) + (def * 8 / 10); 
}

void pve()
{
    static int seeded = 0;
    if (!seeded)
    {
        srand((unsigned)time(NULL));
        seeded = 1;
    }

    int turn = BLACK; // 1 for black, 2 for white
    while (1)
    {
        if (turn == human_color)
        {
            printf("Player %d's turn. Please input your move (row col): ", turn);
            input_move(turn);
        }
        else
        {
            int row = -1;
            int col = -1;
            printf("AI %d's turn.\n", turn);
            if (!ai_random_move(turn, &row, &col))
            {
                printf("No legal moves left. Draw.\n");
                break;
            }
            printf("AI move: %d %c\n", 15 - row, (char)('a' + col));
        }

        DisplayBoard();
        if (five_check(last_color == BLACK ? last_row_black : last_row_white,
                       last_color == BLACK ? last_col_black : last_col_white,
                       last_color))
        {
            if (last_color == human_color)
                printf("Player %d wins!\n", last_color);
            else
                printf("AI %d wins!\n", last_color);
            break;
        }
        turn = opposite_color(turn);
    }
}
