#define _POSIX_C_SOURCE 200809L
#include <string.h>
#include <time.h>
#include "ai_internal.h"

_Thread_local SearchContext ctx;

double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

int time_is_up(void)
{
    if (ctx.stopped)
    {
        return 1;
    }
    if (now_ms() >= ctx.deadline_ms)
    {
        ctx.stopped = 1;
        ctx.timed_out = 1;
        ctx.stop_reason = AI_STOP_SOFT_TIME;
        return 1;
    }
    return 0;
}

int should_stop(void)
{
    ctx.nodes++;
    if ((ctx.nodes & 1023ULL) == 0)
    {
        if (time_is_up())
            return 1;
        if (ctx.root_bound && atomic_load_explicit(ctx.root_bound, memory_order_relaxed) > ctx.root_alpha)
            ctx.restart_root = ctx.stopped = 1;
    }
    return ctx.stopped;
}

/* 前几轮每次加两层。用掉八分之一预算后改为逐层加深，
 * 让截止前最后一次完整搜索尽量接近能达到的深度。 */
int next_iteration_depth(int depth)
{
    double budget = ctx.deadline_ms - ctx.start_ms;
    if (depth >= 6 && now_ms() - ctx.start_ms > budget / 8)
        return depth + 1;
    return depth + 2;
}

void begin_search(double start_ms, int hard_ms, int soft_ms)
{
    tt_begin();
    memset(&ctx, 0, sizeof ctx);
    ctx.start_ms = start_ms;
    ctx.stop_reason = AI_STOP_NONE;

    int budget = (hard_ms > 0) ? hard_ms : 0;
    if (budget > 0 && soft_ms > 0 && soft_ms < budget)
    {
        budget = soft_ms;
    }

    if (budget > 0)
    {
        /* 为线程汇合、释放置换表和协议输出留出时间。 */
        int safety = budget >= 1500 ? 150 : budget > 200 ? budget / 10 : 20;
        ctx.deadline_ms = ctx.start_ms + (double)(budget - safety);
    }
    else
    {
        ctx.deadline_ms = 1.0e18;
    }
}

/* 默认允许每手使用完整单步预算，比赛总时限和用户指定的
 * 软时限优先。不因局面处于开局或残局而缩减搜索。 */
void select_time_budget(const Board *board, const AiConfig *config,
                        int *soft_out, int *hard_out)
{
    int hard = config->time_ms > 0 ? config->time_ms : 0;
    int soft = config->soft_move_ms > 0 ? config->soft_move_ms : hard;
    int min_ms = config->min_move_ms > 0 ? config->min_move_ms : 500;
    if (min_ms > soft)
        min_ms = soft;

    if (config->target_game_ms > 0)
    {
        int remaining = config->target_game_ms - config->elapsed_game_ms;
        int stones = board_count_color(board, CELL_BLACK) + board_count_color(board, CELL_WHITE);
        int moves_left = (GOBANG_CELLS - stones + 1) / 2;
        if (moves_left < 10)
        {
            moves_left = 10;
        }
        if (remaining < hard)
            hard = remaining > 0 ? remaining : 1;
        int target = remaining / moves_left;
        if (target < soft)
            soft = target;
    }
    if (soft < min_ms)
    {
        soft = min_ms;
    }
    if (soft > hard)
    {
        soft = hard;
    }

    *soft_out = soft;
    *hard_out = hard;
}
