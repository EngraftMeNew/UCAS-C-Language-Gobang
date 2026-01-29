#ifndef HEAD_H
#define HEAD_H

#include "config.h"
#include "pattern.h"
#include <stdint.h>

extern int board[SIZE][SIZE];
extern int move_history[MAX_MOVES][3];
extern int move_count;
extern uint64_t zkey;

extern int last_row_black;
extern int last_col_black;
extern int last_row_white;
extern int last_col_white;
extern int last_color;

extern int turn;
extern int human_color;

extern const int dirs[4][2];

void init_board(void);
int place_move(int row, int col, int color);
int undo_moves(int steps);
void do_move_fast(int row, int col, int color);
void undo_move_fast(int row, int col, int color);

void display_board(void);
int input_move(int color);

int is_in_board(int row, int col);
int count_continuous(int row, int col, int dx, int dy, int color);
int five_check(int row, int col, int color);
int is_legal_move_fast(int row, int col, int color);
int is_legal_move(int row, int col, int color);

int collect_candidates(int out[][2], int max_out, int radius);

int score_move(int row, int col, int color);
int evaluate_position(int color);
int ai_move(int color, int *out_row, int *out_col);

void pvp(void);
void pve(void);

#endif
