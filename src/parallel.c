#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <string.h>
#include "ai_internal.h"

typedef struct
{
    const Board *board;
#ifdef GOBANG_CUDA
    const struct MoveHints *hints;
#endif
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
#ifdef GOBANG_CUDA
    ctx.hints = job->hints;
#endif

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
#ifdef GOBANG_CUDA
        jobs[i].hints = ctx.hints;
#endif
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
    /* 从第八层起，利用上一轮分数缩小各线程首着的搜索范围。 */
    enum { INITIAL_MARGIN = 200, WIDE_MARGIN = 600 };
    int margin = 0;
    for (int depth = 2; depth <= config->max_depth; )
    {
        shared_depth = depth;
        atomic_store(&shared_alpha, margin ? result->score - margin : -AI_INF);
        pthread_barrier_wait(&barrier);
        pthread_barrier_wait(&barrier);

        int all_ok = 1;
        WorkerJob *best = NULL;
        for (int i = 0; i < worker_count; i++)
        {
            if (!jobs[i].ok)
            {
                all_ok = 0;
                continue;
            }
            if (best == NULL || jobs[i].best_score > best->best_score)
            {
                best = &jobs[i];
            }
        }

        /* 尚未搜完其他候选时，只有已经搜出杀棋的着法可直接采用。 */
        if (!best || (!all_ok && best->best_score < AI_MATE_THRESHOLD))
        {
            break;
        }

        /* 全部低于或等于试探下界时，仍未确定最佳着。先放宽一次，
         * 再取消下界。重搜同一深度时沿用置换表和各线程的首选着。 */
        if (best->best_score == -AI_INF)
        {
            if (!margin)
                break;
            margin = margin == INITIAL_MARGIN ? WIDE_MARGIN : 0;
            continue;
        }
        if (finish_iteration(result, best->best_move, best->best_score, depth))
            break;
        depth = next_iteration_depth(depth);
        margin = depth >= 8 ? INITIAL_MARGIN : 0;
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
