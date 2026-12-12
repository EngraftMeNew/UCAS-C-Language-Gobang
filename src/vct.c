#include "ai_internal.h"

/* 连续威胁搜索。进攻方只需找到一条路线，防守方必须逐一验证。
 * 返回 1 表示找到强制胜，0 表示未找到，-1 表示预算耗尽。 */
#define VCT_WIDTH 12

static int attack(Board *board, Cell side, int depth, double deadline, Move *best);

static int defend(Board *board, Cell side, int depth, double deadline)
{
    Cell defender = opposite_color(side);
    ThreatInfo threats;
    scan_threats(board, defender, &threats);
    if (threats.own_wins)
        return 0;
    Move next;
    if (threats.opp_wins)
    {
        if (threats.opp_wins > 1 || !threats.legal_blocks)
            return 1;
        Move block = threats.block_move;
        search_set(board, block.row, block.col, defender);
        int result = attack(board, side, depth, deadline, &next);
        search_set(board, block.row, block.col, CELL_EMPTY);
        return result;
    }

    Move fork;
    if (!depth || !has_winning_fork(board, side, &fork))
        return 0;

    /* 先查直接封堵和反冲。其余空点仍须验证，尤其是连珠黑棋
     * 的合法性可能因防守着改变，不能只枚举活三两端。 */
    int replies = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < GOBANG_CELLS; i++)
        {
            int r = i / GOBANG_SIZE, c = i % GOBANG_SIZE;
            if (!board_is_empty(board, r, c))
                continue;
            int urgent = (r == fork.row && c == fork.col) ||
                         shape_at(board, i, defender) >= SHAPE_FOUR ||
                         shape_at(board, i, side) >= SHAPE_FOUR;
            if (urgent != (pass == 0))
                continue;
            if (now_ms() >= deadline)
                return -1;
            if (defender == CELL_BLACK && rules_forbidden_type_rule(board, r, c, active_rules))
                continue;
            replies++;
            search_set(board, r, c, defender);
            int result = attack(board, side, depth, deadline, &next);
            search_set(board, r, c, CELL_EMPTY);
            if (result != 1)
                return result;
        }
    return replies > 0;
}

static int attack(Board *board, Cell side, int depth, double deadline, Move *best)
{
    ctx.nodes++;
    if (now_ms() >= deadline)
        return -1;
    ThreatInfo threats;
    scan_threats(board, side, &threats);
    if (threats.own_wins)
    {
        *best = threats.own_win_move;
        return 1;
    }
    if (threats.opp_wins > 1 || (threats.opp_wins && !threats.legal_blocks))
        return 0;
    if (!threats.opp_wins && has_winning_fork(board, side, best))
        return 1;
    if (depth <= 0)
        return 0;

    ScoredMove moves[VCT_WIDTH];
    int count = 1;
    if (threats.opp_wins)
        moves[0].move = threats.block_move;
    else
        count = collect_quiet(board, side, (Move){-1, -1}, moves, VCT_WIDTH, 0);
    for (int i = 0; i < count; i++)
    {
        Move move = moves[i].move;
        int index = move.row * GOBANG_SIZE + move.col;
        if (shape_at(board, index, side) < SHAPE_THREE)
            continue;
        search_set(board, move.row, move.col, side);
        int result = defend(board, side, depth - 1, deadline);
        search_set(board, move.row, move.col, CELL_EMPTY);
        if (result == 1)
            *best = move;
        if (result != 0)
            return result;
    }
    return now_ms() >= deadline ? -1 : 0;
}

int vct_search(Board *board, Cell side, int max_depth, double deadline, Move *move)
{
    if (deadline > ctx.deadline_ms)
        deadline = ctx.deadline_ms;
    for (int depth = 2; depth <= max_depth; depth++)
    {
        int result = attack(board, side, depth, deadline, move);
        if (result != 0)
            return result;
    }
    return 0;
}
