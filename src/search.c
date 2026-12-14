#include <stddef.h>
#include "ai_internal.h"

/* 强制封堵不消耗常规深度，限制额外延伸以控制连续反冲。 */
#define FORCED_PLY_LIMIT (2 * AI_MAX_DEPTH + 12)
#define TACTICAL_EXTENSION 6

/* 冲四点两格内必有己子。先从掩码挑一手，若未截断，普通候选
 * 生成器会把它排在首位，循环可直接跳过这手。 */
static Move first_four(const Board *board, Cell side)
{
    const uint64_t *mask = board->four_mask[color_index(side)];
    Move best = {-1, -1};
    int best_score = -1;
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = mask[w]; bits; bits &= bits - 1)
        {
            int i = w * 64 + __builtin_ctzll(bits);
            int score = 2 * pattern_priority(shape_at(board, i, side))
                      + pattern_priority(shape_at(board, i, opposite_color(side)));
            if (score <= best_score)
                continue;
            int r = i / GOBANG_SIZE, c = i % GOBANG_SIZE;
            if (side == CELL_BLACK && rules_forbidden_type_rule(board, r, c, active_rules))
                continue;
            best_score = score;
            best = (Move){r, c};
        }
    return best;
}

/* 子局面的哈希可以提前算出，让置换表读取与棋形更新重叠。 */
static uint64_t play_child(Board *board, Move move, Cell side, uint64_t hash, SearchUndo *undo)
{
    int color = color_index(side);
    hash ^= zobrist[color][move.row][move.col];
    tt_prefetch(hash ^ zobrist_side[1 - color]);
    search_play(board, move, side, undo);
    return hash;
}

/* 先浅搜排序靠后的着法，能提高下界时恢复完整深度复查。
 * 防守时只减靠后的单冲四反击，保留直接封堵和四三的深度。 */
static int late_reduction(const Board *board, Move move, Cell side,
                          int depth, int order, int defending)
{
    if (depth < 3 || order < 2)
        return 0;
    int i = move.row * GOBANG_SIZE + move.col;
    unsigned attack = shape_at(board, i, side);
    if (attack >= SHAPE_FOUR && board_win_count(board, side))
    {
        if (depth < 4 || order < 3 || attack % SHAPE_FOUR >= SHAPE_THREE)
            return 0;
        /* 胜点掩码也包含长连禁点，黑棋必须确有下一手成五的威胁。 */
        Move win;
        if (side == CELL_BLACK && active_rules == RULE_RENJU &&
            !find_winning_points(board, side, &win))
            return 0;
        return 1 + (depth >= 7 && order >= 5);
    }
    if (defending)
        return 0;
    unsigned defense = shape_at(board, i, opposite_color(side));
    if (attack < SHAPE_THREE && defense < 2 * SHAPE_THREE)
        return 1 + (depth >= 5 && order >= 4) + (depth >= 8 && order >= 7);
    if (depth >= 5 && order >= 4 && attack < 2 * SHAPE_THREE)
        return 1 + (depth >= 8 && order >= 7);
    return 0;
}

/* 已排除双方直接成五和白棋双胜点。冲四点与封堵点是同一条五格线的
 * 两个空位，从可能是黑棋禁手的封堵点反查唯一的白棋冲四点。 */
static int wins_by_forbidden_block(Board *board)
{
    const uint64_t *fours = board->four_mask[color_index(CELL_WHITE)];
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = fours[w]; bits; bits &= bits - 1)
        {
            int i = w * 64 + __builtin_ctzll(bits);
            unsigned shape = shape_at(board, i, CELL_BLACK);
            if (shape < 2 * SHAPE_FOUR && shape % SHAPE_FOUR < 2 * SHAPE_THREE)
                continue;
            for (int d = 0; d < 4; d++)
            {
                unsigned gaps = line_completions(board->windows[i][d], CELL_WHITE);
                if (!gaps)
                    continue;
                int step = __builtin_ctz(gaps) - 4;
                Move attack = {i / GOBANG_SIZE + step * DIRECTIONS[d][0],
                               i % GOBANG_SIZE + step * DIRECTIONS[d][1]};
                SearchUndo undo;
                ThreatInfo reply;
                search_play(board, attack, CELL_WHITE, &undo);
                scan_threats(board, CELL_BLACK, &reply);
                search_undo(board, attack, &undo);
                if (reply.opp_wins && !reply.legal_blocks)
                    return 1;
                break;
            }
        }
    return 0;
}

