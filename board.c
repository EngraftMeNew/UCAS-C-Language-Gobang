#include "head.h"
#include <string.h>

int board[SIZE][SIZE];
int move_history[MAX_MOVES][3];
int move_count;

int last_row_black = -1;
int last_col_black = -1;
int last_row_white = -1;
int last_col_white = -1;
int last_color = EMPTY;

int turn = BLACK;
int human_color = BLACK;

const int dirs[4][2] = {
    {1, 0},
    {0, 1},
    {1, 1},
    {1, -1},
};

static void record_move(int row, int col, int color)
{
    if (move_count >= MAX_MOVES)
        return;
    move_history[move_count][0] = row;
    move_history[move_count][1] = col;
    move_history[move_count][2] = color;
    move_count++;
}

void init_board(void)
{
    memset(board, 0, sizeof(board));
    move_count = 0;
    last_row_black = -1;
    last_col_black = -1;
    last_row_white = -1;
    last_col_white = -1;
    last_color = EMPTY;
    turn = BLACK;
}

int place_move(int row, int col, int color)
{
    if (!is_legal_move(row, col, color))
        return 0;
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
    record_move(row, col, color);
    return 1;
}

// 悔棋操作
int undo_moves(int steps)
{
    int undone = 0;
    while (steps > 0 && move_count > 0)
    {
        move_count--;
        int r = move_history[move_count][0];
        int c = move_history[move_count][1];
        board[r][c] = EMPTY;
        steps--;
        undone++;
    }

    last_row_black = -1;
    last_col_black = -1;
    last_row_white = -1;
    last_col_white = -1;
    last_color = EMPTY;

    for (int i = move_count - 1; i >= 0; i--)
    {
        int r = move_history[i][0];
        int c = move_history[i][1];
        int color = move_history[i][2];
        if (color == BLACK && last_row_black < 0) // 加入<0是为了只做一次赋值
        {
            last_row_black = r;
            last_col_black = c;
        }
        if (color == WHITE && last_row_white < 0)
        {
            last_row_white = r;
            last_col_white = c;
        }
        if (last_row_black >= 0 && last_row_white >= 0)
            break;
    }

    if (move_count > 0)
        last_color = move_history[move_count - 1][2];

    turn = (last_color == EMPTY) ? BLACK : opposite_color(last_color);
    return undone;
}
