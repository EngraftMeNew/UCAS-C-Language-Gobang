#include <stdlib.h>
#include <string.h>
#include "book.h"
#include "ai_internal.h"

_Thread_local RuleSet active_rules;

AiConfig ai_default_config(void)
{
    return (AiConfig){
        .time_ms = AI_DEFAULT_TIME_MS, .max_depth = AI_MAX_DEPTH,
        .rules = RULE_RENJU, .threads = 8, .soft_move_ms = AI_DEFAULT_SOFT_MS,
        .min_move_ms = 500, .use_book = 1
    };
}

int finish_iteration(Iteration *result, Move move, int score, int depth)
{
    int same = move.row == result->move.row && move.col == result->move.col;
    int stable = same && result->depth ? result->stable + 1 : 0;
    int delta = abs(score - result->score);
    *result = (Iteration){move, score, depth, stable};

    if (abs(score) >= AI_MATE_THRESHOLD)
        ctx.stop_reason = AI_STOP_MATE;
    else if (depth >= 20 && stable >= 4 && delta < 50)
        ctx.stop_reason = AI_STOP_STABLE;
    return ctx.stop_reason != AI_STOP_NONE;
}

static void search_serial(Board *board, Cell side, int max_depth,
                          ScoredMove *roots, int count, Iteration *result)
{
    for (int depth = 2; depth <= max_depth && !time_is_up(); depth = next_iteration_depth(depth))
    {
        /* Preserve the ordering of the remaining moves across iterations. */
        for (int i = 1; i < count; i++)
        {
            if (roots[i].move.row == result->move.row && roots[i].move.col == result->move.col)
            {
                ScoredMove first = roots[i];
                memmove(roots + 1, roots, i * sizeof(*roots));
                roots[0] = first;
                break;
            }
        }
        Move move;
        int score;
        if (!root_search_subset(board, side, roots, count, 0, 1, depth,
                                result->move, NULL, &move, &score))
            break;
        if (finish_iteration(result, move, score, depth))
            break;
    }
}

static int search_position(Board *board, Cell side, const AiConfig *config,
                           int budget, Move *move)
{
    ThreatInfo threats;
    scan_threats(board, side, &threats);
    if (threats.own_wins || threats.opp_wins)
    {
        ctx.stop_reason = AI_STOP_FORCED;
        if (threats.own_wins)
            *move = threats.own_win_move;
        else if (threats.legal_blocks == 1)
            *move = threats.block_move;
        else
            return rules_first_legal(board, side, active_rules, move);
        return 1;
    }

    if (AI_USE_DEFENSE && budget > 0 && !ctx.stopped)
    {
        if (vcf_search(board, side, budget, move) == 1 ||
            (budget >= 500 && vct_search(board, side, AI_VCT_MAX_DEPTH,
                                         now_ms() + budget / 20.0, move) == 1))
        {
            ctx.completed_depth = 1;
            ctx.stop_reason = AI_STOP_MATE;
            return 1;
        }
        if (config->extended_defense && try_extended_defense(board, side, move))
        {
            ctx.completed_depth = 1;
            return 1;
        }
    }

    ScoredMove roots[GOBANG_CELLS];
    int count = collect_root_moves(board, side, budget, roots);
    if (!count || ctx.stopped)
        return rules_first_legal(board, side, active_rules, move);

#ifdef GOBANG_CUDA
    if (budget >= 3000)
        preview_prepare(board, side, roots, count);
#endif
    Iteration result = {.move = roots[0].move, .score = -AI_INF};
    if (config->threads > 1 && count > 1)
        search_parallel(board, side, config, roots, count, &result);
    /* 线程资源不足、预算很短时继续走串行路径，沿用原截止时间。 */
    if (result.depth == 0 && !ctx.timed_out && count > 1)
        search_serial(board, side, config->max_depth, roots, count, &result);
#ifdef GOBANG_CUDA
    preview_release();
#endif
    ctx.completed_depth = result.depth;
    *move = result.move;
    return 1;
}

int ai_choose_move_ex(const Board *board, Cell side, const AiConfig *config,
                      Move *move, AiSearchStats *stats)
{
    double start = now_ms();
    AiConfig cfg = config ? *config : ai_default_config();
    if (cfg.time_ms > AI_DEFAULT_TIME_MS) cfg.time_ms = AI_DEFAULT_TIME_MS;
    if (cfg.max_depth < 2) cfg.max_depth = 2;
    if (cfg.max_depth > AI_MAX_DEPTH) cfg.max_depth = AI_MAX_DEPTH;
    if (cfg.rules != RULE_FREESTYLE) cfg.rules = RULE_RENJU;
    if (cfg.threads < 1 || cfg.time_ms <= 0) cfg.threads = 1;
    if (cfg.threads > AI_MAX_THREADS) cfg.threads = AI_MAX_THREADS;
    active_rules = cfg.rules;

    AiSearchStats out = {.threads = cfg.threads};
    int found = 1;
    if (!board_has_color_stone(board, side) && !board_win_count(board, opposite_color(side)) &&
        board_is_empty(board, GOBANG_CENTER, GOBANG_CENTER))
    {
        *move = (Move){GOBANG_CENTER, GOBANG_CENTER};
        out.stop_reason = AI_STOP_FORCED;
    }
    else if (cfg.use_book && book_lookup(board, side, cfg.rules, move))
    {
        out.book_hit = 1;
        out.stop_reason = AI_STOP_BOOK;
    }
    else
    {
        Board work = *board;
        select_time_budget(board, &cfg, &out.soft_budget_ms, &out.hard_budget_ms);
        begin_search(start, out.hard_budget_ms, out.soft_budget_ms);
        found = search_position(&work, side, &cfg, out.soft_budget_ms, move);
        out.nodes = ctx.nodes;
        out.tt_hits = ctx.tt_hits;
        out.cutoffs = ctx.cutoffs;
        out.depth = ctx.completed_depth;
        out.timed_out = ctx.timed_out;
        out.stop_reason = found ? ctx.stop_reason : AI_STOP_NO_MOVE;
        if (out.timed_out && out.stop_reason == AI_STOP_NONE)
            out.stop_reason = AI_STOP_SOFT_TIME;
    }
    if (stats)
    {
        out.elapsed_ms = now_ms() - start;
        out.nps = out.elapsed_ms > 0 ? out.nodes * 1000.0 / out.elapsed_ms : 0;
        *stats = out;
    }
    return found;
}

int ai_choose_move_timed(const Board *board, Cell ai_color, int time_ms,
                         Move *move, AiSearchStats *stats)
{
    AiConfig config = {.time_ms = time_ms, .max_depth = AI_MAX_DEPTH, .threads = 1};
    return ai_choose_move_ex(board, ai_color, &config, move, stats);
}

int ai_choose_move_depth(const Board *board, Cell ai_color, int depth,
                         Move *move, AiSearchStats *stats)
{
    AiConfig config = {.max_depth = depth, .threads = 1};
    return ai_choose_move_ex(board, ai_color, &config, move, stats);
}

int ai_choose_move(const Board *board, Cell ai_color, Move *move)
{
    AiConfig config = ai_default_config();
    return ai_choose_move_ex(board, ai_color, &config, move, NULL);
}