/* 叶节点可选择停在静态分。前两层还搜带有其他发展机会的冲四，
 * 更深处只跟进四三。发生搜索或截断时，按窗口保存分数边界。 */
static int search_forcing_fours(Board *board, Cell side, int depth, int alpha, int beta,
                                int ply, uint64_t hash, int *value, Move *best)
{
    int searched = 0;
    unsigned minimum = depth >= -1 ? 2 : SHAPE_THREE;
    const uint64_t *fours = board->four_mask[color_index(side)];
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = fours[w]; bits; bits &= bits - 1)
        {
            int i = w * 64 + __builtin_ctzll(bits);
            if (shape_at(board, i, side) % SHAPE_FOUR < minimum)
                continue;
            if (*value >= beta)
                return 1;
            Move move = {i / GOBANG_SIZE, i % GOBANG_SIZE};
            if (side == CELL_BLACK && rules_forbidden_type_rule(board, move.row, move.col, active_rules))
                continue;
            SearchUndo undo;
            uint64_t child = play_child(board, move, side, hash, &undo);
            int lower = *value > alpha ? *value : alpha;
            int score = -negamax(board, opposite_color(side), depth - 1, -beta, -lower,
                                 move, side, ply + 1, child);
            search_undo(board, move, &undo);
            if (ctx.stopped)
                return 0;
            searched = 1;
            if (score > *value)
            {
                *value = score;
                *best = move;
            }
        }
    return searched;
}

