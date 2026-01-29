#include "config.h"
#include "head.h"
#include <stdio.h>

int board[BOARD_SIZE][BOARD_SIZE];
int move_history[SIZE * SIZE][3];
int move_count;

void initBoard()
{
    for (int i = 0; i < BOARD_SIZE; i++)
    {
        for (int j = 0; j < BOARD_SIZE; j++)
        {
            board[i][j] = 0;
        }
    }
    for (int i = 0; i < SIZE; i++)
    {
        for (int j = 0; j < SIZE * CHARSIZE + 1; j++)
        {
            Display_Board[i][j] = Display_EmptyBoard[i][j];
        }
    }
    move_count = 0;
    last_row_black = -1;
    last_col_black = -1;
    last_row_white = -1;
    last_col_white = -1;
    last_color = 0;
    FILE *f = fopen("record.txt", "w");
    if (f)
        fclose(f);
}

void record_move(int row, int col, int color)
{
    if (move_count >= SIZE * SIZE)
        return;
    move_history[move_count][0] = row;
    move_history[move_count][1] = col;
    move_history[move_count][2] = color;
    move_count++;
    FILE *f = fopen("record.txt", "a");
    if (f)
    {
        fprintf(f, "%s:%d%c\n", color == BLACK ? "black" : "white", SIZE - row, 'a' + col);
        fclose(f);
    }
}

int undo_moves(int steps)
{
    int undone = 0;
    while (steps > 0 && move_count > 0)
    {
        move_count--;
        int r = move_history[move_count][0];
        int c = move_history[move_count][1];
        int color = move_history[move_count][2];
        board[r][c] = EMPTY;
        FILE *f = fopen("record.txt", "a");
        if (f)
        {
            fprintf(f, "undo:%s:%d%c\n", color == BLACK ? "black" : "white", SIZE - r, 'a' + c);
            fclose(f);
        }
        steps--;
        undone++;
    }

    last_row_black = -1;
    last_col_black = -1;
    last_row_white = -1;
    last_col_white = -1;
    last_color = 0;
    if (move_count > 0)
    {
        last_color = move_history[move_count - 1][2];
        for (int i = move_count - 1; i >= 0; i--)
        {
            if (move_history[i][2] == BLACK && last_row_black == -1)
            {
                last_row_black = move_history[i][0];
                last_col_black = move_history[i][1];
            }
            if (move_history[i][2] == WHITE && last_row_white == -1)
            {
                last_row_white = move_history[i][0];
                last_col_white = move_history[i][1];
            }
            if (last_row_black != -1 && last_row_white != -1)
                break;
        }
        turn = opposite_color(last_color);
    }
    else
    {
        turn = BLACK;
    }
    return undone;
}
