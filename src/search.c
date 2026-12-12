#include <stddef.h>
#include "ai_internal.h"

/* 强制封堵不消耗常规深度，限制额外延伸以控制连续反冲。 */
#define FORCED_PLY_LIMIT (AI_MAX_DEPTH + 12)
#define DEFENSE_EXTENSION 6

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

    /* 叶节点允许有限次活四防守，负深度同样区分置换表层次。 */
    int tt_depth = depth + DEFENSE_EXTENSION;
    if (tt_probe(key, tt_depth, alpha, beta, &tt_move, &tt_value))
    {
        return tt_value;
    }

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
        uint64_t move_key = zobrist[color_index(side)][block.row][block.col];
        search_set(board, block.row, block.col, side);
        hash ^= move_key;

        int score = -negamax(board, opposite_color(side), depth,
                             -beta, -alpha, block, side, ply + 1, hash);

        search_set(board, block.row, block.col, CELL_EMPTY);
        if (!ctx.stopped)
            tt_store_search(key, tt_depth, score, alpha, beta, block);
        return score;
    }

    Move fork;
    if (has_winning_fork(board, side, &fork))
        return AI_WIN_SCORE - ply - 3;

    ScoredMove moves[GOBANG_CELLS];
    int count = collect_evasions(board, side, tt_move, moves);
    if (count == 0)
        return -AI_WIN_SCORE + ply + 4;
    int defending = count > 0;
    /* 最后三个空点继续搜到终局，避免将黑棋无合法着估为和棋。 */
    int extend = defending && depth > -DEFENSE_EXTENSION;
    if ((depth <= 0 && !extend && board->empty_count > 3) || ply >= FORCED_PLY_LIMIT)
    {
        int value = evaluate_board(board, side);
        tt_store(key, tt_depth, value, TT_EXACT, (Move){-1, -1});
        return value;
    }

    int next_depth = depth > -DEFENSE_EXTENSION ? depth - 1 : depth;
    int alpha_orig = alpha;
    int best = -AI_INF;
    Move best_move = tt_move;
    /* A move saved from a shallower search can cut off the node before
     * scoring, sorting and checking every other candidate. */
    if (tt_move.row >= 0)
    {
        uint64_t child_hash = hash ^ zobrist[color_index(side)][tt_move.row][tt_move.col];
        search_set(board, tt_move.row, tt_move.col, side);
        best = -negamax(board, opposite_color(side), next_depth, -beta, -alpha,
                        tt_move, side, ply + 1, child_hash);
        search_set(board, tt_move.row, tt_move.col, CELL_EMPTY);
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

    if (!defending)
        count = collect_quiet(board, side, tt_move, moves, AI_NODE_CANDIDATES, 0);
    if (ctx.stopped)
        return 0;
    if (count == 0)
    {
        /* 无合法黑着与满盘和棋不同。若仅剩远处空点，不据此判负。 */
        Move legal;
        return side == CELL_BLACK && !rules_first_legal(board, side, active_rules, &legal)
             ? -AI_WIN_SCORE + ply + 1 : 0;
    }

    /* collect_quiet puts the legal transposition move first. */
    for (int i = tt_move.row >= 0; i < count; i++)
    {
        Move move = moves[i].move;
        uint64_t move_key = zobrist[color_index(side)][move.row][move.col];

        search_set(board, move.row, move.col, side);
        hash ^= move_key;

        int score;
        if (i == 0)
        {
            score = -negamax(board, opposite_color(side), next_depth,
                             -beta, -alpha, move, side, ply + 1, hash);
        }
        else
        {
            /* Late quiet moves only need a full-depth probe if they raise alpha. */
            int reduce = !defending && depth >= 4 && i >= 5 && moves[i].score < 10000 &&
                         board_win_count(board, side) == 0;
            score = -negamax(board, opposite_color(side), next_depth - reduce,
                             -alpha - 1, -alpha, move, side, ply + 1, hash);
            if (reduce && score > alpha)
            {
                score = -negamax(board, opposite_color(side), next_depth,
                                 -alpha - 1, -alpha, move, side, ply + 1, hash);
            }
            if (score > alpha && score < beta)
            {
                score = -negamax(board, opposite_color(side), next_depth,
                                 -beta, -alpha, move, side, ply + 1, hash);
            }
        }

        hash ^= move_key;
        search_set(board, move.row, move.col, CELL_EMPTY);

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
    }

    tt_store_search(key, tt_depth, best, alpha_orig, beta, best_move);
    return best;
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

    uint64_t hash = compute_hash(board);
    int alpha = (shared_alpha != NULL) ? atomic_load(shared_alpha) : -AI_INF;
    int best = -AI_INF;
    Move chosen = {-1, -1};

    for (int k = 0; k < order_count; k++)
    {
        if (shared_alpha != NULL)
        {
            int shared = atomic_load(shared_alpha);
            if (shared > alpha)
            {
                alpha = shared;
            }
        }

        int i = order[k];
        Move move = moves[i].move;
        uint64_t move_key = zobrist[color_index(side)][move.row][move.col];

        search_set(board, move.row, move.col, side);
        hash ^= move_key;

        int score;
        if (k == 0)
        {
            score = -negamax(board, opposite_color(side), depth - 1,
                             -AI_INF, -alpha, move, side, 1, hash);

        }
        else
        {
            score = -negamax(board, opposite_color(side), depth - 1,
                             -alpha - 1, -alpha, move, side, 1, hash);
            if (score > alpha)
            {
                score = -negamax(board, opposite_color(side), depth - 1,
                                 -AI_INF, -alpha, move, side, 1, hash);
            }
        }

        hash ^= move_key;
        search_set(board, move.row, move.col, CELL_EMPTY);

        if (ctx.stopped)
        {
            return 0;
        }

        /* A fail-low is an upper bound, possibly inherited from another
         * worker. Only the move which actually raises alpha owns its score. */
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
