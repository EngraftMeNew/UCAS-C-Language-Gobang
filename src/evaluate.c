#include "threat.h"
#include "ai_internal.h"

int point_score(const Board *board, int row, int col, Cell color)
{
    unsigned shape = shape_at(board, row * GOBANG_SIZE + col, color);
    return pattern_priority(shape);
}

/* 根候选额外检查连珠恰五、禁手和复合威胁。 */
int point_score_deep(const Board *board, int row, int col, Cell color)
{
    int total = point_score(board, row, col, color);
#ifndef GOBANG_DISABLE_THREAT
    MoveThreat threat = threat_analyze(board, row, col, color, active_rules);
    if (threat.forbidden)
    {
        return 0;
    }
    total += threat.score;
#endif

    return total;
}

/* 棋形变化时已分别累计双方先走的分数。 */
int evaluate_board(const Board *board, Cell side)
{
    return board->potential[color_index(side)];
}
