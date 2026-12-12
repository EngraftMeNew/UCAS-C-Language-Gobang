#ifndef GOBANG_THREAT_H
#define GOBANG_THREAT_H

#include "types.h"

typedef struct
{
    int five;
    int winning_points;
    int open_four;
    int four;
    int open_three;
    int broken_three;
    int composite;
    int forbidden;
    int score;
} MoveThreat;

/* 分析一个落点对指定颜色形成的棋形/威胁。 */
MoveThreat threat_analyze(const Board *board, int row, int col,
                          Cell color, RuleSet rules);

#endif /* GOBANG_THREAT_H */
