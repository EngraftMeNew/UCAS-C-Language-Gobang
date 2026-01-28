#ifndef HEAD_H
#define HEAD_H

#include "config.h"
#include "pattern.h"

/*===========================显示相关===========================*/
extern const char play1Pic[]; // 黑棋子;
extern const char play1CurrentPic[];
extern const char play2Pic[]; // 白棋子;
extern const char play2CurrentPic[];

// 此数组用于记录当前的棋盘的格局
extern int board[SIZE][SIZE]; // to keep 0/1/2 for empty/black/white

// 此数组存储用于显示的棋盘
extern char Display_Board[SIZE][SIZE * CHARSIZE + 1];

// 空棋盘模板
extern const char Display_EmptyBoard[SIZE][SIZE * CHARSIZE + 1];

extern const int dirs[4][2];
/*attention: dx 对应col dy对应row*/

extern int turn;
extern int human_color;
/*===========================棋盘维护相关===========================*/

extern int last_row_black;
extern int last_col_black;
extern int last_row_white;
extern int last_col_white;
extern int last_color;
extern int move_count;

void initBoard(void);
void DisplayBoard(void);
// void init_board(void);
// void display_board(void);
int input_move(int turn);
void record_move(int row, int col, int color);
int undo_moves(int steps);
int is_in_board(int row, int col);
int is_legal_move(int row, int col, int color);
extern int g_strict_legal;
int count_continuous(int row, int col, int dx, int dy, int color); // 某一方向上连续棋子
int five_check(int row, int col, int color);
int overline(int row, int col, int color);

/*===========================Pattern===========================*/
// Pattern cache for each color and position.
extern PatternStat ps[3][SIZE][SIZE];
// ps[color][r][c]: patterns if color plays at (r,c)

void init_pattern_stats(void);

/*===========================对战相关===========================*/
void pvp(void);
void pve();

/*===========================AI相关===========================*/
int ai_random_move(int color, int *out_row, int *out_col);
int score_move(int r, int c, int color);
int evaluate_position(int color);
int ai_move(int color, int *out_row, int *out_col);

int search_forced_win(int color, int depth, int *best_move);
int minimax(int color, int depth, int alpha, int beta, int *best_move);
#endif
