#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <string.h>
#include "ai_internal.h"

typedef struct
{
    const Board *board;
    const ScoredMove *roots;
    int root_count;
    int start;
    int stride;
    Cell color;
    RuleSet rules;
    double start_ms, deadline_ms;
    pthread_mutex_t *launch;
    pthread_barrier_t *barrier;
    int *shared_depth;
    int *stop;
    _Atomic int *shared_alpha;
    Move best_move;
    int best_score;
    int ok;
    unsigned long long nodes;
    unsigned long long tt_hits;
    unsigned long long cutoffs;
    int timed_out;
} WorkerJob;

static void *parallel_worker_main(void *arg)
{
    WorkerJob *job = (WorkerJob *)arg;

    active_rules = job->rules;
    pthread_mutex_lock(job->launch);
    int cancelled = *job->stop;
    pthread_mutex_unlock(job->launch);
    if (cancelled)
        return NULL;
    begin_search(job->start_ms, 0, 0);
    ctx.deadline_ms = job->deadline_ms;

    Board board = *job->board;
    Move preferred = {-1, -1};

    for (;;)
    {
        pthread_barrier_wait(job->barrier);

        if (*(job->stop))
        {
            break;
        }

        int depth = *(job->shared_depth);
        Move iter = {-1, -1};
        int score = 0;
        int ok = 0;

        if (!ctx.stopped && !time_is_up())
        {
            ok = root_search_subset(&board, job->color, job->roots,
                                    job->root_count, job->start, job->stride,
                                    depth, preferred, job->shared_alpha,
                                    &iter, &score);
        }
        if (ctx.stopped)
        {
            ok = 0;
        }

        job->ok = ok;
        if (ok)
        {
            job->best_move = iter;
            job->best_score = score;
            if (iter.row >= 0)
                preferred = iter;
        }

        pthread_barrier_wait(job->barrier);
    }

    job->nodes = ctx.nodes;
    job->tt_hits = ctx.tt_hits;
    job->cutoffs = ctx.cutoffs;
    job->timed_out = ctx.timed_out;

    tt_release();
    return NULL;
}

void search_parallel(const Board *board, Cell side, const AiConfig *config,
                     const ScoredMove *roots, int count, Iteration *result)
{
    int worker_count = config->threads < count ? config->threads : count;
    if (worker_count <= 1 || ctx.deadline_ms - now_ms() < 50)
        return;
    pthread_barrier_t barrier;
    if (pthread_barrier_init(&barrier, NULL, (unsigned)worker_count + 1) != 0)
        return;

    pthread_mutex_t launch = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&launch);
    WorkerJob jobs[AI_MAX_THREADS];
    pthread_t tids[AI_MAX_THREADS];
    int shared_depth = 0;
    int stop = 0;
    _Atomic int shared_alpha = -AI_INF;

    for (int i = 0; i < worker_count; i++)
    {
        memset(&jobs[i], 0, sizeof jobs[i]);
        jobs[i].board = board;
        jobs[i].roots = roots;
        jobs[i].root_count = count;
        jobs[i].start = i;
        jobs[i].stride = worker_count;
        jobs[i].color = side;
        jobs[i].rules = active_rules;
        jobs[i].start_ms = ctx.start_ms;
        jobs[i].deadline_ms = ctx.deadline_ms;
        jobs[i].launch = &launch;
        jobs[i].barrier = &barrier;
        jobs[i].shared_depth = &shared_depth;
        jobs[i].stop = &stop;
        jobs[i].shared_alpha = &shared_alpha;
        jobs[i].best_move = (Move){-1, -1};
        jobs[i].best_score = -AI_INF;

        if (pthread_create(&tids[i], NULL, parallel_worker_main, &jobs[i]) != 0)
        {
            /* 让已启动的线程在进入屏障前退出，由主线程接管。 */
            stop = 1;
            pthread_mutex_unlock(&launch);
            for (int j = 0; j < i; j++)
            {
                pthread_join(tids[j], NULL);
            }
            pthread_mutex_destroy(&launch);
            pthread_barrier_destroy(&barrier);
            return;
        }
    }
    pthread_mutex_unlock(&launch);
    int alpha_seed = -AI_INF;
    for (int depth = 2; depth <= config->max_depth; )
    {
        shared_depth = depth;
        atomic_store(&shared_alpha, alpha_seed);
        pthread_barrier_wait(&barrier);
        pthread_barrier_wait(&barrier);

        int all_ok = 1;
        WorkerJob *best = NULL;
        for (int i = 0; i < worker_count; i++)
        {
            if (!jobs[i].ok)
            {
                all_ok = 0;
                break;
            }
            if (best == NULL || jobs[i].best_score > best->best_score)
            {
                best = &jobs[i];
            }
        }

        if (!all_ok || best == NULL)
        {
            break;
        }

        /* 所有线程均未突破试探下界时，当前深度没有精确根分。
         * 取消下界后重搜同一深度，保留各线程的置换表和上一轮首选着。 */
        if (best->best_score == -AI_INF)
        {
            if (alpha_seed == -AI_INF)
                break;
            alpha_seed = -AI_INF;
            continue;
        }
        if (finish_iteration(result, best->best_move, best->best_score, depth))
            break;
        /* 从第八层起，用上轮分数减少各线程首着的全窗口搜索。 */
        alpha_seed = depth >= 6 ? result->score - 200 : -AI_INF;
        depth += 2;
        if (now_ms() + 30.0 >= ctx.deadline_ms)
        {
            ctx.stop_reason = AI_STOP_SOFT_TIME;
            break;
        }
    }

    stop = 1;
    pthread_barrier_wait(&barrier);
    for (int i = 0; i < worker_count; i++)
    {
        pthread_join(tids[i], NULL);
    }
    pthread_barrier_destroy(&barrier);
    pthread_mutex_destroy(&launch);
    for (int i = 0; i < worker_count; i++)
    {
        ctx.nodes += jobs[i].nodes;
        ctx.tt_hits += jobs[i].tt_hits;
        ctx.cutoffs += jobs[i].cutoffs;
        ctx.timed_out |= jobs[i].timed_out;
    }
}