int negamax(Board *board, Cell side, int depth, int alpha, int beta,
            Move last_move, Cell last_color, int ply, uint64_t hash)
{
    /* 窗口忽略中心格，落子后仍可用它快速排除不成五的着法。 */
    if (last_move.row >= 0 &&
        shape_at(board, last_move.row * GOBANG_SIZE + last_move.col, last_color) >= SHAPE_FIVE &&
        rules_is_win_rule(board, last_move.row, last_move.col, last_color, active_rules))
    {
        return -(AI_WIN_SCORE - ply);
    }

    if (should_stop() || board_is_full(board))
        return 0;

    /* 成五或因无合法着而负，最快都在本方下一手。 */
    if (alpha >= AI_WIN_SCORE - ply - 1)
        return alpha;
    if (beta <= -AI_WIN_SCORE + ply + 1)
        return beta;

    uint64_t key = hash ^ zobrist_side[color_index(side)];
    Move tt_move;
    int tt_value = 0;

    /* 叶节点允许有限次防守和冲四，负深度同样区分置换表层次。 */
    int tt_depth = depth + TACTICAL_EXTENSION;
    if (tt_probe(key, tt_depth, alpha, beta, &tt_move, &tt_value))
    {
        return tt_value;
    }

    SearchUndo undo;
    ThreatInfo threats;
    scan_threats(board, side, &threats);

    if (threats.own_wins)
    {
        return AI_WIN_SCORE - ply - 1;
    }

    if (threats.opp_wins)
    {
        if (threats.opp_wins > 1 || !threats.legal_blocks)
        {
            return -AI_WIN_SCORE + ply + 2;
        }

        if (ply >= FORCED_PLY_LIMIT)
            return evaluate_board(board, side);
        Move block = threats.block_move;
        uint64_t child_hash = play_child(board, block, side, hash, &undo);

        int score = -negamax(board, opposite_color(side), depth,
                             -beta, -alpha, block, side, ply + 1, child_hash);

        search_undo(board, block, &undo);
        if (!ctx.stopped)
            tt_store_search(key, tt_depth, score, alpha, beta, block);
        return score;
    }

    Move fork;
    if (has_winning_fork(board, side, &fork) ||
        (side == CELL_WHITE && active_rules == RULE_RENJU && wins_by_forbidden_block(board)))
        return AI_WIN_SCORE - ply - 3;

    ScoredMove moves[GOBANG_CELLS];
    int count = collect_evasions(board, side, tt_move, moves);
    if (count == 0)
        return -AI_WIN_SCORE + ply + 4;
    int defending = count > 0;
    /* 最后三个空点继续搜到终局，避免将黑棋无合法着估为和棋。 */
    int extend = defending && depth > -TACTICAL_EXTENSION;
    if ((depth <= 0 && !extend && board->empty_count > 3) || ply >= FORCED_PLY_LIMIT)
    {
        int value = evaluate_board(board, side);
        Move move = {-1, -1};
        int tactical = !defending && depth > -TACTICAL_EXTENSION && ply < FORCED_PLY_LIMIT &&
                       search_forcing_fours(board, side, depth, alpha, beta, ply, hash, &value, &move);
        if (ctx.stopped)
            return 0;
        if (tactical)
            tt_store_search(key, tt_depth, value, alpha, beta, move);
        else
            tt_store(key, tt_depth, value, TT_EXACT, move);
        return value;
    }

    /* 窄窗只需判断这手能否越过下界。浅层即使把先手交给对方仍
     * 有明显优势时，按窗口上界截断。必防点、杀棋分和残局保留搜索。 */
    if (!defending && beta == alpha + 1)
    {
        if (depth > 0 && depth <= 4 && board->empty_count > 30 &&
            alpha > -AI_MATE_THRESHOLD && beta < AI_MATE_THRESHOLD &&
            -board->potential[color_index(opposite_color(side))] >= beta + 80 * depth)
            return beta;

        /* 置换表没有提供首选着时，先少搜一层。存表深度也要相应降低。 */
        if (depth >= 5 && tt_move.row < 0)
        {
            depth--;
            tt_depth--;
        }
    }
    int next_depth = depth > -TACTICAL_EXTENSION ? depth - 1 : depth;
    int alpha_orig = alpha;
    int best = -AI_INF;
    if (!defending && tt_move.row < 0)
        tt_move = first_four(board, side);
    Move best_move = tt_move;
    /* 首选着若直接截断，就不必再给其余候选打分排序。 */
    if (tt_move.row >= 0)
    {
        uint64_t child_hash = play_child(board, tt_move, side, hash, &undo);
        best = -negamax(board, opposite_color(side), next_depth, -beta, -alpha,
                        tt_move, side, ply + 1, child_hash);
        search_undo(board, tt_move, &undo);
        if (ctx.stopped)
            return 0;
        if (best >= beta)
        {
            ctx.cutoffs++;
            tt_store(key, tt_depth, best, TT_LOWER, tt_move);
            return best;
        }
        if (best > alpha)
            alpha = best;
    }

    /* 冲四较多时，能引出长杀的安静着可能排在第十几位。
     * 剩余深度足够时放宽候选，近叶节点按深度缩减。 */
    int width = depth >= 8 ? AI_NODE_CANDIDATES : 4 + (depth > 0 ? depth : 0);
    if (!defending)
        count = collect_quiet(board, side, tt_move, moves, width, 0);
    if (ctx.stopped)
        return 0;
    if (count == 0)
    {
        /* 无合法黑着与满盘和棋不同。若仅剩远处空点，不据此判负。 */
        Move legal;
        return side == CELL_BLACK && !rules_first_legal(board, side, active_rules, &legal)
             ? -AI_WIN_SCORE + ply + 1 : 0;
    }

    /* 两种候选生成器都会把已搜索的着法排在首位。 */
    for (int i = tt_move.row >= 0; i < count; i++)
    {
        Move move = moves[i].move;
        uint64_t child_hash = play_child(board, move, side, hash, &undo);

        int score;
        if (i == 0)
        {
            score = -negamax(board, opposite_color(side), next_depth,
                             -beta, -alpha, move, side, ply + 1, child_hash);
        }
        else
        {
            int reduce = late_reduction(board, move, side, depth, i, defending);
            score = -negamax(board, opposite_color(side), next_depth - reduce,
                             -alpha - 1, -alpha, move, side, ply + 1, child_hash);
            if (reduce && score > alpha)
            {
                score = -negamax(board, opposite_color(side), next_depth,
                                 -alpha - 1, -alpha, move, side, ply + 1, child_hash);
            }
            if (score > alpha && score < beta)
            {
                score = -negamax(board, opposite_color(side), next_depth,
                                 -beta, -alpha, move, side, ply + 1, child_hash);
            }
        }

        search_undo(board, move, &undo);

        if (ctx.stopped)
        {
            return 0;
        }

        if (score > best)
        {
            best = score;
            best_move = move;
        }
        if (best > alpha)
        {
            alpha = best;
        }
        if (alpha >= beta)
        {
            ctx.cutoffs++;
            break;
        }
        /* 常规候选全都失守时，再检查邻域内的其余合法防点。
         * 排序和提示着不变，扩展列表的前缀已经搜过。 */
        if (!defending && i + 1 == width && best <= -AI_MATE_THRESHOLD)
        {
            count = collect_quiet(board, side, tt_move, moves, GOBANG_CELLS, 0);
            if (ctx.stopped)
                return 0;
        }
    }

    tt_store_search(key, tt_depth, best, alpha_orig, beta, best_move);
    return best;
}

