#ifdef _WIN32
#include <windows.h>
#endif
#include "head.h"
#include "config.h"
#include <stdio.h>
#include <string.h>

int human_color;

int turn = BLACK; // 1 for black, 2 for white

#ifdef AI_SELFTEST
void ai_selftest(void);
#endif

const char play1Pic[] = "●"; // 黑棋子;
const char play1CurrentPic[] = "▲";

const char play2Pic[] = "◎"; // 白棋子;
const char play2CurrentPic[] = "△";

// 此数组用于记录当前的棋盘的格局
int arrayForInnerBoardLayout[SIZE][SIZE]; // to keep 0/1/2 for empty/black/white
// 此数组存储用于显示的棋盘
char Display_Board[SIZE][SIZE * CHARSIZE + 1];

// 空棋盘模板
const char Display_EmptyBoard[SIZE][SIZE * CHARSIZE + 1] =
    {
        "┏┯┯┯┯┯┯┯┯┯┯┯┯┯┓",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┠┼┼┼┼┼┼┼┼┼┼┼┼┼┨",
        "┗┷┷┷┷┷┷┷┷┷┷┷┷┷┛"};

const int dirs[4][2] = { //{dx,dy}
    {1, 0},
    {0, 1},
    {1, 1},
    {1, -1}};
/*attention: dx 对应col dy对应row*/

PatternStat ps[3][SIZE][SIZE];
// 对于白棋，每次更新 ps[2][r][c]
// 对于黑棋，每次在禁手中更新 ps[1][r][c],之后就不更新了
//  ps[color][r][c] 表示：假设 color 落在 (r,c) 后，该点四方向的 PatternStat

int main()
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
#ifdef AI_SELFTEST
    ai_selftest();
    return 0;
#endif
    init_pattern_stats();
    initBoard();
    char mode_str[8];
    printf("Welcome to Gobang Game!\n");
    printf("Author: Li Duoran\n");
    printf("==============================\n");
    printf("please input your mode choose:\n");
    printf("1 for pvp\n");
    printf("2 for pve\n");
    printf("==============================\n");
    printf("Your choice: ");
    scanf("%7s", mode_str);
    if (strcmp(mode_str, "pvp") == 0 || mode_str[0] == '1')
    {
        DisplayBoard();
        pvp();
    }
    else if (strcmp(mode_str, "pve") == 0 || mode_str[0] == '2')
    {
        char color_str[8];
        human_color = BLACK;
        while (1)
        {
            printf("==============================\n");
            printf("please choose your color:\n");
            printf("1 for black\n");
            printf("2 for white\n");
            printf("==============================\n");
            printf("Your choice: ");
            scanf("%7s", color_str);
            if (strcmp(color_str, "black") == 0 || color_str[0] == '1')
            {
                human_color = BLACK;
                break;
            }
            if (strcmp(color_str, "white") == 0 || color_str[0] == '2')
            {
                human_color = WHITE;
                // 如果AI下黑棋，那么就落在中心点
                board[SIZE / 2][SIZE / 2] = BLACK;
                last_row_black = SIZE / 2;
                last_col_black = SIZE / 2;
                last_color = BLACK;
                record_move(SIZE / 2, SIZE / 2, BLACK);
                turn = WHITE;
                break;
            }
            printf("Invalid choice. Try again.\n");
        }
        DisplayBoard();
        pve();
    }
    return 0;
}

void init_pattern_stats(void)
{
    for (int color = 1; color <= 2; color++)
        for (int r = 0; r < SIZE; r++)
            for (int c = 0; c < SIZE; c++)
            {
                ps[color][r][c].live_four = 0;
                ps[color][r][c].rush_four = 0;
                ps[color][r][c].live_three = 0;
                ps[color][r][c].jump_three = 0;
                ps[color][r][c].sleep_three = 0;
                ps[color][r][c].live_two = 0;
                ps[color][r][c].sleep_two = 0;
            }
}
