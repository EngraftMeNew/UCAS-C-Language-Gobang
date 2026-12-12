#include "threat.h"
#include "ai_internal.h"

int point_score(const Board *board, int row, int col, Cell color)
{
    unsigned shape = shape_at(board, row * GOBANG_SIZE + col, color);
    int weak = shape % SHAPE_THREE;
    int threes = shape % SHAPE_FOUR / SHAPE_THREE;
    int fours = shape / SHAPE_FOUR;
    int score = weak * weak * 30 + threes * 10000;
    if (fours >= 2)
        score += 2000000;
    else if (fours)
        score += threes ? 600000 : 50000;
    else if (threes >= 2)
        score += 150000;
    return score;
}

/* 根候选额外检查连珠恰五、禁手和复合威胁。 */
int point_score_deep(const Board *board, int row, int col, Cell color)
{
    int total = point_score(board, row, col, color);
#ifndef GOBANG_DISABLE_THREAT
    MoveThreat threat = threat_analyze(board, row, col, color, active_rules);
    if (threat.forbidden)
    {
        return -1000000;
    }
    total += threat.score;
#endif

    return total;
}

/* 轮到走的一方可先兑现威胁，保留少量先手权重。 */
int evaluate_board(const Board *board, Cell side)
{
    int me = color_index(side);
    return 11 * board->potential[me] - 10 * board->potential[1 - me];
}
