#ifndef GOBANG_AI_INTERNAL_H
#define GOBANG_AI_INTERNAL_H

#include <stdatomic.h>
#include "ai.h"
#include "board.h"
#include "rules.h"
#include "patterns.h"

#define AI_WIN_SCORE 100000000
#define AI_MATE_THRESHOLD (AI_WIN_SCORE - 1024)
#define AI_INF 1000000000

#ifdef GOBANG_DISABLE_DEEP
#define AI_ROOT_DEEP 0
#else
#define AI_ROOT_DEEP 1
#endif

#ifndef GOBANG_ABLATE_DEFENSE
#define AI_USE_DEFENSE 1
#else
#define AI_USE_DEFENSE 0
#endif

#define AI_ROOT_CANDIDATES 32
#define AI_DEFENSE_CANDIDATES 48
#define AI_NODE_CANDIDATES 18
#define AI_VCT_MAX_DEPTH 12

typedef enum
{
    TT_EXACT = 0,
    TT_LOWER,
    TT_UPPER
} TTFlag;

typedef struct
{
    Move move;
    int score;
} ScoredMove;

typedef struct
{
    int own_wins;
    int opp_wins;
    int legal_blocks;
    Move own_win_move;
    Move block_move;
} ThreatInfo;

typedef struct
{
    double start_ms;
    double deadline_ms;
    int stopped;
    int timed_out;
    AiStopReason stop_reason;
    unsigned long long nodes;
    unsigned long long tt_hits;
    unsigned long long cutoffs;
    int completed_depth;
    _Atomic int *root_bound;
    int root_alpha, restart_root;
#ifdef GOBANG_CUDA
    const struct MoveHints *hints;
#endif
} SearchContext;

typedef struct
{
    Move move;
    int score;
    int depth;
    int stable;
} Iteration;

/* 共享的只读 Zobrist 键由 pthread_once 初始化。每个搜索线程
 * 拥有独立的规则、统计和置换表，根节点仅共享 alpha 下界。 */
extern _Thread_local SearchContext ctx;
extern _Thread_local RuleSet active_rules;
extern uint64_t zobrist[2][GOBANG_SIZE][GOBANG_SIZE];
extern uint64_t zobrist_side[2];

static inline int color_index(Cell color)
{
    return (color == CELL_BLACK) ? 0 : 1;
}

#ifdef GOBANG_CUDA
void preview_prepare(const Board *board, Cell side, const ScoredMove *roots, int count);
const int *preview_policy(const Board *board, Cell side);
void preview_release(void);
#endif

/* transposition.c */
void tt_begin(void);
void tt_release(void);
void tt_prefetch(uint64_t key);
uint64_t compute_hash(const Board *board);
int tt_probe(uint64_t key, int depth, int alpha, int beta,
             Move *best_move, int *value);
void tt_store(uint64_t key, int depth, int value, TTFlag flag, Move best_move);
void tt_store_search(uint64_t key, int depth, int score, int alpha, int beta, Move move);

/* time_control.c */
double now_ms(void);
int time_is_up(void);
int should_stop(void);
int next_iteration_depth(int depth);
void begin_search(double start_ms, int hard_ms, int soft_ms);
void select_time_budget(const Board *board, const AiConfig *config,
                        int *soft_out, int *hard_out);

/* evaluate.c */
int point_score(const Board *board, int row, int col, Cell color);
int point_score_deep(const Board *board, int row, int col, Cell color);
int evaluate_board(const Board *board, Cell side);

/* movegen.c */
void scan_threats(const Board *board, Cell side, ThreatInfo *info);
int collect_quiet(const Board *board, Cell side, Move preferred,
                  ScoredMove *out, int limit, int deep);
int find_winning_points(const Board *board, Cell color, Move *first);
int fork_targets(const Board *board, int index, Cell side, int targets[2]);
int has_winning_fork(const Board *board, Cell side, Move *move);

/* search.c */
int negamax(Board *board, Cell side, int depth, int alpha, int beta,
            Move last_move, Cell last_color, int ply, uint64_t hash);
int root_search_subset(Board *board, Cell side,
                       const ScoredMove *moves, int count,
                       int start, int stride, int depth,
                       Move preferred, _Atomic int *shared_alpha,
                       Move *best_move, int *best_score);

/* vcf.c */
int collect_root_moves(Board *board, Cell side, int soft_ms, ScoredMove moves[GOBANG_CELLS]);
int vcf_search(Board *board, Cell side, int budget, Move *move);

/* vct.c */
int vct_search(Board *board, Cell side, int max_depth, double deadline, Move *move);

/* defense.c */
/* 无可收窄的双胜点威胁返回 -1，否则写出所有可能的防守和反冲。 */
int collect_evasions(const Board *board, Cell side, Move preferred, ScoredMove moves[GOBANG_CELLS]);
int try_extended_defense(Board *board, Cell side, Move *defense);

/* parallel.c */
void search_parallel(const Board *board, Cell side, const AiConfig *config,
                     const ScoredMove *roots, int count, Iteration *result);

/* ai.c */
int finish_iteration(Iteration *result, Move move, int score, int depth);

#endif
