#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "ai_internal.h"

/* 四路组相联。每组 64 字节，保留完整键，优先替换浅层边界。 */
#define TT_BUCKETS (1 << 17)
#define TT_WAYS 4
typedef struct
{
    uint64_t key;
    int value;
    uint8_t depth, flag, generation, move;
} TTEntry;

typedef struct
{
    TTEntry slots[TT_WAYS];
} Bucket;

static _Thread_local void *storage;
static _Thread_local Bucket *table;
static _Thread_local uint8_t generation;
uint64_t zobrist[2][GOBANG_SIZE][GOBANG_SIZE];
uint64_t zobrist_side[2];
static pthread_once_t zobrist_once = PTHREAD_ONCE_INIT;

static uint64_t next_key(uint64_t *state)
{
    uint64_t value = (*state += 0x9e3779b97f4a7c15ULL);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31);
}

static void init_zobrist(void)
{
    uint64_t state = 0x123456789abcdef0ULL;
    for (int color = 0; color < 2; color++)
        for (int row = 0; row < GOBANG_SIZE; row++)
            for (int col = 0; col < GOBANG_SIZE; col++)
                zobrist[color][row][col] = next_key(&state);
    for (int i = 0; i < 2; i++)
        zobrist_side[i] = next_key(&state);
}

void tt_begin(void)
{
    pthread_once(&zobrist_once, init_zobrist);

    if (!table)
    {
        /* 每组恰好占一条 64 字节缓存行，避免一次探测跨两行。 */
        storage = calloc(TT_BUCKETS + 1, sizeof *table);
        if (storage)
            table = (Bucket *)(((uintptr_t)storage + 63) & ~(uintptr_t)63);
    }
    if (++generation == 0)
    {
        if (table)
            memset(table, 0, TT_BUCKETS * sizeof *table);
        generation = 1;
    }
}

void tt_release(void)
{
    free(storage);
    storage = NULL;
    table = NULL;
}

uint64_t compute_hash(const Board *board)
{
    uint64_t hash = 0;

    for (int row = 0; row < GOBANG_SIZE; row++)
    {
        for (int col = 0; col < GOBANG_SIZE; col++)
        {
            Cell cell = board_get(board, row, col);
            if (cell != CELL_EMPTY)
            {
                hash ^= zobrist[color_index(cell)][row][col];
            }
        }
    }

    return hash;
}

void tt_prefetch(uint64_t key)
{
    if (table)
        __builtin_prefetch(&table[key % TT_BUCKETS], 0, 1);
}

int tt_probe(uint64_t key, int depth, int alpha, int beta,
             Move *best_move, int *value)
{
    *best_move = (Move){-1, -1};
    if (!table)
        return 0;
    TTEntry *entry = table[key % TT_BUCKETS].slots;
    int i = 0;
    while (i < TT_WAYS && (entry[i].generation != generation || entry[i].key != key))
        i++;
    if (i == TT_WAYS)
        return 0;
    entry += i;
    ctx.tt_hits++;
    if (entry->move != UINT8_MAX)
        *best_move = (Move){entry->move / GOBANG_SIZE, entry->move % GOBANG_SIZE};
    if (entry->depth < depth)
    {
        return 0;
    }

    if (entry->flag == TT_EXACT ||
        (entry->flag == TT_LOWER && entry->value >= beta) ||
        (entry->flag == TT_UPPER && entry->value <= alpha))
    {
        *value = entry->value;
        return 1;
    }

    return 0;
}

void tt_store(uint64_t key, int depth, int value, TTFlag flag, Move best_move)
{
    /* Within one generation each ply adds exactly one stone, so a position
     * always has the same distance from this root, including mate scores. */
    if (!table)
        return;
    TTEntry *slots = table[key % TT_BUCKETS].slots;
    TTEntry *victim = slots;
    for (int i = 0; i < TT_WAYS; i++)
    {
        TTEntry *slot = &slots[i];
        if (slot->generation != generation || slot->key == key)
        {
            victim = slot;
            break;
        }
        if (slot->depth + (slot->flag == TT_EXACT) <
            victim->depth + (victim->flag == TT_EXACT))
            victim = slot;
    }
    if (victim->generation == generation && victim->depth > depth)
        return;
    int index = best_move.row < 0 ? UINT8_MAX : best_move.row * GOBANG_SIZE + best_move.col;
    *victim = (TTEntry){key, value, depth, flag, generation, index};
}

void tt_store_search(uint64_t key, int depth, int score, int alpha, int beta, Move move)
{
    TTFlag flag = TT_EXACT;
    if (score <= alpha)
        flag = TT_UPPER;
    else if (score >= beta)
        flag = TT_LOWER;
    tt_store(key, depth, score, flag, move);
}
