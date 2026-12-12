#ifndef GOBANG_TYPES_H
#define GOBANG_TYPES_H

#include <stdint.h>

/* 棋盘尺寸与中心点（坐标均为 0 基） */
#define GOBANG_SIZE 15
#define GOBANG_CENTER (GOBANG_SIZE / 2)
#define GOBANG_CELLS (GOBANG_SIZE * GOBANG_SIZE)

typedef enum
{
    CELL_EMPTY = 0,
    CELL_BLACK = 1,
    CELL_WHITE = 2
} Cell;

static inline Cell opposite_color(Cell color)
{
    return (color == CELL_BLACK) ? CELL_WHITE : CELL_BLACK;
}

#define GOBANG_MAX_LINES 88

typedef struct
{
    int score;
    unsigned char open_fours;
    unsigned char open_threes;
} BoardLineStat;

typedef struct
{
    Cell cells[GOBANG_SIZE][GOBANG_SIZE];
    unsigned char near[GOBANG_SIZE][GOBANG_SIZE];
    unsigned char empty_count;
    uint64_t stones[2][4];
    uint64_t win_mask[2][4];
    unsigned short win_count[2];
    uint16_t windows[GOBANG_CELLS][4];
    uint32_t shapes[GOBANG_CELLS];
    int potential[2];  /* 分别为轮到黑棋、白棋时的局面分 */
    uint64_t four_mask[2][4], fork_mask[2][4];
    BoardLineStat line_stats[2][GOBANG_MAX_LINES];
    int64_t line_score[2];
    int line_open_fours[2];
    int line_open_threes[2];
} Board;

typedef struct
{
    int row;
    int col;
} Move;

typedef enum
{
    MODE_PVP = 1,
    MODE_PVE = 2
} GameMode;

typedef enum
{
    RULE_RENJU = 0,
    RULE_FREESTYLE = 1
} RuleSet;

typedef enum
{
    GAME_ONGOING = 0,
    GAME_BLACK_WIN,
    GAME_WHITE_WIN,
    GAME_DRAW
} GameResult;

#endif /* GOBANG_TYPES_H */
