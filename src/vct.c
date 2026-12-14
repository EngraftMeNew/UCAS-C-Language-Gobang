#include "ai_internal.h"

/* 连续威胁搜索。进攻方只需找到一条路线，防守方必须逐一验证。
 * 返回 1 表示找到强制胜，0 表示未找到，-1 表示预算耗尽。 */
static int attack(Board *board, Cell side, int depth, double deadline, uint64_t key, Move *best);

/* 这里的键已经包含进攻方颜色，仅随双方落子更新。 */
static uint64_t child_key(uint64_t key, Cell color, Move move)
{
    return key ^ zobrist[color_index(color)][move.row][move.col];
}

static int defend(Board *board, Cell side, int depth, double deadline, uint64_t key)
{
    Cell defender = opposite_color(side);
    ThreatInfo threats;
    scan_threats(board, defender, &threats);
    if (threats.own_wins)
        return 0;
    Move next;
    SearchUndo undo;
    if (threats.opp_wins)
    {
        if (threats.opp_wins > 1 || !threats.legal_blocks)
            return 1;
        Move block = threats.block_move;
        search_play(board, block, defender, &undo);
        int result = attack(board, side, depth, deadline, child_key(key, defender, block), &next);
        search_undo(board, block, &undo);
        return result;
    }

    Move fork;
    if (!depth || !has_winning_fork(board, side, &fork))
        return 0;

    ScoredMove moves[GOBANG_CELLS];
    int count = collect_evasions(board, defender, fork, moves);
    if (count < 0)
    {
        /* 无法收窄时逐一验证所有合法应手，包含远处改变黑棋禁手的着法。 */
        count = 0;
        for (int i = 0; i < GOBANG_CELLS; i++)
        {
            int r = i / GOBANG_SIZE, c = i % GOBANG_SIZE;
            if (!board_is_empty(board, r, c) ||
                (defender == CELL_BLACK && rules_forbidden_type_rule(board, r, c, active_rules)))
                continue;
            moves[count++].move = (Move){r, c};
        }
    }
    for (int i = 0; i < count; i++)
    {
        if (now_ms() >= deadline)
            return -1;
        Move m = moves[i].move;
        search_play(board, m, defender, &undo);
        int result = attack(board, side, depth, deadline, child_key(key, defender, m), &next);
        search_undo(board, m, &undo);
        if (result != 1)
            return result;
    }
    return 1;
}

/* 活三和冲四在两格内一定有己子。只给能续攻的点排序，避免普通
 * 候选列表中分数很高的防点挤掉进攻手。最后一次主动进攻必须成四。 */
static int forcing_moves(const Board *board, Cell side, int depth, ScoredMove moves[GOBANG_CELLS])
{
    uint64_t near[4];
    const uint64_t *mask = board->four_mask[color_index(side)];
    if (depth > 1)
    {
        int replies = collect_evasions(board, side, (Move){-1, -1}, moves);
        if (replies >= 0)
            return replies;
        nearby_empty(board, near);
        mask = near;
    }

    int count = 0;
    Cell opponent = opposite_color(side);
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = mask[w]; bits; bits &= bits - 1)
        {
            int i = w * 64 + __builtin_ctzll(bits);
            unsigned shape = shape_at(board, i, side);
            if (shape < SHAPE_THREE)
                continue;
            int r = i / GOBANG_SIZE, c = i % GOBANG_SIZE;
            if (side == CELL_BLACK && rules_forbidden_type_rule(board, r, c, active_rules))
                continue;
            int score = 2 * pattern_priority(shape) + pattern_priority(shape_at(board, i, opponent));
            int j = count++;
            while (j && moves[j - 1].score < score)
            {
                moves[j] = moves[j - 1];
                j--;
            }
            moves[j] = (ScoredMove){{r, c}, score};
        }
    return count;
}

static int attack(Board *board, Cell side, int depth, double deadline, uint64_t key, Move *best)
{
    ctx.nodes++;
    if (now_ms() >= deadline)
        return -1;
    /* 失败结果可用于更浅的搜索，已证胜的着法可用于更深的搜索。 */
    Move cached;
    int searched;
    if (depth > 0 && tt_probe(key, 0, -AI_INF, AI_INF, &cached, &searched))
    {
        if (cached.row < 0 && depth <= searched)
            return 0;
        if (cached.row >= 0 && depth >= searched)
        {
            *best = cached;
            return 1;
        }
    }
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

    /* 对手反冲时，堵四后原有的活三仍可能有效。这种被迫应手
     * 无须另成三，也不占用进攻深度。 */
    int forced = threats.opp_wins != 0;
    ScoredMove moves[GOBANG_CELLS];
    int count = 1;
    if (forced)
        moves[0].move = threats.block_move;
    else
        count = forcing_moves(board, side, depth, moves);
    for (int i = 0; i < count; i++)
    {
        Move move = moves[i].move;
        int index = move.row * GOBANG_SIZE + move.col;
        if (!forced && shape_at(board, index, side) < SHAPE_THREE)
            continue;
        SearchUndo undo;
        search_play(board, move, side, &undo);
        int result = defend(board, side, forced ? depth : depth - 1, deadline, child_key(key, side, move));
        search_undo(board, move, &undo);
        if (result == 1)
        {
            *best = move;
            tt_store(key, depth, depth, TT_EXACT, move);
        }
        if (result != 0)
            return result;
    }
    if (now_ms() >= deadline)
        return -1;
    tt_store(key, depth, depth, TT_EXACT, (Move){-1, -1});
    return 0;
}

int vct_search(Board *board, Cell side, int max_depth, double deadline, Move *move)
{
    if (deadline > ctx.deadline_ms)
        deadline = ctx.deadline_ms;
    /* 与常规搜索区分开，失败表示本次未证胜，并非局面分数。 */
    uint64_t key = compute_hash(board) ^ zobrist_side[color_index(side)] ^ UINT64_C(0x93a9674b72d1832e);
    for (int depth = 2 + max_depth % 2; depth <= max_depth; depth += 2)
    {
        int result = attack(board, side, depth, deadline, key, move);
        if (result != 0)
            return result;
    }
    return 0;
}
