#ifdef GOBANG_CUDA
#define _GNU_SOURCE
#include <pthread.h>
#include <string.h>
#include <time.h>
#include "ai_internal.h"
#include "preview.h"

/* 预选表只在本手主搜索期间共享。每个槽存编号加一，零表示空槽。 */
#define SLOTS 16384
_Static_assert(PREVIEW_CAPACITY < SLOTS && SLOTS <= UINT16_MAX, "preview capacity");

typedef struct MoveHints
{
    uint64_t key[PREVIEW_CAPACITY];
    uint16_t slot[SLOTS];
    int prior[PREVIEW_CAPACITY][GOBANG_CELLS];
    int count, empty_count;
} MoveHints;

static struct
{
    Board board;
    Cell side;
    Move roots[PREVIEW_ROOTS];
    int count;
    MoveHints hints;
    PreviewPosition inputs[PREVIEW_CAPACITY];
} batch;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ready = PTHREAD_COND_INITIALIZER;
static int busy, waiting, done, success;

static int find_slot(const MoveHints *hints, uint64_t key)
{
    int i = key % SLOTS;
    while (hints->slot[i] && hints->key[hints->slot[i]-1] != key)
        i = (i + 1) % SLOTS;
    return i;
}

const int *preview_policy(const Board *board, Cell side)
{
    const MoveHints *hints = ctx.hints;
    if (!hints || board->empty_count < hints->empty_count - 3)
        return NULL;
    uint64_t key = compute_hash(board) ^ zobrist_side[color_index(side)];
    int entry = hints->slot[find_slot(hints, key)];
    return entry ? hints->prior[entry-1] : NULL;
}

/* 与主搜索一样先处理成五和强制封堵。仅普通着法需要网络排序。 */
static void collect_positions(Board *board, Cell side, int ply, uint64_t hash)
{
    if (board_is_full(board))
        return;
    ThreatInfo threats;
    Move fork;
    scan_threats(board, side, &threats);
    if (threats.own_wins || threats.opp_wins > 1 ||
        (threats.opp_wins && !threats.legal_blocks) ||
        (!threats.opp_wins && has_winning_fork(board, side, &fork)))
        return;

    int width = ply == 1 ? PREVIEW_REPLIES : PREVIEW_CONTINUATIONS;
    ScoredMove moves[GOBANG_CELLS];
    Move none = {-1, -1};
    int count;
    if (threats.opp_wins)
    {
        count = 1;
        moves[0].move = threats.block_move;
    }
    else
    {
        count = collect_evasions(board, side, none, moves);
        if (count < 0)
        {
            MoveHints *hints = &batch.hints;
            uint64_t key = hash ^ zobrist_side[color_index(side)];
            int slot = find_slot(hints, key);
            if (hints->slot[slot])
                return;
            int index = hints->count++;
            hints->key[index] = key;
            hints->slot[slot] = index + 1;
            preview_encode(board, side, &batch.inputs[index]);
            if (ply < 3)
                count = collect_quiet(board, side, none, moves, width, 0);
        }
    }
    if (ply == 3)
        return;
    for (int i = 0; i < count && i < width; i++)
    {
        SearchUndo undo;
        Move m = moves[i].move;
        search_play(board, m, side, &undo);
        uint64_t child = hash ^ zobrist[color_index(side)][m.row][m.col];
        collect_positions(board, opposite_color(side), ply + 1, child);
        search_undo(board, m, &undo);
    }
}

static int rank_replies(void)
{
    Board *board = &batch.board;
    Cell side = batch.side;
    MoveHints *hints = &batch.hints;
    memset(hints->slot, 0, sizeof hints->slot);
    hints->count = 0;
    hints->empty_count = board->empty_count;
    uint64_t hash = compute_hash(board);
    for (int i = 0; i < batch.count; i++)
    {
        if (time_is_up())
            return 0;
        SearchUndo undo;
        Move m = batch.roots[i];
        search_play(board, m, side, &undo);
        uint64_t child = hash ^ zobrist[color_index(side)][m.row][m.col];
        collect_positions(board, opposite_color(side), 1, child);
        search_undo(board, m, &undo);
    }
    return hints->count && !time_is_up() && preview_infer(batch.inputs, hints->count, hints->prior);
}

/* 初始化可能阻塞。工作线程只访问副本，主线程放弃等待后也能安全结束。 */
static void *worker(void *unused)
{
    (void)unused;
    active_rules = RULE_RENJU;
    ctx.deadline_ms = now_ms() + 800;
    int ok = preview_start() && rank_replies();
    pthread_mutex_lock(&lock);
    done = 1;
    success = ok;
    if (waiting)
        pthread_cond_signal(&ready);
    else
        busy = 0;
    pthread_mutex_unlock(&lock);
    return NULL;
}

void preview_prepare(const Board *board, Cell side, const ScoredMove *roots, int count)
{
    if (count < 2 || count > PREVIEW_ROOTS || active_rules != RULE_RENJU ||
        ctx.deadline_ms - now_ms() < 2000 || pthread_mutex_trylock(&lock) != 0)
        return;
    if (busy)
    {
        pthread_mutex_unlock(&lock);
        return;
    }
    batch.board = *board;
    batch.side = side;
    batch.count = count;
    for (int i = 0; i < count; i++)
        batch.roots[i] = roots[i].move;

    pthread_t tid;
    struct timespec until;
    clock_gettime(CLOCK_MONOTONIC, &until);
    until.tv_sec++;
    done = 0;
    if (pthread_create(&tid, NULL, worker, NULL) == 0)
    {
        pthread_detach(tid);
        waiting = busy = 1;
        while (!done)
            if (pthread_cond_clockwait(&ready, &lock, CLOCK_MONOTONIC, &until) != 0)
                break;
        waiting = 0;
        if (done && success)
            ctx.hints = &batch.hints;
        else if (done)
            busy = 0;
    }
    pthread_mutex_unlock(&lock);
}

/* 所有 CPU 搜索线程汇合后才能复用这一手的表。 */
void preview_release(void)
{
    if (!ctx.hints)
        return;
    ctx.hints = NULL;
    pthread_mutex_lock(&lock);
    busy = 0;
    pthread_mutex_unlock(&lock);
}
#endif
