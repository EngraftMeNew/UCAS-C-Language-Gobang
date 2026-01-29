#include "head.h"
#include <string.h>
#include <stdint.h>

int board[SIZE][SIZE];
int move_history[MAX_MOVES][3];
int move_count;
uint64_t zkey = 0;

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

static uint64_t zobrist[3][SIZE][SIZE];
static int zobrist_inited = 0;

static uint64_t splitmix64(uint64_t *state)
{
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void init_zobrist(void)
{
    if (zobrist_inited)
        return;
    uint64_t seed = 0x1234567890abcdefULL;
    for (int color = BLACK; color <= WHITE; color++)
    {
        for (int r = 0; r < SIZE; r++)
        {
            for (int c = 0; c < SIZE; c++)
            {
                zobrist[color][r][c] = splitmix64(&seed);
            }
        }
    }
    zobrist_inited = 1;
}

void do_move_fast(int row, int col, int color)
{
    board[row][col] = color;
    zkey ^= zobrist[color][row][col];
}

void undo_move_fast(int row, int col, int color)
{
    board[row][col] = EMPTY;
    zkey ^= zobrist[color][row][col];
}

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
    init_zobrist();
    memset(board, 0, sizeof(board));
    move_count = 0;
    last_row_black = -1;
    last_col_black = -1;
    last_row_white = -1;
    last_col_white = -1;
    last_color = EMPTY;
    turn = BLACK;
    zkey = 0;
}

int place_move(int row, int col, int color)
{
    if (!is_legal_move(row, col, color))
        return 0;
    do_move_fast(row, col, color);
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
        int color = move_history[move_count][2];
        undo_move_fast(r, c, color);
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