/* 其他线程提高下界时，撤回本次未完成的宽窗搜索，沿用已写入置换表的
 * 子局面重搜同一着。只有真正到时才放弃本轮迭代。 */
static int search_root_move(Board *board, Cell side, int depth, int *alpha,
                            Move move, uint64_t hash, _Atomic int *bound)
{
    ctx.root_bound = bound;
    int score;
    for (;;)
    {
        ctx.root_alpha = *alpha;
        score = -negamax(board, opposite_color(side), depth - 1,
                         -AI_INF, -ctx.root_alpha, move, side, 1, hash);
        if (!ctx.restart_root)
            break;
        ctx.restart_root = ctx.stopped = 0;
        if (time_is_up())
            break;
        *alpha = atomic_load_explicit(bound, memory_order_relaxed);
    }
    ctx.root_bound = NULL;
    return score;
}

int root_search_subset(Board *board, Cell side,
                       const ScoredMove *moves, int count,
                       int start, int stride, int depth,
                       Move preferred, _Atomic int *shared_alpha,
                       Move *best_move, int *best_score)
{
    if (start >= count)
    {
        return 0;
    }

    int order[GOBANG_CELLS];
    int order_count = 0;
    int preferred_index = -1;

    for (int i = start; i < count; i += stride)
    {
        order[order_count++] = i;
        if (moves[i].move.row == preferred.row &&
            moves[i].move.col == preferred.col)
        {
            preferred_index = order_count - 1;
        }
    }

    if (preferred_index > 0)
    {
        int tmp = order[0];
        order[0] = order[preferred_index];
        order[preferred_index] = tmp;
    }

    SearchUndo undo;
    uint64_t hash = compute_hash(board);
    int alpha = -AI_INF;
    int best = -AI_INF;
    Move chosen = {-1, -1};

    for (int k = 0; k < order_count; k++)
    {
        if (shared_alpha)
            alpha = atomic_load(shared_alpha);

        int i = order[k];
        Move move = moves[i].move;
        uint64_t child_hash = play_child(board, move, side, hash, &undo);

        int score;
        if (k == 0)
        {
            score = search_root_move(board, side, depth, &alpha, move, child_hash, shared_alpha);
        }
        else
        {
            /* 前八手和每个线程的首选着保持原深度。靠后的着法分两档
             * 浅搜，能提高下界时恢复完整深度，再决定是否开全窗。 */
            int reduce = depth < 6 ? 0 : (i >= 8) + (i >= 16);
            score = -negamax(board, opposite_color(side), depth - 1 - reduce,
                             -alpha - 1, -alpha, move, side, 1, child_hash);
            if (reduce && score > alpha)
                score = -negamax(board, opposite_color(side), depth - 1,
                                 -alpha - 1, -alpha, move, side, 1, child_hash);
            if (score > alpha)
            {
                /* 窄窗只给出下界。即使其他线程刚提高了下界，也要重搜。 */
                if (shared_alpha)
                    alpha = atomic_load(shared_alpha);
                score = search_root_move(board, side, depth, &alpha, move, child_hash, shared_alpha);
            }
        }

        search_undo(board, move, &undo);

        if (ctx.stopped)
        {
            /* 只采纳前面已完整搜出杀棋的候选，丢弃本手的中断分。 */
            if (best >= AI_MATE_THRESHOLD)
                break;
            return 0;
        }

        /* 未越过下界时只有上界，不能当作此手的实际得分。 */
        if (score > alpha)
        {
            best = score;
            chosen = move;
            alpha = score;
            if (shared_alpha != NULL)
            {
                int prev = atomic_load(shared_alpha);
                while (score > prev &&
                       !atomic_compare_exchange_weak(shared_alpha, &prev, score))
                {
                }
            }
        }
    }

    *best_move = chosen;
    *best_score = best;
    return 1;
}
