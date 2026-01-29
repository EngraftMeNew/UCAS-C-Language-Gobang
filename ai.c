
#include "head.h"
#include "movegen.h"
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

static const int MAX_THINK_MS = 15000;

static inline long long now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static inline double ns_to_ms(long long ns)
{
    return (double)ns / 1000000.0;
}

#define TICK(var) long long var = now_ns()
#define TOCK(var) (now_ns() - (var))

static const int INF_SCORE = 1000000000;

// 参数调优。

enum
{
    STALEMATE_WINDOW = 6,
};
// 僵持回合
// static const int STALEMATE_WINDOW = 6;
static const int STALEMATE_EPS = 12000;        // 阈值
static const int STALEMATE_JITTER = 2000;      // 如果僵持住，加一些随机扰动
static const int STALEMATE_DENSE_BONUS = 2000; // 僵持时倾向下在更“密集”的地方给一点奖励，促使局面产生冲突而不是远处乱飘。

// 局部性评分
static const int LOCAL_OWN_WEIGHT = 1500;       // 某半径内己方越多，越有价值
static const int LOCAL_ALL_WEIGHT = 200;        // 双方越多，越有价值
static const int LOCAL_ISOLATED_PENALTY = 4000; // 孤立点，惩罚

// 方向停滞惩罚
static const int DIR_STAG_LIMIT = 3;      // 超过这个次数，开始惩罚
static const int DIR_PENALTY_BASE = 6000; // 触发后基础惩罚值
static const int DIR_PENALTY_STEP = 1000; // 每多一次，增加的惩罚值

// 位置
static const int POS_BONUS_UNIT = 200; // 离中心每近一格 +200

static const int RELAX_KILL_MOVES = 8; // 检测到杀棋，就放款候选走法
static const int MAX_NORMAL_MOVES = 60;

// AI搜索
static const int MAX_FORK_CANDS = 10; // 收集的分叉候选点最大数量
// static const int BLOCK_THREAT_MIN = 20000;         // 威胁分阈值
static const int FORK_WIN_BONUS = 300000;          // 明显能赢
static const int FORK_DOUBLE_WIN_BONUS = 900000;   // 明显双赢
static const int FORK_DOUBLE_FOUR_BONUS = 250000;  // 四四
static const int FORK_FOUR_THREE_BONUS = 220000;   // 四三
static const int FORK_DOUBLE_THREE_BONUS = 180000; // 三三
static const int STRONG_THREE_BONUS = 200000000;
static const int FORK_STRONG_THRESHOLD = 200000;   // 强fork阈值：超过它就当成强攻点，优先级提高。
static const int FORK_BLOCK_THRESHOLD = 160000;    // 必须防的fork：对手若能走出超过这个阈值的 fork，要优先去堵。
static const int FORK_WEAK_THRESHOLD = 80000;      // 弱fork
static const int HINT_FORCE_BONUS = 50000;
static const int HINT_STRONG_FORCE_BONUS = 120000;
static const int HINT_AGGR_BONUS = 30000;
static const int HINT_BLOCK_BONUS = 20000;
static const int HINT_OPENING_BONUS = 80000;
static const int KILL_TIME_BUDGET_MS = 600;
static const long long KILL_NODE_BUDGET = 5000;
static const long long MINIMAX_NODE_BUDGET = 50000;

static const int TIME_CHECK_INTERVAL = 1024;
// Use macros for compile-time array sizes.
#define MAX_PLY 32
static const int KILLER_BONUS = 40000;
static const int TT_MOVE_BONUS = 60000;

enum
{
    TT_EXACT = 1,
    TT_LOWER = 2,
    TT_UPPER = 3
};
#define TT_SIZE (1 << 18)
#define TT_MASK (TT_SIZE - 1)

typedef struct ForkInfo ForkInfo;
typedef struct
{
    int r;
    int c;
    int score;
} ScoredMove;
static int pick_forced_block(int color, int out_move[2]);
static int threat_level_at(int r, int c, int color, PatternStat *out_stat);
static int find_immediate_win(int color, int pos[2]);
static int has_urgent_threat(int last_r, int last_c);
static int collect_fork_candidates(int color, int radius, Move out[], int max_out);
static int count_neighbors_radius(int row, int col, int color, int radius);
static int pos_value(int row, int col);
static int compute_dynamic_radius(int color, int last_r, int last_c);
static void add_unique_point(int list[][2], int *count, int r, int c, int max_count);
static int collect_forced_points(int color, int radius, int out[][2], int max_out);
static int collect_kill_threat_moves(int color, int out[][2], int max_out);
static int score_points_list(const int pts[][2], int cnt, int color, ScoredMove out[], int max_out);
static int collect_normal_points(int color, int radius, const int forced_pts[][2], int forced_cnt,
                                 int out[][2], int max_out);
static int collect_normal_scored_points(int color, int radius, const int forced_pts[][2], int forced_cnt,
                                        ScoredMove out[], int max_out);
static int select_top_moves(const ScoredMove *in, int n, ScoredMove *out, int k);
static int fork_strength_after_move(int r, int c, int color, const PatternStat *ps, ForkInfo *info);
static int fork_strength_for_move(int r, int c, int color, ForkInfo *info);
static int has_strong_followup(int r, int c, int color);
static int counter_score_move(int r, int c, int color);
static int pick_best_scored_move(int color, int last_r, int last_c, int out_move[2]);
static int collect_open_three_blocks(int color, int out[][2], int max_out);
static int danger_after_move(int color, int r, int c);

// 最近三步
static int ai_last_row[3] = {-1, -1, -1};
static int ai_last_col[3] = {-1, -1, -1};
static int ai_last_dir[3] = {-1, -1, -1};
static int ai_stag_count[3] = {0, 0, 0}; // stagnation count 停滞计数

// 最近评估分数
static int ai_last_eval[3] = {0, 0, 0};
static int ai_eval_hist[3][STALEMATE_WINDOW];
static int ai_eval_hist_count[3] = {0, 0, 0};
static int ai_stalemate_mode[3] = {0, 0, 0};

static int history_score[3][SIZE][SIZE];
static int root_kill_checked = 0;

typedef struct
{
    uint64_t key;
    int value;
    int depth;
    unsigned char flag;
    signed char best_r;
    signed char best_c;
} TTEntry;

static TTEntry tt_table[TT_SIZE];

static uint64_t zobrist[SIZE][SIZE][3];
static uint64_t zobrist_side_key = 0;
static uint64_t g_zobrist_key = 0;
static int g_zobrist_inited = 0;
static uint64_t g_zobrist_seed = 0;

static int killer_moves[MAX_PLY][2][2];

// Hint points for root move ordering.
static int g_hint_pts[SIZE * SIZE][2];
static int g_hint_cnt = 0;
static int g_hint_bonus[SIZE][SIZE];
static int g_last_threat_signal = 0;
static long long g_last_kill_limit = 0;
static long long g_time_deadline_ns = 0;
static int g_timeup = 0;
static int g_last_completed_depth = 0;
static int g_last_timeup = 0;
static long long g_last_minimax_ns = 0;

// 这里开启多样性策略以避免僵局
static int g_enable_diversity = 0;
// 累计访问节点数，用于debug
static long long g_nodes_minimax = 0;
static long long g_nodes_kill = 0;
static int g_kill_depth = AI_KILL_DEPTH;
static long long g_kill_node_limit = 120000;
static int g_skip_kill = 0;
static long long g_calls_evaluate_position = 0;
static long long g_calls_score_move = 0;
static long long g_minimax_node_limit = 0;
static long long g_kill_start_ns = 0;
static long long g_kill_time_budget_ns = 0;
static long long g_tt_probe_calls = 0;
static long long g_tt_hits = 0;
static long long g_tt_cut_returns = 0;
static int g_root_log_depth = 0;
static int g_root_log_done = 0;
static int g_root_log_child_count = 0;
static int g_last_open3_blocks = 0;
static long long g_kill_attack_ns = 0;
static long long g_kill_attack_calls = 0;
static long long g_kill_attack_moves = 0;
static long long g_kill_defense_ns = 0;
static long long g_kill_defense_calls = 0;
static long long g_kill_defense_moves = 0;
static long long g_kill_apply_ns = 0;
static long long g_kill_apply_calls = 0;
static long long g_kill_undo_ns = 0;
static long long g_kill_undo_calls = 0;

static inline void kill_undo(int r, int c)
{
    if (!g_kill_profile_active)
    {
        board[r][c] = EMPTY;
        return;
    }
    long long t0 = now_ns();
    board[r][c] = EMPTY;
    g_kill_undo_ns += now_ns() - t0;
    g_kill_undo_calls++;
}

static inline void minimax_apply(int r, int c, int color)
{
    board[r][c] = color;
    g_zobrist_key ^= zobrist[r][c][color];
}

static inline void minimax_undo(int r, int c, int color)
{
    board[r][c] = EMPTY;
    g_zobrist_key ^= zobrist[r][c][color];
}

static inline void hash_make_move(int r, int c, int color)
{
    board[r][c] = color;
    g_zobrist_key ^= zobrist[r][c][color];
    g_zobrist_key ^= zobrist_side_key;
}

static inline void hash_unmake_move(int r, int c, int color)
{
    board[r][c] = EMPTY;
    g_zobrist_key ^= zobrist[r][c][color];
    g_zobrist_key ^= zobrist_side_key;
}

static inline int killer_bonus_at(int depth, int r, int c)
{
    int d = depth;
    if (d < 0)
        return 0;
    if (d >= MAX_PLY)
        d = MAX_PLY - 1;
    if (killer_moves[d][0][0] == r && killer_moves[d][0][1] == c)
        return KILLER_BONUS;
    if (killer_moves[d][1][0] == r && killer_moves[d][1][1] == c)
        return KILLER_BONUS / 2;
    return 0;
}

// Apply a move to the board and update state.
static int apply_move(int row, int col, int color)
{
    board[row][col] = color;
    if (color == BLACK)
    {
        last_row_black = row;
        last_col_black = col;
    }
    else
    {
        last_row_white = row;
        last_col_white = col;
    }
    last_color = color;
    record_move(row, col, color);
    return 1;
}

// 获取最后一步落子信息
static int get_last_move(int *row, int *col, int *color)
{
    if (last_color == BLACK && last_row_black >= 0)
    {
        if (row)
            *row = last_row_black;
        if (col)
            *col = last_col_black;
        if (color)
            *color = BLACK;
        return 1;
    }
    if (last_color == WHITE && last_row_white >= 0)
    {
        if (row)
            *row = last_row_white;
        if (col)
            *col = last_col_white;
        if (color)
            *color = WHITE;
        return 1;
    }
    return 0;
}

// 动态调整深度
static int compute_kill_depth(int last_r, int last_c)
{
    if (!has_urgent_threat(last_r, last_c))
    {
        if (move_count < 6)
            return 6;
        if (move_count < 12)
            return 6;
        if (move_count < 20)
            return 6;
    }
    if (move_count < 12)
        return 6;
    if (move_count < 20)
        return 8;
    return AI_KILL_DEPTH;
}

// 动态调整深度
static int compute_search_depth(int last_r, int last_c)
{
    int base = AI_SEARCH_DEPTH;
    if (!has_urgent_threat(last_r, last_c))
        return base;
    return base;
}

// 强制进攻手
static int pick_forcing_attack(int color, int out_move[2])
{
    int last_r = -1, last_c = -1;
    get_last_move(&last_r, &last_c, NULL);
    int radius = compute_dynamic_radius(color, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(color, radius, forced_pts, SIZE * SIZE);
    int normal_pts[SIZE * SIZE][2];
    int normal_cnt = collect_normal_points(color, radius, forced_pts, forced_cnt, normal_pts, MAX_NORMAL_MOVES);

    int all_pts[SIZE * SIZE][2];
    int total = 0;
    for (int i = 0; i < forced_cnt; i++)
        add_unique_point(all_pts, &total, forced_pts[i][0], forced_pts[i][1], SIZE * SIZE);
    for (int i = 0; i < normal_cnt; i++)
        add_unique_point(all_pts, &total, normal_pts[i][0], normal_pts[i][1], SIZE * SIZE);

    int best_r = -1, best_c = -1;
    int best_score = -INF_SCORE;
    int opp = opposite_color(color);
    for (int i = 0; i < total; i++)
    {
        int r = all_pts[i][0];
        int c = all_pts[i][1];
        if (!is_legal_move(r, c, color))
            continue;
        minimax_apply(r, c, color);
        PatternStat ps;
        memset(&ps, 0, sizeof(PatternStat));
        analyze_point_shapes(r, c, color, &ps);
        int fork = fork_strength_after_move(r, c, color, &ps, NULL);
        int three_cnt = ps.live_three + ps.jump_three;
        int strong_three = (three_cnt > 0) ? has_strong_followup(r, c, color) : 0;
        int double_three = (three_cnt >= 2);
        int weak_fork = (fork >= FORK_WEAK_THRESHOLD && three_cnt > 0);
        // 强进攻：双三+三四
        int strong = (ps.live_four > 0) || (ps.rush_four > 0) ||
                     (fork >= FORK_STRONG_THRESHOLD) || double_three || strong_three || weak_fork;
        kill_undo(r, c);
        if (!strong)
            continue;

        board[r][c] = color;
        int bad = (collect_immediate_wins_local(opp, r, c, 4, NULL, 1) > 0);
        kill_undo(r, c);
        if (bad)
            continue;

        int s = score_move(r, c, color);
        if (s > best_score)
        {
            best_score = s;
            best_r = r;
            best_c = c;
        }
    }

    if (best_r >= 0)
    {
        if (out_move)
        {
            out_move[0] = best_r;
            out_move[1] = best_c;
        }
        return 1;
    }
    return 0;
}

// 进攻分
static int score_attack_only(int r, int c, int color)
{
    if (!is_in_board(r, c))
        return -INF_SCORE;
    if (board[r][c] != EMPTY)
        return -INF_SCORE;
    if (!is_legal_move(r, c, color))
        return -INF_SCORE;

    int opp = opposite_color(color);
    int score = 0;

    board[r][c] = color;
    if (five_check(r, c, color))
    {
        kill_undo(r, c);
        return INF_SCORE;
    }
    PatternStat ps;
    memset(&ps, 0, sizeof(PatternStat));
    analyze_point_shapes(r, c, color, &ps);
    score += score_patterns(&ps);
    score += fork_strength_after_move(r, c, color, &ps, NULL);
    board[r][c] = EMPTY;

    int local_own = count_neighbors_radius(r, c, color, 2);
    int local_opp = count_neighbors_radius(r, c, opp, 2);
    int local_all = local_own + local_opp;
    score += local_own * LOCAL_OWN_WEIGHT + local_all * LOCAL_ALL_WEIGHT;
    score += pos_value(r, c);
    if (local_all == 0)
        score -= LOCAL_ISOLATED_PENALTY;

    return score;
}

// 进攻策略，但是不能让对方反攻
// TODO
// Check if a move enables a local follow-up that creates a live/rush four.
static int has_strong_followup(int r, int c, int color)
{
    const int radius = 3;
    for (int dr = -radius; dr <= radius; dr++)
    {
        for (int dc = -radius; dc <= radius; dc++)
        {
            if (dr == 0 && dc == 0)
                continue;
            int rr = r + dr;
            int cc = c + dc;
            if (!is_in_board(rr, cc))
                continue;
            if (board[rr][cc] != EMPTY)
                continue;
            if (!is_legal_move(rr, cc, color))
                continue;
            board[rr][cc] = color;
            PatternStat ps;
            memset(&ps, 0, sizeof(PatternStat));
            analyze_point_shapes(rr, cc, color, &ps);
            board[rr][cc] = EMPTY;
            if (ps.live_four > 0 || ps.rush_four > 0)
                return 1;
        }
    }
    return 0;
}

// Counter-block score: prefer defense points that also build attack.
static int counter_score_move(int r, int c, int color)
{
    int attack = score_attack_only(r, c, color);
    if (attack <= -INF_SCORE / 2)
        return -INF_SCORE;
    int full = score_move(r, c, color);
    if (full <= -INF_SCORE / 2)
        return -INF_SCORE;
    return attack + (full - attack) / 3;
}

static int pick_aggressive_move(int color, int out_move[2])
{
    int last_r = -1, last_c = -1;
    get_last_move(&last_r, &last_c, NULL);
    int radius = compute_dynamic_radius(color, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(color, radius, forced_pts, SIZE * SIZE);
    int normal_pts[SIZE * SIZE][2];
    int normal_cnt = collect_normal_points(color, radius, forced_pts, forced_cnt, normal_pts, MAX_NORMAL_MOVES);

    int all_pts[SIZE * SIZE][2];
    int total = 0;
    for (int i = 0; i < forced_cnt; i++)
        add_unique_point(all_pts, &total, forced_pts[i][0], forced_pts[i][1], SIZE * SIZE);
    for (int i = 0; i < normal_cnt; i++)
        add_unique_point(all_pts, &total, normal_pts[i][0], normal_pts[i][1], SIZE * SIZE);

    if (total == 0)
        return 0;

    int best_r = -1, best_c = -1;
    int best_score = -INF_SCORE;
    int opp = opposite_color(color);
    for (int i = 0; i < total; i++)
    {
        int r = all_pts[i][0];
        int c = all_pts[i][1];
        int s = score_attack_only(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;

        board[r][c] = color;
        int bad = 0;
        if (collect_immediate_wins_local(opp, r, c, 4, NULL, 1) > 0)
            bad = 1;
        if (!bad && collect_immediate_live_four(opp, NULL, 1) > 0)
            bad = 1;
        if (!bad && collect_immediate_rush_four(opp, NULL, 1) > 0)
            bad = 1;
        kill_undo(r, c);
        if (bad)
            continue;

        if (s > best_score)
        {
            best_score = s;
            best_r = r;
            best_c = c;
        }
    }

    if (best_r >= 0)
    {
        if (out_move)
        {
            out_move[0] = best_r;
            out_move[1] = best_c;
        }
        return 1;
    }
    return 0;
}

static int get_ai_color(void)
{
    if (human_color == BLACK || human_color == WHITE)
        return opposite_color(human_color);
    return -1;
}

// 得到方向信息，hhhh，我感觉不如直接if-else嵌套
static int dir_index_delta(int dr, int dc)
{
    if (dr == 0 && dc != 0)
        return 0;
    if (dc == 0 && dr != 0)
        return 1;
    if (dr != 0 && abs(dr) == abs(dc))
        return (dr * dc > 0) ? 2 : 3;
    return -1;
}

static int direction_from_last_ai(int color, int r, int c)
{

    if (ai_last_row[color] < 0 || ai_last_col[color] < 0)
        return -1;
    return dir_index_delta(r - ai_last_row[color], c - ai_last_col[color]);
}

// 半径范围内邻居
static int count_neighbors_radius(int row, int col, int color, int radius)
{
    int count = 0;
    for (int dr = -radius; dr <= radius; dr++)
    {
        for (int dc = -radius; dc <= radius; dc++)
        {
            if (dr == 0 && dc == 0)
                continue;
            int r = row + dr;
            int c = col + dc;
            if (!is_in_board(r, c))
                continue;
            if (board[r][c] == color)
                count++;
        }
    }
    return count;
}

// Compute center of mass for occupied stones.
static void compute_board_centroid(int *out_r, int *out_c, int *out_cnt)
{
    int sum_r = 0;
    int sum_c = 0;
    int cnt = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (board[r][c] == EMPTY)
                continue;
            sum_r += r;
            sum_c += c;
            cnt++;
        }
    }
    if (cnt == 0)
    {
        if (out_r)
            *out_r = SIZE / 2;
        if (out_c)
            *out_c = SIZE / 2;
        if (out_cnt)
            *out_cnt = 0;
        return;
    }
    if (out_r)
        *out_r = (sum_r + cnt / 2) / cnt;
    if (out_c)
        *out_c = (sum_c + cnt / 2) / cnt;
    if (out_cnt)
        *out_cnt = cnt;
}

// 简单的位置加分：中心优先，边缘较弱
static int pos_value(int row, int col)
{
    int center = SIZE / 2;
    int dr = abs(row - center);
    int dc = abs(col - center);
    int dist = (dr > dc) ? dr : dc;
    int base = (SIZE / 2) - dist;
    return base * POS_BONUS_UNIT;
}

// 检查点是否在列表中，返回1表示在，0表示不在
static int point_in_list(const int list[][2], int count, int r, int c)
{
    for (int i = 0; i < count; i++)
    {
        if (list[i][0] == r && list[i][1] == c)
            return 1;
    }
    return 0;
}

// 向列表中添加唯一点
static void add_unique_point(int list[][2], int *count, int r, int c, int max_count)
{
    if (*count >= max_count)
        return;
    if (point_in_list(list, *count, r, c))
        return;
    list[*count][0] = r;
    list[*count][1] = c;
    (*count)++;
}

static uint64_t splitmix64(uint64_t *x)
{
    uint64_t z = (*x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void init_zobrist_once(void)
{
    if (g_zobrist_inited)
        return;
    g_zobrist_inited = 1;
    g_zobrist_seed = (uint64_t)time(NULL) ^ 0x9e3779b97f4a7c15ULL;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            for (int k = 0; k < 3; k++)
                zobrist[r][c][k] = splitmix64(&g_zobrist_seed);
        }
    }
    zobrist_side_key = splitmix64(&g_zobrist_seed);
    memset(tt_table, 0, sizeof(tt_table));
    for (int d = 0; d < MAX_PLY; d++)
    {
        for (int i = 0; i < 2; i++)
        {
            killer_moves[d][i][0] = -1;
            killer_moves[d][i][1] = -1;
        }
    }
}

static uint64_t compute_zobrist_key(void)
{
    uint64_t key = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            int v = board[r][c];
            if (v >= 0 && v <= 2 && v != EMPTY)
                key ^= zobrist[r][c][v];
        }
    }
    return key;
}

static inline void tt_store(uint64_t key, int depth, int value, int flag, int best_r, int best_c)
{
    TTEntry *e = &tt_table[key & TT_MASK];
    if (e->key != key || depth >= e->depth)
    {
        e->key = key;
        e->depth = depth;
        e->value = value;
        e->flag = (unsigned char)flag;
        e->best_r = (signed char)best_r;
        e->best_c = (signed char)best_c;
    }
}

static void clear_hint_points(void)
{
    g_hint_cnt = 0;
    memset(g_hint_bonus, 0, sizeof(g_hint_bonus));
}

static void add_hint_point(int r, int c, int color, int bonus)
{
    if (!is_in_board(r, c))
        return;
    if (board[r][c] != EMPTY)
        return;
    if (!is_legal_move(r, c, color))
        return;
    add_unique_point(g_hint_pts, &g_hint_cnt, r, c, SIZE * SIZE);
    if (bonus > g_hint_bonus[r][c])
        g_hint_bonus[r][c] = bonus;
}

static void reset_kill_profile(void)
{
    g_kill_attack_ns = 0;
    g_kill_attack_calls = 0;
    g_kill_attack_moves = 0;
    g_kill_defense_ns = 0;
    g_kill_defense_calls = 0;
    g_kill_defense_moves = 0;
    g_kill_apply_ns = 0;
    g_kill_apply_calls = 0;
    g_kill_undo_ns = 0;
    g_kill_undo_calls = 0;
    g_kill_line_ns = 0;
    g_kill_line_calls = 0;
    g_kill_match_ns = 0;
    g_kill_match_calls = 0;
}

static void print_kill_breakdown(long long kill_ns)
{
    double atk_ms = ns_to_ms(g_kill_attack_ns);
    double def_ms = ns_to_ms(g_kill_defense_ns);
    double apply_ms = ns_to_ms(g_kill_apply_ns);
    double undo_ms = ns_to_ms(g_kill_undo_ns);
    double line_ms = ns_to_ms(g_kill_line_ns);
    double match_ms = ns_to_ms(g_kill_match_ns);
    double kill_ms = ns_to_ms(kill_ns);
    double atk_avg = (g_kill_attack_calls > 0) ? (double)g_kill_attack_moves / (double)g_kill_attack_calls : 0.0;
    double def_avg = (g_kill_defense_calls > 0) ? (double)g_kill_defense_moves / (double)g_kill_defense_calls : 0.0;

    printf("[AI-KILL] attack=%.2fms calls=%lld avg=%.1f defense=%.2fms calls=%lld avg=%.1f apply=%.2fms undo=%.2fms line=%.2fms(%lld) match=%.2fms(%lld) kill=%.2fms | budget_ms=%lld node_budget=%lld\n",
           atk_ms, g_kill_attack_calls, atk_avg,
           def_ms, g_kill_defense_calls, def_avg,
           apply_ms, undo_ms,
           line_ms, g_kill_line_calls,
           match_ms, g_kill_match_calls,
           kill_ms,
           (long long)(g_kill_time_budget_ns / 1000000LL), g_kill_node_limit);
}

static inline void kill_apply(int r, int c, int color)
{
    if (!g_kill_profile_active)
    {
        board[r][c] = color;
        return;
    }
    long long t0 = now_ns();
    board[r][c] = color;
    g_kill_apply_ns += now_ns() - t0;
    g_kill_apply_calls++;
}

static void print_ai_profile(long long hints_ns, long long kill_ns, long long minimax_ns, long long total_ns)
{
    double total_ms = ns_to_ms(total_ns);
    double hints_ms = ns_to_ms(hints_ns);
    double kill_ms = ns_to_ms(kill_ns);
    double minimax_ms = ns_to_ms(minimax_ns);
    double hints_pct = (total_ms > 0.0) ? (hints_ms * 100.0 / total_ms) : 0.0;
    double kill_pct = (total_ms > 0.0) ? (kill_ms * 100.0 / total_ms) : 0.0;
    double minimax_pct = (total_ms > 0.0) ? (minimax_ms * 100.0 / total_ms) : 0.0;
    double kill_nps = (kill_ns > 0) ? (double)g_nodes_kill * 1e9 / (double)kill_ns : 0.0;
    double minimax_nps = (minimax_ns > 0) ? (double)g_nodes_minimax * 1e9 / (double)minimax_ns : 0.0;

    printf("[AI-PROF] hints=%.2fms(%.0f%%) kill=%.2fms(%.0f%%)@%.0fk/s minimax=%.2fms(%.0f%%)@%.0fk/s total=%.2fms | kill_nodes=%lld minimax_nodes=%lld | eval_calls=%lld score_calls=%lld\n",
           hints_ms, hints_pct,
           kill_ms, kill_pct, kill_nps / 1000.0,
           minimax_ms, minimax_pct, minimax_nps / 1000.0,
           total_ms,
           g_nodes_kill, g_nodes_minimax,
           g_calls_evaluate_position, g_calls_score_move);
}

static void print_search_status(int r, int c, long long minimax_ns)
{
    double minimax_ms = ns_to_ms(minimax_ns);
    double nps = (minimax_ns > 0) ? (double)g_nodes_minimax * 1e9 / (double)minimax_ns : 0.0;
    if (r >= 0 && c >= 0)
    {
        printf("[AI-SEARCH] depth=%d timeup=%d nodes=%lld ms=%.2f nps=%.0fk/s best=%d%c\n",
               g_last_completed_depth, g_last_timeup, g_nodes_minimax, minimax_ms, nps / 1000.0,
               15 - r, (char)('a' + c));
    }
    else
    {
        printf("[AI-SEARCH] depth=%d timeup=%d nodes=%lld ms=%.2f nps=%.0fk/s best=--\n",
               g_last_completed_depth, g_last_timeup, g_nodes_minimax, minimax_ms, nps / 1000.0);
    }
}

// 加进评估历史里面
static void push_eval_hist(int color, int v)
{

    int n = ai_eval_hist_count[color];
    // 分数加进去，计数+1
    if (n < STALEMATE_WINDOW)
    {
        ai_eval_hist[color][n] = v;
        ai_eval_hist_count[color] = n + 1;
        return;
    }
    // 已经满了
    for (int i = 1; i < STALEMATE_WINDOW; i++)
        ai_eval_hist[color][i - 1] = ai_eval_hist[color][i];
    ai_eval_hist[color][STALEMATE_WINDOW - 1] = v;
}

// 计算是否进入僵持模式
// 这里我们选择用最大最小差值
static int compute_stalemate(int color)
{

    int n = ai_eval_hist_count[color];
    if (n < 4)
        return 0;
    int min_v = ai_eval_hist[color][0];
    int max_v = min_v;
    for (int i = 1; i < n; i++)
    {
        int v = ai_eval_hist[color][i];
        if (v < min_v)
            min_v = v;
        if (v > max_v)
            max_v = v;
    }
    if (max_v - min_v > STALEMATE_EPS)
        return 0;
    // 达到僵持条件（超过次数）
    return ai_stag_count[color] >= DIR_STAG_LIMIT;
}

// 计算动态搜索半径
// 初始时为2，僵持住就为4，后期如果没威胁就为3
static int compute_dynamic_radius(int color, int last_r, int last_c)
{
    if (move_count <= 8)
        return 2;
    if (ai_stalemate_mode[color] || ai_stalemate_mode[BLACK] || ai_stalemate_mode[WHITE])
        return 4;
    if (!has_urgent_threat(last_r, last_c) && move_count > 24)
        return 3;
    return 2;
}

//
static void update_ai_state_after_move(int color, int r, int c, int eval_before)
{
    int ai_color = get_ai_color();
    if (color != ai_color)
        return;
    // 记录相关信息
    int new_eval = evaluate_position(color);
    int dir = direction_from_last_ai(color, r, c);
    int improve = new_eval - eval_before;
    // 停滞条件：同一方向，且没什么提升
    if (dir >= 0 && dir == ai_last_dir[color] && improve < 6000)
        ai_stag_count[color]++;
    else
        ai_stag_count[color] = 0;

    // 更新相关寄存器
    ai_last_dir[color] = dir;
    ai_last_eval[color] = new_eval;
    ai_last_row[color] = r;
    ai_last_col[color] = c;
    push_eval_hist(color, new_eval);
    ai_stalemate_mode[color] = compute_stalemate(color);
}

static int apply_move_ai(int row, int col, int color, int eval_before, int *out_row, int *out_col)
{
    if (out_row)
        *out_row = row;
    if (out_col)
        *out_col = col;
    int ok = apply_move(row, col, color);
    if (ok)
        update_ai_state_after_move(color, row, col, eval_before);
    return ok;
}

static int apply_move_ai_logged(int row, int col, int color, int eval_before,
                                int *out_row, int *out_col, const char *stage)
{
    int ok = apply_move_ai(row, col, color, eval_before, out_row, out_col);
    if (ok)
        printf("[AI] stage=%s kill_nodes=%lld minimax_nodes=%lld kill_limit=%lld threat=%d move=%d%c\n",
               stage ? stage : "UNKNOWN", g_nodes_kill, g_nodes_minimax,
               g_last_kill_limit, g_last_threat_signal,
               15 - row, (char)('a' + col));
    print_search_status(row, col, g_last_minimax_ns);
    clear_hint_points();
    return ok;
}

static int pick_best_scored_move(int color, int last_r, int last_c, int out_move[2])
{
    int radius = compute_dynamic_radius(color, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(color, radius, forced_pts, SIZE * SIZE);
    int normal_pts[SIZE * SIZE][2];
    int normal_cnt = collect_normal_points(color, radius, forced_pts, forced_cnt, normal_pts, MAX_NORMAL_MOVES);
    int all_pts[SIZE * SIZE][2];
    int total = 0;
    for (int i = 0; i < forced_cnt; i++)
        add_unique_point(all_pts, &total, forced_pts[i][0], forced_pts[i][1], SIZE * SIZE);
    for (int i = 0; i < normal_cnt; i++)
        add_unique_point(all_pts, &total, normal_pts[i][0], normal_pts[i][1], SIZE * SIZE);

    int best_r = -1, best_c = -1;
    int best_s = -INF_SCORE;
    for (int i = 0; i < total; i++)
    {
        int r = all_pts[i][0];
        int c = all_pts[i][1];
        int s = score_move(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;
        s += g_hint_bonus[r][c];
        s -= danger_after_move(color, r, c);
        if (s > best_s)
        {
            best_s = s;
            best_r = r;
            best_c = c;
        }
    }

    if (best_r >= 0)
    {
        if (out_move)
        {
            out_move[0] = best_r;
            out_move[1] = best_c;
        }
        return 1;
    }
    return 0;
}

static int collect_open_three_blocks(int color, int out[][2], int max_out)
{
    if (max_out <= 0)
        return 0;
    int opp = opposite_color(color);
    int count = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (board[r][c] != EMPTY)
                continue;
            if (!is_legal_move(r, c, color))
                continue;
            if (!is_legal_move(r, c, opp))
                continue;
            int hit = 0;
            for (int i = 0; i < 4 && !hit; i++)
            {
                int dx = dirs[i][0];
                int dy = dirs[i][1];
                int r1 = r + dy;
                int c1 = c + dx;
                int r2 = r + 2 * dy;
                int c2 = c + 2 * dx;
                int r3 = r + 3 * dy;
                int c3 = c + 3 * dx;
                int r4 = r + 4 * dy;
                int c4 = c + 4 * dx;
                if (is_in_board(r4, c4) &&
                    board[r1][c1] == opp && board[r2][c2] == opp && board[r3][c3] == opp &&
                    board[r4][c4] == EMPTY)
                    hit = 1;

                r1 = r - dy;
                c1 = c - dx;
                r2 = r - 2 * dy;
                c2 = c - 2 * dx;
                r3 = r - 3 * dy;
                c3 = c - 3 * dx;
                r4 = r - 4 * dy;
                c4 = c - 4 * dx;
                if (is_in_board(r4, c4) &&
                    board[r1][c1] == opp && board[r2][c2] == opp && board[r3][c3] == opp &&
                    board[r4][c4] == EMPTY)
                    hit = 1;
            }
            if (hit)
            {
                out[count][0] = r;
                out[count][1] = c;
                count++;
                if (count >= max_out)
                    return count;
            }
        }
    }
    return count;
}

static int danger_after_move(int color, int r, int c)
{
    int opp = opposite_color(color);
    int penalty = 0;
    board[r][c] = color;
    const int radius = 3;
    for (int dr = -radius; dr <= radius; dr++)
    {
        for (int dc = -radius; dc <= radius; dc++)
        {
            int rr = r + dr;
            int cc = c + dc;
            if (!is_in_board(rr, cc))
                continue;
            if (board[rr][cc] != EMPTY)
                continue;
            if (!is_legal_move(rr, cc, opp))
                continue;
            board[rr][cc] = opp;
            if (five_check(rr, cc, opp))
            {
                board[rr][cc] = EMPTY;
                penalty = INF_SCORE / 2;
                goto out;
            }
            PatternStat ps;
            memset(&ps, 0, sizeof(PatternStat));
            analyze_point_shapes(rr, cc, opp, &ps);
            board[rr][cc] = EMPTY;
            int three_strong = ps.live_three + ps.jump_three;
            int three_any = three_strong + (ps.sleep_three > 0 ? 1 : 0);
            if ((ps.rush_four > 0 && three_any > 0) || (ps.live_four > 0 && three_any > 0))
            {
                if (penalty < INF_SCORE / 3)
                    penalty = INF_SCORE / 3;
            }
            else if (ps.rush_four >= 2)
            {
                if (penalty < INF_SCORE / 4)
                    penalty = INF_SCORE / 4;
            }
            else if (three_strong >= 2 || (three_any >= 2 && ps.sleep_three > 0))
            {
                if (penalty < INF_SCORE / 4)
                    penalty = INF_SCORE / 4;
            }
        }
    }
out:
    board[r][c] = EMPTY;
    return penalty;
}

// 随机落子，大猩猩hhh，不过我觉得没啥用，应该走不到这里
int ai_random_move(int color, int *out_row, int *out_col)
{
    int candidates[SIZE * SIZE][2];
    int count = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (is_legal_move(r, c, color))
            {
                candidates[count][0] = r;
                candidates[count][1] = c;
                count++;
            }
        }
    }
    if (count == 0)
        return 0;

    int idx = rand() % count;
    int row = candidates[idx][0];
    int col = candidates[idx][1];
    if (out_row)
        *out_row = row;
    if (out_col)
        *out_col = col;
    return apply_move(row, col, color);
}

// AI落子
// 先算杀，再minimax，最后随机
int ai_move(int color, int *out_row, int *out_col)
{
    int last_r = -1, last_c = -1;
    get_last_move(&last_r, &last_c, NULL);
    int eval_before = 0;
    int is_ai = (color == get_ai_color());
    if (is_ai && color >= BLACK && color <= WHITE)
        ai_stalemate_mode[color] = compute_stalemate(color);

    g_enable_diversity = is_ai && ai_stalemate_mode[color] && !has_urgent_threat(last_r, last_c);

    TICK(t_total_ns);
    long long hints_ns = 0;
    long long kill_ns = 0;
    long long minimax_ns = 0;
    g_nodes_kill = 0;
    g_nodes_minimax = 0;
    g_calls_evaluate_position = 0;
    g_calls_score_move = 0;
    g_minimax_node_limit = MINIMAX_NODE_BUDGET;
    clear_hint_points();
    g_last_threat_signal = 0;
    g_last_kill_limit = 0;
    g_last_completed_depth = 0;
    g_last_timeup = 0;
    g_last_minimax_ns = 0;
    g_last_open3_blocks = 0;
    g_time_deadline_ns = now_ns() + (long long)MAX_THINK_MS * 1000000LL;
    if (move_count >= 4)
        eval_before = evaluate_position(color);

    if (move_count == 0 && color == BLACK)
    {
        int r = SIZE / 2;
        int c = SIZE / 2;
        int ok = apply_move_ai_logged(r, c, color, eval_before, out_row, out_col, "OPENING");
        print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
        return ok;
    }
    if (move_count == 2 && color == BLACK)
    {
        int center_r = SIZE / 2;
        int center_c = SIZE / 2;
        if (board[center_r][center_c] == BLACK && last_row_white >= 0 && last_col_white >= 0)
        {
            int dr = last_row_white - center_r;
            int dc = last_col_white - center_c;
            if (abs(dr) <= 1 && abs(dc) <= 1)
            {
                int avoid_r = center_r - dr;
                int avoid_c = center_c - dc;
                int best_r = -1, best_c = -1;
                int best_s = -INF_SCORE;
                for (int r = center_r - 1; r <= center_r + 1; r++)
                {
                    for (int c = center_c - 1; c <= center_c + 1; c++)
                    {
                        if (r == center_r && c == center_c)
                            continue;
                        if (!is_in_board(r, c))
                            continue;
                        if (r == avoid_r && c == avoid_c)
                            continue;
                        if (!is_legal_move(r, c, color))
                            continue;
                        int s = score_move(r, c, color);
                        if (s > best_s)
                        {
                            best_s = s;
                            best_r = r;
                            best_c = c;
                        }
                    }
                }
                if (best_r >= 0)
                {
                    int ok = apply_move_ai_logged(best_r, best_c, color, eval_before, out_row, out_col, "OPENING2");
                    print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
                    return ok;
                }
            }
        }
    }

    if (move_count == 1 && color == WHITE)
    {
        int best_r = -1, best_c = -1;
        int best_s = INT_MIN;
        int base_r = last_row_black;
        int base_c = last_col_black;
        for (int dr = -1; dr <= 1; dr++)
        {
            for (int dc = -1; dc <= 1; dc++)
            {
                if (dr == 0 && dc == 0)
                    continue;
                int r = base_r + dr;
                int c = base_c + dc;
                if (!is_in_board(r, c))
                    continue;
                if (!is_legal_move(r, c, color))
                    continue;
                int s = score_move(r, c, color);
                if (s > best_s)
                {
                    best_s = s;
                    best_r = r;
                    best_c = c;
                }
            }
        }
        if (best_r != -1)
            add_hint_point(best_r, best_c, color, HINT_OPENING_BONUS);
    }

    int opp = opposite_color(color);
    int win_now[2];
    if (find_immediate_win(color, win_now))
    {
        int ok = apply_move_ai_logged(win_now[0], win_now[1], color, eval_before, out_row, out_col, "WIN");
        print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
        return ok;
    }

    int opp_wins[2][2];
    int opp_cnt = collect_immediate_wins(opp, opp_wins, 2);
    if (opp_cnt > 0)
    {
        int ok = apply_move_ai_logged(opp_wins[0][0], opp_wins[0][1], color, eval_before, out_row, out_col, "BLOCK_WIN");
        print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
        return ok;
    }

    int self_live4[2][2];
    int self_live4_cnt = collect_immediate_live_four(color, self_live4, 1);
    int self_rush4_cnt = collect_immediate_rush_four(color, NULL, 1);
    int opp_live4_cnt = collect_immediate_live_four(opp, NULL, 1);
    int opp_rush4_cnt = collect_immediate_rush_four(opp, NULL, 1);
    if (self_live4_cnt > 0)
        add_hint_point(self_live4[0][0], self_live4[0][1], color, HINT_STRONG_FORCE_BONUS);

    TICK(t_hints_ns);
    int forcing_move[2];
    int has_forcing = pick_forcing_attack(color, forcing_move);
    int forcing_strong = 0;
    if (has_forcing)
    {
        add_hint_point(forcing_move[0], forcing_move[1], color, HINT_FORCE_BONUS);
        forcing_strong = 1;
    }

    int aggressive_move[2];
    int has_aggressive = pick_aggressive_move(color, aggressive_move);
    if (has_aggressive)
        add_hint_point(aggressive_move[0], aggressive_move[1], color, HINT_AGGR_BONUS);

    int soft_block[2];
    int has_soft_block = pick_forced_block(color, soft_block);
    if (has_soft_block)
        add_hint_point(soft_block[0], soft_block[1], color, HINT_BLOCK_BONUS);
    hints_ns = TOCK(t_hints_ns);

    int threat_signal = 0;
    if (forcing_strong || has_soft_block)
        threat_signal = 1;
    if (opp_cnt > 0 || self_live4_cnt > 0 || self_rush4_cnt > 0 || opp_live4_cnt > 0 || opp_rush4_cnt > 0)
        threat_signal = 1;

    g_last_threat_signal = threat_signal;
    g_skip_kill = !threat_signal;
    g_kill_depth = g_skip_kill ? 0 : compute_kill_depth(last_r, last_c);
    if (opp_cnt > 0 || self_live4_cnt > 0 || self_rush4_cnt > 0 || opp_live4_cnt > 0 || opp_rush4_cnt > 0)
        g_kill_node_limit = 60000;
    else
        g_kill_node_limit = (move_count < 10) ? 8000 : 15000;
    if (g_kill_node_limit > KILL_NODE_BUDGET)
        g_kill_node_limit = KILL_NODE_BUDGET;
    g_kill_time_budget_ns = (long long)KILL_TIME_BUDGET_MS * 1000000LL;
    g_last_kill_limit = g_kill_node_limit;

    int best[2] = {-1, -1};
    int saved_diversity = g_enable_diversity;
    g_enable_diversity = 0;
    int prev_strict = g_strict_legal;
    if (color == BLACK)
        g_strict_legal = 0;

    int kill_ran = 0;
    if (!g_skip_kill && g_kill_depth > 0)
    {
        kill_ran = 1;
        reset_kill_profile();
        g_kill_profile_active = 1;
        g_kill_start_ns = now_ns();
        TICK(t_kill_ns);
        int kill_found = search_forced_win(color, g_kill_depth, best);
        kill_ns = TOCK(t_kill_ns);
        g_kill_profile_active = 0;
        if (kill_found)
        {
            g_enable_diversity = saved_diversity;
            g_strict_legal = prev_strict;
            if (is_legal_move(best[0], best[1], color))
            {
                int ok = apply_move_ai_logged(best[0], best[1], color, eval_before, out_row, out_col, "KILL");
                print_kill_breakdown(kill_ns);
                print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
                return ok;
            }
        }
    }
    if (kill_ran)
        print_kill_breakdown(kill_ns);
    g_strict_legal = prev_strict;

    root_kill_checked = 1;
    int search_depth = compute_search_depth(last_r, last_c);
    if (color == BLACK)
        g_strict_legal = 0;
    TICK(t_minimax_ns);
    minimax(color, search_depth, -INF_SCORE, INF_SCORE, best);
    minimax_ns = TOCK(t_minimax_ns);
    g_last_minimax_ns = minimax_ns;
    root_kill_checked = 0;
    g_enable_diversity = saved_diversity;
    if (color == BLACK)
        g_strict_legal = 0;
    int best_valid = (best[0] >= 0 && best[1] >= 0 && is_legal_move(best[0], best[1], color));
    if (g_last_completed_depth == 0)
        best_valid = 0;
    if (!best_valid)
    {
        int scored_best[2] = {-1, -1};
        if (pick_best_scored_move(color, last_r, last_c, scored_best))
        {
            best[0] = scored_best[0];
            best[1] = scored_best[1];
            best_valid = 1;
        }
    }
    if (best_valid)
    {
        const char *stage = (g_nodes_minimax > 0 && g_last_completed_depth > 0) ? "MINIMAX" : "SCORE";
        int ok = apply_move_ai_logged(best[0], best[1], color, eval_before, out_row, out_col, stage);
        g_strict_legal = prev_strict;
        print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
        return ok;
    }
    g_strict_legal = prev_strict;

    int allow_fallback = g_timeup || !best_valid;

    int radius = compute_dynamic_radius(color, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(color, radius, forced_pts, SIZE * SIZE);
    int normal_pts[SIZE * SIZE][2];
    int normal_cnt = collect_normal_points(color, radius, forced_pts, forced_cnt, normal_pts, MAX_NORMAL_MOVES);
    int all_pts[SIZE * SIZE][2];
    int total = 0;
    for (int i = 0; i < forced_cnt; i++)
        add_unique_point(all_pts, &total, forced_pts[i][0], forced_pts[i][1], SIZE * SIZE);
    for (int i = 0; i < normal_cnt; i++)
        add_unique_point(all_pts, &total, normal_pts[i][0], normal_pts[i][1], SIZE * SIZE);

    int fb_r = -1, fb_c = -1;
    int fb_s = -INF_SCORE;
    for (int i = 0; i < total; i++)
    {
        int r = all_pts[i][0];
        int c = all_pts[i][1];
        int s = score_move(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;
        s += g_hint_bonus[r][c];
        if (s > fb_s)
        {
            fb_s = s;
            fb_r = r;
            fb_c = c;
        }
    }

    if (allow_fallback && fb_r >= 0)
    {
        int ok = apply_move_ai_logged(fb_r, fb_c, color, eval_before, out_row, out_col, "FALLBACK");
        print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
        return ok;
    }

    if (allow_fallback)
    {
        int ok = ai_random_move(color, out_row, out_col);
        if (ok)
        {
            int r = (color == BLACK) ? last_row_black : last_row_white;
            int c = (color == BLACK) ? last_col_black : last_col_white;
            update_ai_state_after_move(color, r, c, eval_before);
            printf("[AI] stage=%s kill_nodes=%lld minimax_nodes=%lld kill_limit=%lld threat=%d move=%d%c\n",
                   "FALLBACK", g_nodes_kill, g_nodes_minimax,
                   g_last_kill_limit, g_last_threat_signal,
                   15 - r, (char)('a' + c));
        }
        clear_hint_points();
        print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
        return ok;
    }

    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (!is_legal_move(r, c, color))
                continue;
            int ok = apply_move_ai_logged(r, c, color, eval_before, out_row, out_col, "FALLBACK_LAST");
            print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
            return ok;
        }
    }

    clear_hint_points();
    print_ai_profile(hints_ns, kill_ns, minimax_ns, TOCK(t_total_ns));
    return 0;
}

// Player vs AI loop
void pve()
{
    // 猴子落子
    static int seeded = 0;
    if (!seeded)
    {
        srand((unsigned)time(NULL));
        seeded = 1;
    }

    while (1)
    {
        int moved = 1;
        if (turn == human_color)
        {
            printf("Player %d's turn. Please input your move (row col): ", turn);
            moved = input_move(turn);
        }
        else
        {
            int row = -1;
            int col = -1;
            printf("AI %d's turn.\n", turn);
            if (!ai_move(turn, &row, &col))
            {
                printf("No legal moves left. Draw.\n");
                break;
            }
            printf("AI move: %d %c\n", 15 - row, (char)('a' + col));
        }

        DisplayBoard();
        if (!moved)
            continue;
        if (five_check(last_color == BLACK ? last_row_black : last_row_white,
                       last_color == BLACK ? last_col_black : last_col_white,
                       last_color))
        {
            if (last_color == human_color)
                printf("Player %d wins!\n", last_color);
            else
                printf("AI %d wins!\n", last_color);
            break;
        }
        turn = opposite_color(turn);
    }
}

// 评估威胁等级
static int threat_level_at(int r, int c, int color, PatternStat *out_stat)
{
    const int radius = 2;
    if (board[r][c] != EMPTY)
        return -1;
    if (!has_neighbor(r, c, radius))
        return -1;
    if (!is_legal_move(r, c, color))
        return -1;

    board[r][c] = color;
    if (five_check(r, c, color))
    {
        minimax_undo(r, c, color);
        if (out_stat)
            memset(out_stat, 0, sizeof(PatternStat));
        return 4;
    }

    PatternStat stat;
    memset(&stat, 0, sizeof(PatternStat));
    analyze_point_shapes(r, c, color, &stat);
    board[r][c] = EMPTY;

    if (out_stat)
        *out_stat = stat;
    if (stat.live_four > 0)
        return 3;
    if (stat.rush_four > 0)
        return 2;
    if (stat.live_three > 0 || stat.jump_three > 0)
        return 1;
    return 0;
}

static int find_immediate_win(int color, int pos[2])
{
    int wins[2][2];
    int cnt = collect_immediate_wins(color, wins, 2);
    if (cnt <= 0)
        return 0;
    if (pos)
    {
        pos[0] = wins[0][0];
        pos[1] = wins[0][1];
    }
    return 1;
}

// 检测紧急威胁
//
static int has_urgent_threat(int last_r, int last_c)
{
    // 最硬的威胁，己方能赢也算
    if (collect_immediate_wins_local(BLACK, last_r, last_c, 4, NULL, 1) > 0)
        return 1;
    if (collect_immediate_wins_local(WHITE, last_r, last_c, 4, NULL, 1) > 0)
        return 1;

    // 把搜索范围限定在4
    int r0 = 0, c0 = 0, r1 = SIZE - 1, c1 = SIZE - 1;
    if (last_r >= 0 && last_c >= 0)
    {
        int rad = 4;
        r0 = (last_r - rad < 0) ? 0 : (last_r - rad);
        c0 = (last_c - rad < 0) ? 0 : (last_c - rad);
        r1 = (last_r + rad >= SIZE) ? (SIZE - 1) : (last_r + rad);
        c1 = (last_c + rad >= SIZE) ? (SIZE - 1) : (last_c + rad);
    }

    for (int r = r0; r <= r1; r++)
    {
        for (int c = c0; c <= c1; c++)
        {
            PatternStat stat;
            int t_black = threat_level_at(r, c, BLACK, &stat);
            // 这里阈值≥2，会不会太敏感？
            // TODO：再考虑一下
            if (t_black >= 2)
                return 1;
            int t_white = threat_level_at(r, c, WHITE, &stat);
            if (t_white >= 2)
                return 1;
        }
    }
    return 0;
}

// Threat signal: only strong threats in local area.
struct ForkInfo
{
    int win_count;
    int live_four;
    int rush_four;
    int live_three;
    int jump_three;
    int three_count;
}; // 用来描述某个点能造成多少强威胁

typedef struct
{
    int r;
    int c;
    int score;
} ScoredPoint;

static int scored_point_cmp_desc(const void *a, const void *b)
{
    const ScoredPoint *pa = (const ScoredPoint *)a;
    const ScoredPoint *pb = (const ScoredPoint *)b;
    return pb->score - pa->score;
}

static int scored_move_cmp_desc(const void *a, const void *b)
{
    const ScoredMove *pa = (const ScoredMove *)a;
    const ScoredMove *pb = (const ScoredMove *)b;
    return pb->score - pa->score;
}

static void add_unique_move(Move *list, int *count, int r, int c, int max_count)
{
    if (*count >= max_count)
        return;
    for (int i = 0; i < *count; i++)
        if (list[i].r == r && list[i].c == c)
            return;
    list[*count].r = r;
    list[*count].c = c;
    list[*count].threat = 0;
    (*count)++;
}

// 落子后，计算fork的强度
static int fork_strength_after_move(int r, int c, int color, const PatternStat *ps, ForkInfo *info)
{
    int win_pts[8][2];
    int win_cnt = collect_immediate_wins_local(color, r, c, 4, win_pts, 8);
    int three_strong = ps->live_three + ps->jump_three;
    int three_any = three_strong + (ps->sleep_three > 0 ? 1 : 0);
    int fork = 0;

    /// 至少两个必赢点
    if (win_cnt >= 2)
        fork += FORK_DOUBLE_WIN_BONUS;
    // 一个
    else if (win_cnt == 1)
        fork += FORK_WIN_BONUS;

    // 多杀
    if (win_cnt >= 2)
        fork += FORK_DOUBLE_FOUR_BONUS;
    if (ps->rush_four > 0 && three_any > 0)
        fork += FORK_FOUR_THREE_BONUS;
    if (ps->live_four > 0 && three_any > 0)
        fork += FORK_FOUR_THREE_BONUS;
    if (three_any >= 2)
        fork += FORK_DOUBLE_THREE_BONUS;

    if (ps->live_four > 0)
        fork += 60000;
    if (ps->rush_four > 0)
        fork += 30000;
    if (three_any > 0)
        fork += 20000;

    if (info)
    {
        info->win_count = win_cnt;
        info->live_four = ps->live_four;
        info->rush_four = ps->rush_four;
        info->live_three = ps->live_three;
        info->jump_three = ps->jump_three;
        info->three_count = three_any;
    }
    return fork;
}

// 对候选点做分析
static int fork_strength_for_move(int r, int c, int color, ForkInfo *info)
{
    if (!is_in_board(r, c) || board[r][c] != EMPTY || !is_legal_move(r, c, color))
        return -INF_SCORE;

    board[r][c] = color;
    PatternStat stat;
    memset(&stat, 0, sizeof(PatternStat));
    analyze_point_shapes(r, c, color, &stat);
    int fork = fork_strength_after_move(r, c, color, &stat, info);
    board[r][c] = EMPTY;
    return fork;
}

// 加一圈中心环候选点，鼓励换战场
// 启发式，避免局部打转
static void add_center_ring_points(int color, int out[][2], int *count, int max_count)
{
    int center = SIZE / 2;
    int min_dist = 2;
    int max_dist = 3;
    for (int dr = -max_dist; dr <= max_dist; dr++)
    {
        for (int dc = -max_dist; dc <= max_dist; dc++)
        {
            int dist = abs(dr) > abs(dc) ? abs(dr) : abs(dc);
            if (dist < min_dist || dist > max_dist)
                continue;
            int r = center + dr;
            int c = center + dc;
            if (!is_in_board(r, c))
                continue;
            if (board[r][c] != EMPTY)
                continue;
            if (!is_legal_move(r, c, color))
                continue;
            add_unique_point(out, count, r, c, max_count);
        }
    }
}

// 按照强制优先级，从高到低，收集候选点
static int collect_forced_points(int color, int radius, int out[][2], int max_out)
{
    int count = 0;
    int opp = opposite_color(color);

    // 及时赢面
    int wins[SIZE * SIZE][2];
    int win_cnt = collect_immediate_wins(color, wins, SIZE * SIZE);
    for (int i = 0; i < win_cnt; i++)
        add_unique_point(out, &count, wins[i][0], wins[i][1], max_out);

    int opp_wins[SIZE * SIZE][2];
    int opp_cnt = collect_immediate_wins(opp, opp_wins, SIZE * SIZE);
    for (int i = 0; i < opp_cnt; i++)
        add_unique_point(out, &count, opp_wins[i][0], opp_wins[i][1], max_out);

    // 四-进攻
    int live4_cnt = collect_immediate_live_four(color, wins, SIZE * SIZE);
    for (int i = 0; i < live4_cnt; i++)
        add_unique_point(out, &count, wins[i][0], wins[i][1], max_out);

    int rush4_cnt = collect_immediate_rush_four(color, wins, SIZE * SIZE);
    for (int i = 0; i < rush4_cnt; i++)
        add_unique_point(out, &count, wins[i][0], wins[i][1], max_out);

    int opp_live4_cnt = collect_immediate_live_four(opp, opp_wins, SIZE * SIZE);
    for (int i = 0; i < opp_live4_cnt; i++)
        add_unique_point(out, &count, opp_wins[i][0], opp_wins[i][1], max_out);

    int opp_rush4_cnt = collect_immediate_rush_four(opp, opp_wins, SIZE * SIZE);
    for (int i = 0; i < opp_rush4_cnt; i++)
    {
        add_unique_point(out, &count, opp_wins[i][0], opp_wins[i][1], max_out);
    }
    int cand[SIZE * SIZE][2];
    int cand_cnt = generate_candidates_radius(color, radius + 1, cand);
    for (int i = 0; i < cand_cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (point_in_list(out, count, r, c))
            continue;

        ForkInfo info_opp;
        ForkInfo info_self;
        memset(&info_opp, 0, sizeof(ForkInfo));
        memset(&info_self, 0, sizeof(ForkInfo));
        int fork_opp = fork_strength_for_move(r, c, opp, &info_opp);
        int fork_self = fork_strength_for_move(r, c, color, &info_self);

        int opp_strong = (fork_opp >= FORK_BLOCK_THRESHOLD || info_opp.win_count >= 1 ||
                          info_opp.live_four > 0 || info_opp.rush_four > 0 ||
                          info_opp.three_count >= 2 || (info_opp.rush_four > 0 && info_opp.three_count > 0) ||
                          (info_opp.live_four > 0 && info_opp.three_count > 0) || info_opp.rush_four >= 2);
        int self_strong = (fork_self >= FORK_STRONG_THRESHOLD || info_self.win_count >= 1 ||
                           info_self.live_four > 0 || info_self.rush_four > 0 ||
                           info_self.three_count >= 2 || (info_self.rush_four > 0 && info_self.three_count > 0) ||
                           (info_self.live_four > 0 && info_self.three_count > 0) || info_self.rush_four >= 2);

        if (opp_strong || self_strong)
            add_unique_point(out, &count, r, c, max_out);
        if (count >= max_out)
            break;
    }

    int open3_added = 0;
    int open3_pts[SIZE * SIZE][2];
    int open3_cnt = collect_open_three_blocks(color, open3_pts, SIZE * SIZE);
    for (int i = 0; i < open3_cnt; i++)
    {
        int r = open3_pts[i][0];
        int c = open3_pts[i][1];
        if (!point_in_list(out, count, r, c))
        {
            add_unique_point(out, &count, r, c, max_out);
            open3_added++;
            if (count >= max_out)
                break;
        }
    }
    if (!g_root_log_done)
        g_last_open3_blocks = open3_added;
    return count;
}

// 普通候选点
static int collect_kill_threat_moves(int color, int out[][2], int max_out)
{
    if (max_out <= 0)
        return 0;
    int count = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (board[r][c] != EMPTY)
                continue;
            if (!is_legal_move(r, c, color))
                continue;
            board[r][c] = color;
            PatternStat ps;
            ForkInfo info;
            memset(&ps, 0, sizeof(PatternStat));
            memset(&info, 0, sizeof(ForkInfo));
            analyze_point_shapes(r, c, color, &ps);
            fork_strength_after_move(r, c, color, &ps, &info);
            board[r][c] = EMPTY;
            int threat = 0;
            if (info.win_count >= 1)
                threat = 1;
            else if (info.rush_four > 0 && info.three_count > 0)
                threat = 1;
            else if (info.live_four > 0 && info.three_count > 0)
                threat = 1;
            else if (info.rush_four >= 2)
                threat = 1;
            else if (info.three_count >= 2)
                threat = 1;
            else if (ps.live_four > 0 || ps.rush_four > 0)
                threat = 1;
            if (threat)
            {
                out[count][0] = r;
                out[count][1] = c;
                count++;
                if (count >= max_out)
                    return count;
            }
        }
    }
    return count;
}

static int score_points_list(const int pts[][2], int cnt, int color, ScoredMove out[], int max_out)
{
    int out_cnt = 0;
    for (int i = 0; i < cnt && out_cnt < max_out; i++)
    {
        int r = pts[i][0];
        int c = pts[i][1];
        int s = score_move(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;
        out[out_cnt].r = r;
        out[out_cnt].c = c;
        out[out_cnt].score = s;
        out_cnt++;
    }
    return out_cnt;
}

static int collect_normal_points(int color, int radius, const int forced_pts[][2], int forced_cnt,
                                 int out[][2], int max_out)
{
    int temp[SIZE * SIZE][2];
    int temp_cnt = 0;

    int cand[SIZE * SIZE][2];
    int cand_cnt = generate_candidates_radius(color, radius, cand);
    int center_r = SIZE / 2, center_c = SIZE / 2, stone_cnt = 0;
    compute_board_centroid(&center_r, &center_c, &stone_cnt);
    const int FAR_DIST = 5;
    const int FAR_NEI_MIN = 2;
    for (int i = 0; i < cand_cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (point_in_list(forced_pts, forced_cnt, r, c))
            continue;
        if (stone_cnt > 0)
        {
            int dist = abs(r - center_r);
            if (abs(c - center_c) > dist)
                dist = abs(c - center_c);
            int local_all = count_neighbors_radius(r, c, BLACK, 2) + count_neighbors_radius(r, c, WHITE, 2);
            if (dist > FAR_DIST && local_all < FAR_NEI_MIN)
            {
                PatternStat stat;
                int threat = threat_level_at(r, c, color, &stat);
                if (threat <= 0)
                {
                    ForkInfo info;
                    memset(&info, 0, sizeof(ForkInfo));
                    int fork = fork_strength_for_move(r, c, color, &info);
                    if (fork < FORK_WEAK_THRESHOLD && info.three_count == 0 &&
                        info.rush_four == 0 && info.live_four == 0)
                        continue;
                }
            }
        }
        add_unique_point(temp, &temp_cnt, r, c, SIZE * SIZE);
    }

    // fork候选点
    Move fork_moves[MAX_FORK_CANDS];
    int fork_cnt = collect_fork_candidates(color, radius + 1, fork_moves, MAX_FORK_CANDS);
    for (int i = 0; i < fork_cnt; i++)
    {
        int r = fork_moves[i].r;
        int c = fork_moves[i].c;
        if (point_in_list(forced_pts, forced_cnt, r, c))
            continue;
        add_unique_point(temp, &temp_cnt, r, c, SIZE * SIZE);
    }

    // 中心环
    int center_pts[64][2];
    int center_cnt = 0;
    add_center_ring_points(color, center_pts, &center_cnt, 64);
    for (int i = 0; i < center_cnt; i++)
    {
        int r = center_pts[i][0];
        int c = center_pts[i][1];
        if (point_in_list(forced_pts, forced_cnt, r, c))
            continue;
        add_unique_point(temp, &temp_cnt, r, c, SIZE * SIZE);
    }

    // top-K
    ScoredPoint scored[SIZE * SIZE];
    int scnt = 0;
    for (int i = 0; i < temp_cnt; i++)
    {
        int r = temp[i][0];
        int c = temp[i][1];
        int s = score_move(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;
        scored[scnt].r = r;
        scored[scnt].c = c;
        scored[scnt].score = s;
        scnt++;
    }
    qsort(scored, scnt, sizeof(ScoredPoint), scored_point_cmp_desc);
    int limit = (scnt < max_out) ? scnt : max_out;
    for (int i = 0; i < limit; i++)
    {
        out[i][0] = scored[i].r;
        out[i][1] = scored[i].c;
    }
    return limit;
}

static int collect_normal_scored_points(int color, int radius, const int forced_pts[][2], int forced_cnt,
                                        ScoredMove out[], int max_out)
{
    int temp[SIZE * SIZE][2];
    int temp_cnt = 0;

    int cand[SIZE * SIZE][2];
    int cand_cnt = generate_candidates_radius(color, radius, cand);
    int center_r = SIZE / 2, center_c = SIZE / 2, stone_cnt = 0;
    compute_board_centroid(&center_r, &center_c, &stone_cnt);
    const int FAR_DIST = 5;
    const int FAR_NEI_MIN = 2;
    for (int i = 0; i < cand_cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (point_in_list(forced_pts, forced_cnt, r, c))
            continue;
        if (stone_cnt > 0)
        {
            int dist = abs(r - center_r);
            if (abs(c - center_c) > dist)
                dist = abs(c - center_c);
            int local_all = count_neighbors_radius(r, c, BLACK, 2) + count_neighbors_radius(r, c, WHITE, 2);
            if (dist > FAR_DIST && local_all < FAR_NEI_MIN)
            {
                PatternStat stat;
                int threat = threat_level_at(r, c, color, &stat);
                if (threat <= 0)
                {
                    ForkInfo info;
                    memset(&info, 0, sizeof(ForkInfo));
                    int fork = fork_strength_for_move(r, c, color, &info);
                    if (fork < FORK_WEAK_THRESHOLD && info.three_count == 0 &&
                        info.rush_four == 0 && info.live_four == 0)
                        continue;
                }
            }
        }
        add_unique_point(temp, &temp_cnt, r, c, SIZE * SIZE);
    }

    Move fork_moves[MAX_FORK_CANDS];
    int fork_cnt = collect_fork_candidates(color, radius + 1, fork_moves, MAX_FORK_CANDS);
    for (int i = 0; i < fork_cnt; i++)
    {
        int r = fork_moves[i].r;
        int c = fork_moves[i].c;
        if (point_in_list(forced_pts, forced_cnt, r, c))
            continue;
        add_unique_point(temp, &temp_cnt, r, c, SIZE * SIZE);
    }

    int center_pts[64][2];
    int center_cnt = 0;
    add_center_ring_points(color, center_pts, &center_cnt, 64);
    for (int i = 0; i < center_cnt; i++)
    {
        int r = center_pts[i][0];
        int c = center_pts[i][1];
        if (point_in_list(forced_pts, forced_cnt, r, c))
            continue;
        add_unique_point(temp, &temp_cnt, r, c, SIZE * SIZE);
    }

    ScoredMove scored[SIZE * SIZE];
    int scnt = 0;
    for (int i = 0; i < temp_cnt; i++)
    {
        int r = temp[i][0];
        int c = temp[i][1];
        int s = score_move(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;
        scored[scnt].r = r;
        scored[scnt].c = c;
        scored[scnt].score = s;
        scnt++;
    }
    return select_top_moves(scored, scnt, out, max_out);
}

// 单点启发式打分
int score_move(int r, int c, int color)
{
    g_calls_score_move++;
    if (!is_in_board(r, c) || !is_legal_move(r, c, color))
        return -INF_SCORE;

    int opp = opposite_color(color);
    int attack = 0;
    int defense = 0;
    int fork = 0;
    int def_fork = 0;
    int local_all = 0;
    int def_urgent = 0;

    // Attack score
    board[r][c] = color;
    if (five_check(r, c, color))
    {
        board[r][c] = EMPTY;
        return INF_SCORE;
    }
    PatternStat ps;
    ForkInfo finfo;
    memset(&ps, 0, sizeof(PatternStat));
    memset(&finfo, 0, sizeof(ForkInfo));
    analyze_point_shapes(r, c, color, &ps);
    attack = score_patterns(&ps);
    fork = fork_strength_after_move(r, c, color, &ps, &finfo);
    if ((ps.live_three + ps.jump_three) > 0 && has_strong_followup(r, c, color))
        attack += STRONG_THREE_BONUS;
    if (ps.live_three > 0 && ps.sleep_three > 0)
        attack += STRONG_THREE_BONUS;
    else if ((ps.live_three + ps.jump_three + ps.sleep_three) >= 2)
        attack += STRONG_THREE_BONUS / 2;
    if (finfo.win_count >= 2)
    {
        board[r][c] = EMPTY;
        return INF_SCORE - 1;
    }

    int local_own = count_neighbors_radius(r, c, color, 2);
    int local_opp = count_neighbors_radius(r, c, opp, 2);
    local_all = local_own + local_opp;
    attack += local_own * LOCAL_OWN_WEIGHT + local_all * LOCAL_ALL_WEIGHT;
    attack += pos_value(r, c);
    if (local_all == 0)
        attack -= LOCAL_ISOLATED_PENALTY;
    board[r][c] = EMPTY;

    // Defense score
    board[r][c] = opp;
    if (five_check(r, c, opp))
    {
        defense = INF_SCORE / 2;
        def_fork = FORK_WIN_BONUS;
        def_urgent = 1;
    }
    else
    {
        PatternStat ps2;
        ForkInfo dinfo;
        memset(&ps2, 0, sizeof(PatternStat));
        memset(&dinfo, 0, sizeof(ForkInfo));
        analyze_point_shapes(r, c, opp, &ps2);
        defense = score_patterns(&ps2);
        def_fork = fork_strength_after_move(r, c, opp, &ps2, &dinfo);
        if (dinfo.win_count >= 2)
        {
            defense = INF_SCORE / 2;
            def_fork = FORK_DOUBLE_WIN_BONUS;
            def_urgent = 1;
        }
        else
        {
            int def_three_strong = ps2.live_three + ps2.jump_three;
            int def_three_any = def_three_strong + (ps2.sleep_three > 0 ? 1 : 0);
            int fork_threat = 0;
            if ((dinfo.live_four > 0 && def_three_any > 0) ||
                (dinfo.rush_four > 0 && def_three_any > 0) ||
                (dinfo.rush_four >= 2) ||
                (def_three_strong >= 2) ||
                (def_three_any >= 2 && ps2.sleep_three > 0))
                fork_threat = 1;
            if (fork_threat)
            {
                if (defense < STRONG_THREE_BONUS / 2)
                    defense = STRONG_THREE_BONUS / 2;
                if (def_fork < FORK_DOUBLE_THREE_BONUS)
                    def_fork = FORK_DOUBLE_THREE_BONUS;
                def_urgent = 1;
            }
            if (ps2.live_four > 0 || ps2.rush_four > 0 ||
                def_fork >= FORK_BLOCK_THRESHOLD || def_three_strong >= 2 ||
                (ps2.rush_four > 0 && def_three_any > 0))
            {
                def_urgent = 1;
            }
            if (!def_urgent &&
                ps2.live_four == 0 && ps2.rush_four == 0 &&
                ps2.live_three == 0 && ps2.jump_three == 0 &&
                ps2.sleep_three > 0 && dinfo.win_count == 0)
            {
                int reduced = ps2.sleep_three * 500 + ps2.live_two * 200 + ps2.sleep_two * 100;
                if (reduced < defense)
                    defense = reduced;
            }
        }
    }
    board[r][c] = EMPTY;

    // 动态调整权重
    int w_attack = 10;
    int w_def = 8;
    int ai_color = get_ai_color();
    if (color == ai_color)
    {
        if (color == BLACK)
        {
            w_attack = 13;
            w_def = 7;
        }
        else
        {
            if (move_count < 10)
            {
                w_attack = 10;
                w_def = 10;
            }
            else if (move_count < 20)
            {
                w_attack = 11;
                w_def = 9;
            }
            else
            {
                w_attack = 12;
                w_def = 8;
            }
        }
    }
    else
    {
        w_attack = 10;
        w_def = 10;
    }
    if (def_urgent)
    {
        if (w_def < w_attack)
            w_def = w_attack;
        if (w_def < 11)
            w_def = 11;
    }

    long long score_ll = (long long)(attack + fork) * w_attack +
                         (long long)(defense + def_fork) * w_def;
    int score = (int)(score_ll / 10);

    int penalty = 0;
    if (color == get_ai_color())
    {
        int dir = direction_from_last_ai(color, r, c);
        if (dir >= 0 && dir == ai_last_dir[color] && ai_stag_count[color] >= DIR_STAG_LIMIT)
            penalty = DIR_PENALTY_BASE + DIR_PENALTY_STEP * (ai_stag_count[color] - DIR_STAG_LIMIT + 1);
    }
    int strong_move = (fork >= FORK_STRONG_THRESHOLD ||
                       def_fork >= FORK_BLOCK_THRESHOLD ||
                       def_urgent ||
                       attack >= INF_SCORE / 2);
    if (strong_move)
        penalty = 0;
    score -= penalty;

    if (g_enable_diversity && !strong_move && local_all >= 3)
        score += STALEMATE_DENSE_BONUS;
    if (g_enable_diversity && !strong_move)
        score += (r * 17 + c * 31) % STALEMATE_JITTER;

    return score;
}

// 对于color来讲，当前局面是否有利？
int evaluate_position(int color)
{
    g_calls_evaluate_position++;
    int opp = opposite_color(color);
    // 一方已经成五
    if (last_row_black >= 0 && five_check(last_row_black, last_col_black, BLACK))
        return (color == BLACK) ? INF_SCORE : -INF_SCORE;
    if (last_row_white >= 0 && five_check(last_row_white, last_col_white, WHITE))
        return (color == WHITE) ? INF_SCORE : -INF_SCORE;

    int last_r = -1, last_c = -1;
    get_last_move(&last_r, &last_c, NULL);

    // 我方半径4内立即成五
    int wins[2][2];
    if (collect_immediate_wins_local(color, last_r, last_c, 4, wins, 1) > 0)
        return INF_SCORE / 2;

    // 敌方成五
    int opp_win_cnt = collect_immediate_wins_local(opp, last_r, last_c, 4, wins, 2);
    if (opp_win_cnt >= 2)
        return -INF_SCORE / 2;
    if (opp_win_cnt == 1)
        return -INF_SCORE / 4;

    int radius = compute_dynamic_radius(color, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(color, radius, forced_pts, SIZE * SIZE);
    int normal_pts[SIZE * SIZE][2];
    int normal_cnt = collect_normal_points(color, radius, forced_pts, forced_cnt, normal_pts, MAX_NORMAL_MOVES);

    int all_pts[SIZE * SIZE][2];
    int total = 0;
    for (int i = 0; i < forced_cnt; i++)
        add_unique_point(all_pts, &total, forced_pts[i][0], forced_pts[i][1], SIZE * SIZE);
    for (int i = 0; i < normal_cnt; i++)
        add_unique_point(all_pts, &total, normal_pts[i][0], normal_pts[i][1], SIZE * SIZE);

    if (total == 0)
        return 0;

    // 在候选点上，分别找我方最强两手和敌方最强两手
    int my1 = -INF_SCORE, my2 = -INF_SCORE;
    int op1 = -INF_SCORE, op2 = -INF_SCORE;
    for (int i = 0; i < total; i++)
    {
        int r = all_pts[i][0];
        int c = all_pts[i][1];
        int s_my = score_move(r, c, color);
        if (s_my > my1)
        {
            my2 = my1;
            my1 = s_my;
        }
        else if (s_my > my2)
        {
            my2 = s_my;
        }

        int s_op = score_move(r, c, opp);
        if (s_op > op1)
        {
            op2 = op1;
            op1 = s_op;
        }
        else if (s_op > op2)
        {
            op2 = s_op;
        }
    }

    int my = my1 + my2 / 2; // 加权，考虑次手
    int op = op1 + op2 / 2;
    int eval = my - op;
    if (eval > INF_SCORE)
        eval = INF_SCORE;
    if (eval < -INF_SCORE)
        eval = -INF_SCORE;
    return eval;
}

// 从fork里找最强的几个
static int collect_fork_candidates(int color, int radius, Move out[], int max_out)
{
    int cand[SIZE * SIZE][2];
    int cnt = generate_candidates_radius(color, radius, cand);
    ScoredPoint scored[SIZE * SIZE];
    int scnt = 0;
    for (int i = 0; i < cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        ForkInfo info;
        memset(&info, 0, sizeof(ForkInfo));
        int fork = fork_strength_for_move(r, c, color, &info);
        if (fork <= 0 && info.win_count == 0 && info.three_count == 0 && info.rush_four == 0 && info.live_four == 0) // 没威胁
            continue;
        scored[scnt].r = r;
        scored[scnt].c = c;
        scored[scnt].score = fork;
        scnt++;
    }
    qsort(scored, scnt, sizeof(ScoredPoint), scored_point_cmp_desc);
    int limit = (scnt < max_out) ? scnt : max_out;
    for (int i = 0; i < limit; i++)
    {
        out[i].r = scored[i].r;
        out[i].c = scored[i].c;
        out[i].threat = -1;
    }
    return limit;
}

/*
 * 威胁空间
 * 返回1代表有必赢手段
 */
int search_forced_win(int color, int depth, int *best_move)
{
    g_nodes_kill++;
    if (g_nodes_kill > g_kill_node_limit)
        return 0;
    if (g_kill_time_budget_ns > 0 && now_ns() - g_kill_start_ns > g_kill_time_budget_ns)
        return 0;
    int opp_color = opposite_color(color);
    if (depth <= 0)
        return 0;

    int win_pos[2];
    if (find_immediate_win(color, win_pos))
    {
        if (best_move)
        {
            best_move[0] = win_pos[0];
            best_move[1] = win_pos[1];
        }
        return 1;
    }

    Move atk_moves[SIZE * SIZE];
    TICK(t_attack_ns);
    int atk_cnt = generate_attack_moves(color, atk_moves, SIZE * SIZE);
    g_kill_attack_ns += TOCK(t_attack_ns);
    g_kill_attack_calls++;
    g_kill_attack_moves += atk_cnt;

    Move fork_moves[MAX_FORK_CANDS];
    int fork_cnt = collect_fork_candidates(color, 3, fork_moves, MAX_FORK_CANDS);
    for (int i = 0; i < fork_cnt; i++)
        add_unique_move(atk_moves, &atk_cnt, fork_moves[i].r, fork_moves[i].c, SIZE * SIZE);

    if (atk_cnt < RELAX_KILL_MOVES && depth >= 2)
    {
        // Multi-source relax: top score + fork + center ring.
        //
        int cand[SIZE * SIZE][2];
        int cnt = generate_candidates_radius(color, 3, cand);
        ScoredPoint scored[SIZE * SIZE];
        int scnt = 0;
        for (int i = 0; i < cnt; i++)
        {
            int r = cand[i][0];
            int c = cand[i][1];
            int s = score_move(r, c, color);
            if (s <= -INF_SCORE / 2)
                continue;
            scored[scnt].r = r;
            scored[scnt].c = c;
            scored[scnt].score = s;
            scnt++;
        }
        qsort(scored, scnt, sizeof(ScoredPoint), scored_point_cmp_desc);
        int limit = scnt < RELAX_KILL_MOVES ? scnt : RELAX_KILL_MOVES;
        for (int i = 0; i < limit; i++)
            add_unique_move(atk_moves, &atk_cnt, scored[i].r, scored[i].c, SIZE * SIZE);

        for (int i = 0; i < fork_cnt; i++)
            add_unique_move(atk_moves, &atk_cnt, fork_moves[i].r, fork_moves[i].c, SIZE * SIZE);

        int center_pts[64][2];
        int center_cnt = 0;
        add_center_ring_points(color, center_pts, &center_cnt, 64);
        for (int i = 0; i < center_cnt; i++)
            add_unique_move(atk_moves, &atk_cnt, center_pts[i][0], center_pts[i][1], SIZE * SIZE);
    }

    for (int i = 0; i < atk_cnt; i++)
    {
        if (g_kill_time_budget_ns > 0 && now_ns() - g_kill_start_ns > g_kill_time_budget_ns)
            return 0;
        int r = atk_moves[i].r;
        int c = atk_moves[i].c;
        kill_apply(r, c, color);

        // 不能让对手立马赢了
        if (collect_immediate_wins_local(opp_color, r, c, 4, NULL, 1) > 0)
        {
            kill_undo(r, c);
            continue;
        }

        Move def_moves[SIZE * SIZE];
        TICK(t_def_ns);
        int def_cnt = generate_forced_defenses(color, opp_color, r, c, def_moves, SIZE * SIZE);
        g_kill_defense_ns += TOCK(t_def_ns);
        g_kill_defense_calls++;
        if (def_cnt > 0)
            g_kill_defense_moves += def_cnt;
        if (def_cnt == 0)
        {
            kill_undo(r, c);
            if (best_move)
            {
                best_move[0] = r;
                best_move[1] = c;
            }
            return 1;
        }
        if (def_cnt < 0)
        {
            kill_undo(r, c);
            continue;
        }
        if (def_cnt > 1)
        {
            int defender_wins = 0;
            int placed_r[SIZE * SIZE];
            int placed_c[SIZE * SIZE];
            int placed = 0;
            for (int j = 0; j < def_cnt; j++)
            {
                if (g_kill_time_budget_ns > 0 && now_ns() - g_kill_start_ns > g_kill_time_budget_ns)
                {
                    for (int k = 0; k < placed; k++)
                        kill_undo(placed_r[k], placed_c[k]);
                    kill_undo(r, c);
                    return 0;
                }
                int dr = def_moves[j].r;
                int dc = def_moves[j].c;
                if (!is_in_board(dr, dc))
                    continue;
                if (board[dr][dc] != EMPTY)
                    continue;
                if (!is_legal_move(dr, dc, opp_color))
                    continue;
                kill_apply(dr, dc, opp_color);
                placed_r[placed] = dr;
                placed_c[placed] = dc;
                placed++;
                // 防守一手成五，直接是反杀
                if (five_check(dr, dc, opp_color))
                    defender_wins = 1;
            }
            int res = 0;
            if (!defender_wins)
                res = search_forced_win(color, depth - 1, NULL);
            for (int j = 0; j < placed; j++)
                kill_undo(placed_r[j], placed_c[j]);
            kill_undo(r, c);
            if (res)
            {
                if (best_move)
                {
                    best_move[0] = r;
                    best_move[1] = c;
                }
                return 1;
            }
            continue;
        }

        int all_fail = 1;
        for (int j = 0; j < def_cnt; j++)
        {
            if (g_kill_time_budget_ns > 0 && now_ns() - g_kill_start_ns > g_kill_time_budget_ns)
            {
                kill_undo(r, c);
                return 0;
            }
            int dr = def_moves[j].r;
            int dc = def_moves[j].c;
            if (!is_legal_move(dr, dc, opp_color))
                continue;
            kill_apply(dr, dc, opp_color);
            if (five_check(dr, dc, opp_color))
            {
                kill_undo(dr, dc);
                all_fail = 0; // 这条防守直接反杀，attack 失败
                break;
            }
            int res = search_forced_win(color, depth - 1, NULL);
            kill_undo(dr, dc);
            if (!res)
            {
                all_fail = 0;
                break;
            }
        }
        kill_undo(r, c);
        if (all_fail)
        {
            if (best_move)
            {
                best_move[0] = r;
                best_move[1] = c;
            }
            return 1;
        }
    }
    return 0;
}

// top - k
static int select_top_moves(const ScoredMove *in, int n, ScoredMove *out, int k)
{
    int m = 0;
    for (int i = 0; i < n; i++)
    {
        int s = in[i].score;
        if (m == k && s <= out[m - 1].score)
            continue;
        int pos = m;
        while (pos > 0 && out[pos - 1].score < s)
            pos--;
        if (m < k)
        {
            for (int j = m; j > pos; j--)
                out[j] = out[j - 1];
            out[pos] = in[i];
            m++;
        }
        else
        {
            for (int j = k - 1; j > pos; j--)
                out[j] = out[j - 1];
            out[pos] = in[i];
        }
    }
    return m;
}

static inline int eval_for_root(int side_to_move, int root_color)
{
    int e = evaluate_position(side_to_move); // 对 side_to_move 有利为正
    return (side_to_move == root_color) ? e : -e;
}

// Alpha-beta minimax with a shallow quiescence extension.
static int minimax_impl(int color, int depth, int alpha, int beta, int root_color, int root_depth,
                        int last_r, int last_c, int pv_r, int pv_c, int allow_ext, int *best_move)
{
    g_nodes_minimax++;
    if (g_minimax_node_limit > 0 && g_nodes_minimax >= g_minimax_node_limit)
    {
        g_timeup = 1;
        return eval_for_root(color, root_color);
    }
    if (g_timeup)
        return eval_for_root(color, root_color);
    if ((g_nodes_minimax & (TIME_CHECK_INTERVAL - 1)) == 0)
    {
        if (now_ns() >= g_time_deadline_ns)
        {
            g_timeup = 1;
            return eval_for_root(color, root_color);
        }
    }
    if (last_r >= 0 && last_c >= 0)
    {
        int last_player = opposite_color(color);
        if (five_check(last_r, last_c, last_player))
            return (last_player == root_color) ? (INF_SCORE - depth) : (-INF_SCORE + depth);
    }

    if (depth <= 0)
    {
        if (allow_ext && has_urgent_threat(last_r, last_c))
            return minimax_impl(color, 1, alpha, beta, root_color, root_depth, last_r, last_c, -1, -1, 0, best_move);
        // return evaluate_position(root_color);
        return eval_for_root(color, root_color);
    }

    if (depth != root_depth)
    {
        pv_r = -1;
        pv_c = -1;
    }

    int alpha0 = alpha;
    int beta0 = beta;
    int tt_r = -1;
    int tt_c = -1;
    TTEntry *tte = &tt_table[g_zobrist_key & TT_MASK];
    g_tt_probe_calls++;
    if (tte->key == g_zobrist_key)
    {
        g_tt_hits++;
        tt_r = tte->best_r;
        tt_c = tte->best_c;
        if (tte->depth >= depth)
        {
            if (tte->flag == TT_EXACT)
            {
                g_tt_cut_returns++;
                return tte->value;
            }
            if (tte->flag == TT_LOWER && tte->value > alpha)
                alpha = tte->value;
            else if (tte->flag == TT_UPPER && tte->value < beta)
                beta = tte->value;
            if (alpha >= beta)
            {
                g_tt_cut_returns++;
                return tte->value;
            }
        }
    }

    if (depth == root_depth && color == root_color && !root_kill_checked && !g_skip_kill)
    {
        int kill_move[2];
        if (g_kill_depth > 0 && search_forced_win(color, g_kill_depth, kill_move))
        {
            if (best_move)
            {
                best_move[0] = kill_move[0];
                best_move[1] = kill_move[1];
            }
            return INF_SCORE - depth;
        }
    }

    int radius = compute_dynamic_radius(color, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(color, radius, forced_pts, SIZE * SIZE);
    if (depth == root_depth && color == root_color)
    {
        int kill_pts[SIZE * SIZE][2];
        int kill_cnt = collect_kill_threat_moves(color, kill_pts, SIZE * SIZE);
        for (int i = 0; i < kill_cnt; i++)
            add_unique_point(forced_pts, &forced_cnt, kill_pts[i][0], kill_pts[i][1], SIZE * SIZE);
    }
    ScoredMove forced_scored[SIZE * SIZE];
    int forced_scored_cnt = score_points_list(forced_pts, forced_cnt, color, forced_scored, SIZE * SIZE);
    ScoredMove normal_scored[SIZE * SIZE];
    int normal_cnt = collect_normal_scored_points(color, radius, forced_pts, forced_cnt, normal_scored, MAX_NORMAL_MOVES);

    ScoredMove top_moves[SIZE * SIZE];
    int limit = 0;
    for (int i = 0; i < forced_scored_cnt; i++)
    {
        int r = forced_scored[i].r;
        int c = forced_scored[i].c;
        int s = forced_scored[i].score;
        if (depth == root_depth && color == root_color)
        {
            s += g_hint_bonus[r][c];
            s -= danger_after_move(color, r, c);
        }
        if (r == tt_r && c == tt_c)
            s += TT_MOVE_BONUS;
        s += killer_bonus_at(depth, r, c);
        s += history_score[color][r][c];
        if (pv_r >= 0 && pv_c >= 0 && r == pv_r && c == pv_c)
            s += INF_SCORE / 8;
        top_moves[limit].r = r;
        top_moves[limit].c = c;
        top_moves[limit].score = s;
        limit++;
    }
    for (int i = 0; i < normal_cnt; i++)
    {
        int r = normal_scored[i].r;
        int c = normal_scored[i].c;
        int s = normal_scored[i].score;
        if (depth == root_depth && color == root_color)
        {
            s += g_hint_bonus[r][c];
            s -= danger_after_move(color, r, c);
        }
        if (r == tt_r && c == tt_c)
            s += TT_MOVE_BONUS;
        s += killer_bonus_at(depth, r, c);
        s += history_score[color][r][c];
        if (pv_r >= 0 && pv_c >= 0 && r == pv_r && c == pv_c)
            s += INF_SCORE / 8;
        top_moves[limit].r = r;
        top_moves[limit].c = c;
        top_moves[limit].score = s;
        limit++;
    }
    if (limit == 0)
        return eval_for_root(color, root_color);

    qsort(top_moves, limit, sizeof(ScoredMove), scored_move_cmp_desc);

    int pv_idx = -1;
    if (pv_r >= 0 && pv_c >= 0)
    {
        for (int i = 0; i < limit; i++)
        {
            if (top_moves[i].r == pv_r && top_moves[i].c == pv_c)
            {
                pv_idx = i;
                break;
            }
        }
    }
    if (pv_idx > 0)
    {
        ScoredMove tmp = top_moves[0];
        top_moves[0] = top_moves[pv_idx];
        top_moves[pv_idx] = tmp;
    }
    else if (tt_r >= 0 && tt_c >= 0)
    {
        int tt_idx = -1;
        for (int i = 0; i < limit; i++)
        {
            if (top_moves[i].r == tt_r && top_moves[i].c == tt_c)
            {
                tt_idx = i;
                break;
            }
        }
        if (tt_idx > 0)
        {
            ScoredMove tmp = top_moves[0];
            top_moves[0] = top_moves[tt_idx];
            top_moves[tt_idx] = tmp;
        }
    }

    if (depth == root_depth && color == root_color && !g_root_log_done)
    {
        g_root_log_done = 1;
        printf("[AI-ROOT] depth=%d time_budget=%dms forced=%d normal=%d total=%d open3_blocks=%d root_hash=0x%016llx\n",
               depth, MAX_THINK_MS, forced_cnt, normal_cnt, limit, g_last_open3_blocks, (unsigned long long)g_zobrist_key);
    }

    int maximizing = (color == root_color);
    int best = maximizing ? -INF_SCORE : INF_SCORE;
    int local_best_r = -1;
    int local_best_c = -1;

    for (int i = 0; i < limit; i++)
    {
        int r = top_moves[i].r;
        int c = top_moves[i].c;

        uint64_t root_hash = g_zobrist_key;

        int prev_turn = turn;
        int prev_last_row_black = last_row_black;
        int prev_last_col_black = last_col_black;
        int prev_last_row_white = last_row_white;
        int prev_last_col_white = last_col_white;
        int prev_last_color = last_color;

        hash_make_move(r, c, color);
        if (color == BLACK)
        {
            last_row_black = r;
            last_col_black = c;
        }
        else
        {
            last_row_white = r;
            last_col_white = c;
        }
        last_color = color;
        turn = opposite_color(color);

        if (depth == root_depth && color == root_color && g_root_log_child_count < 5)
        {
            uint64_t expected = root_hash ^ zobrist[r][c][color] ^ zobrist_side_key;
            printf("[AI-ROOT-CHILD] %d move=%d%c hash=0x%016llx expected=0x%016llx\n",
                   g_root_log_child_count + 1, 15 - r, (char)('a' + c),
                   (unsigned long long)g_zobrist_key, (unsigned long long)expected);
            g_root_log_child_count++;
        }

        int val;
        int opp = opposite_color(color);
        int opp_wins[2][2];
        int opp_win_cnt = collect_immediate_wins_local(opp, r, c, 4, opp_wins, 2);
        if (five_check(r, c, color))
        {
            val = (color == root_color) ? (INF_SCORE - depth) : (-INF_SCORE + depth);
        }
        else if (opp_win_cnt > 0)
        {
            val = (opp == root_color) ? (INF_SCORE - depth) : (-INF_SCORE + depth);
        }
        else
        {
            if (i == 0)
            {
                val = minimax_impl(opp, depth - 1, alpha, beta, root_color, root_depth, r, c, -1, -1, allow_ext, NULL);
            }
            else
            {
                if (maximizing)
                {
                    val = minimax_impl(opp, depth - 1, alpha, alpha + 1, root_color, root_depth, r, c, -1, -1, allow_ext, NULL);
                    if (!g_timeup && val > alpha && val < beta)
                        val = minimax_impl(opp, depth - 1, alpha, beta, root_color, root_depth, r, c, -1, -1, allow_ext, NULL);
                }
                else
                {
                    val = minimax_impl(opp, depth - 1, beta - 1, beta, root_color, root_depth, r, c, -1, -1, allow_ext, NULL);
                    if (!g_timeup && val < beta && val > alpha)
                        val = minimax_impl(opp, depth - 1, alpha, beta, root_color, root_depth, r, c, -1, -1, allow_ext, NULL);
                }
            }
        }

        hash_unmake_move(r, c, color);
        turn = prev_turn;
        last_row_black = prev_last_row_black;
        last_col_black = prev_last_col_black;
        last_row_white = prev_last_row_white;
        last_col_white = prev_last_col_white;
        last_color = prev_last_color;

        if (g_timeup)
            break;

        if (maximizing)
        {
            if (val > best)
            {
                best = val;
                local_best_r = r;
                local_best_c = c;
                if (best_move)
                {
                    best_move[0] = r;
                    best_move[1] = c;
                }
            }
            if (best > alpha)
                alpha = best;
        }
        else
        {
            if (val < best)
            {
                best = val;
                local_best_r = r;
                local_best_c = c;
            }
            if (best < beta)
                beta = best;
        }

        if ((maximizing && best >= INF_SCORE - depth) ||
            (!maximizing && best <= -INF_SCORE + depth))
        {
            history_score[color][r][c] += depth * depth;
            break;
        }

        if (alpha >= beta)
        {
            history_score[color][r][c] += depth * depth;
            int d = depth;
            if (d >= MAX_PLY)
                d = MAX_PLY - 1;
            if (killer_moves[d][0][0] != r || killer_moves[d][0][1] != c)
            {
                killer_moves[d][1][0] = killer_moves[d][0][0];
                killer_moves[d][1][1] = killer_moves[d][0][1];
                killer_moves[d][0][0] = r;
                killer_moves[d][0][1] = c;
            }
            break;
        }
    }

    if (!g_timeup)
    {
        int flag = TT_EXACT;
        if (best <= alpha0)
            flag = TT_UPPER;
        else if (best >= beta0)
            flag = TT_LOWER;
        tt_store(g_zobrist_key, depth, best, flag, local_best_r, local_best_c);
    }
    return best;
}

int minimax(int color, int depth, int alpha, int beta, int *best_move)
{
    int last_r = -1, last_c = -1;
    get_last_move(&last_r, &last_c, NULL);

    int pv_r = -1, pv_c = -1;
    int best_score = evaluate_position(color);
    int best_local[2] = {-1, -1};
    g_timeup = 0;
    g_last_completed_depth = 0;
    {
        long long now = now_ns();
        if (g_time_deadline_ns <= 0 || g_time_deadline_ns < now)
            g_time_deadline_ns = now + (long long)MAX_THINK_MS * 1000000LL;
    }
    init_zobrist_once();
    g_zobrist_key = compute_zobrist_key();
    if (color == BLACK)
        g_zobrist_key ^= zobrist_side_key;

    int max_depth = depth;
    if (max_depth > 3)
        max_depth = 3;

    int stable_depth = 2;
    if (stable_depth > max_depth)
        stable_depth = max_depth;

    for (int d = 1; d <= stable_depth; d++)
    {
        g_tt_probe_calls = 0;
        g_tt_hits = 0;
        g_tt_cut_returns = 0;
        g_root_log_depth = d;
        g_root_log_done = 0;
        g_root_log_child_count = 0;
        int iter_best[2] = {-1, -1};
        int score = minimax_impl(color, d, alpha, beta, color, d, last_r, last_c, pv_r, pv_c, 1, iter_best);
        printf("[AI-TT] depth=%d probes=%lld hits=%lld cuts=%lld\n",
               d, g_tt_probe_calls, g_tt_hits, g_tt_cut_returns);
        if (g_timeup)
            break;
        best_score = score;
        if (iter_best[0] >= 0)
        {
            best_local[0] = iter_best[0];
            best_local[1] = iter_best[1];
            pv_r = iter_best[0];
            pv_c = iter_best[1];
        }
        g_last_completed_depth = d;
        if (best_score >= INF_SCORE - d)
            break;
    }
    if (!g_timeup && max_depth > stable_depth)
    {
        for (int d = stable_depth + 1; d <= max_depth; d++)
        {
            g_tt_probe_calls = 0;
            g_tt_hits = 0;
            g_tt_cut_returns = 0;
            g_root_log_depth = d;
            g_root_log_done = 0;
            g_root_log_child_count = 0;
            int iter_best[2] = {-1, -1};
            int score = minimax_impl(color, d, alpha, beta, color, d, last_r, last_c, pv_r, pv_c, 1, iter_best);
            printf("[AI-TT] depth=%d probes=%lld hits=%lld cuts=%lld\n",
                   d, g_tt_probe_calls, g_tt_hits, g_tt_cut_returns);
            if (g_timeup)
                break;
            best_score = score;
            if (iter_best[0] >= 0)
            {
                best_local[0] = iter_best[0];
                best_local[1] = iter_best[1];
                pv_r = iter_best[0];
                pv_c = iter_best[1];
            }
            g_last_completed_depth = d;
            if (best_score >= INF_SCORE - d)
                break;
        }
    }
    g_last_timeup = g_timeup;

    if (best_move && best_local[0] >= 0)
    {
        best_move[0] = best_local[0];
        best_move[1] = best_local[1];
    }
    return best_score;
}

// 如果对手强威胁，必应点
static int pick_forced_block(int color, int out_move[2])
{
    int opp = opposite_color(color);
    int radius = compute_dynamic_radius(color, -1, -1);
    int cand[SIZE * SIZE][2];
    int cand_cnt = generate_candidates_radius(color, radius + 1, cand);

    int best_r = -1, best_c = -1;
    int best_score = -INF_SCORE;
    for (int i = 0; i < cand_cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (!is_legal_move(r, c, color))
            continue;
        ForkInfo info;
        memset(&info, 0, sizeof(ForkInfo));
        int fork = fork_strength_for_move(r, c, opp, &info);
        if (fork <= -INF_SCORE / 2)
            continue;

        int strong = (info.win_count >= 1 || info.live_four > 0 || info.rush_four > 0 ||
                      info.three_count >= 2 || (info.rush_four > 0 && info.three_count > 0) ||
                      fork >= FORK_BLOCK_THRESHOLD);
        if (!strong)
            continue;

        int s = counter_score_move(r, c, color);
        // Penalize blocks that allow an immediate strong fork reply.
        int reply_penalty = 0;
        board[r][c] = color;
        Move fork_moves[MAX_FORK_CANDS];
        int fork_cnt = collect_fork_candidates(opp, 3, fork_moves, MAX_FORK_CANDS);
        for (int k = 0; k < fork_cnt; k++)
        {
            ForkInfo reply_info;
            memset(&reply_info, 0, sizeof(ForkInfo));
            int fork = fork_strength_for_move(fork_moves[k].r, fork_moves[k].c, opp, &reply_info);
            if (fork <= -INF_SCORE / 2)
                continue;
            if (reply_info.win_count >= 1)
            {
                reply_penalty = INF_SCORE / 2;
                break;
            }
            if (reply_info.rush_four > 0 && reply_info.three_count > 0)
            {
                if (reply_penalty < 300000)
                    reply_penalty = 300000;
            }
            else if (reply_info.live_four > 0 || reply_info.rush_four > 0)
            {
                if (reply_penalty < 220000)
                    reply_penalty = 220000;
            }
            else if (reply_info.three_count >= 2)
            {
                if (reply_penalty < 180000)
                    reply_penalty = 180000;
            }
        }
        board[r][c] = EMPTY;
        s -= reply_penalty;
        if (s > best_score)
        {
            best_score = s;
            best_r = r;
            best_c = c;
        }
    }

    if (best_r >= 0)
    {
        if (out_move)
        {
            out_move[0] = best_r;
            out_move[1] = best_c;
        }
        return 1;
    }
    return 0;
}

#ifdef AI_SELFTEST
static void test_reset_ai_state(void)
{
    for (int i = 0; i < 3; i++)
    {
        ai_last_row[i] = -1;
        ai_last_col[i] = -1;
        ai_last_dir[i] = -1;
        ai_stag_count[i] = 0;
        ai_last_eval[i] = 0;
        ai_eval_hist_count[i] = 0;
        ai_stalemate_mode[i] = 0;
    }
    memset(ai_eval_hist, 0, sizeof(ai_eval_hist));
    memset(history_score, 0, sizeof(history_score));
    root_kill_checked = 0;
    g_enable_diversity = 0;
    g_nodes_minimax = 0;
    g_nodes_kill = 0;
}

static void test_place(int r, int c, int color)
{
    if (!is_in_board(r, c))
        return;
    board[r][c] = color;
    move_count++;
    if (color == BLACK)
    {
        last_row_black = r;
        last_col_black = c;
    }
    else
    {
        last_row_white = r;
        last_col_white = c;
    }
    last_color = color;
}

static void test_place_coord(const char *coord, int color)
{
    int rownum = 0;
    char col = 0;
    if (sscanf(coord, "%d%c", &rownum, &col) != 2)
        return;
    int r = SIZE - rownum;
    int c = col - 'a';
    test_place(r, c, color);
}

static void debug_candidates(int color)
{
    int last_r = -1, last_c = -1;
    get_last_move(&last_r, &last_c, NULL);
    int radius = compute_dynamic_radius(color, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(color, radius, forced_pts, SIZE * SIZE);
    int normal_pts[SIZE * SIZE][2];
    int normal_cnt = collect_normal_points(color, radius, forced_pts, forced_cnt, normal_pts, MAX_NORMAL_MOVES);

    int all_pts[SIZE * SIZE][2];
    int total = 0;
    for (int i = 0; i < forced_cnt; i++)
        add_unique_point(all_pts, &total, forced_pts[i][0], forced_pts[i][1], SIZE * SIZE);
    for (int i = 0; i < normal_cnt; i++)
        add_unique_point(all_pts, &total, normal_pts[i][0], normal_pts[i][1], SIZE * SIZE);

    printf("candidates: forced=%d normal=%d total=%d radius=%d\n", forced_cnt, normal_cnt, total, radius);

    ScoredPoint scored[SIZE * SIZE];
    int scnt = 0;
    for (int i = 0; i < total; i++)
    {
        int r = all_pts[i][0];
        int c = all_pts[i][1];
        int s = score_move(r, c, color);
        scored[scnt].r = r;
        scored[scnt].c = c;
        scored[scnt].score = s;
        scnt++;
    }
    qsort(scored, scnt, sizeof(ScoredPoint), scored_point_cmp_desc);

    int limit = scnt < 5 ? scnt : 5;
    for (int i = 0; i < limit; i++)
    {
        ForkInfo info;
        memset(&info, 0, sizeof(ForkInfo));
        int fork = fork_strength_for_move(scored[i].r, scored[i].c, color, &info);
        printf("top%d: (%d,%d) score=%d fork=%d wins=%d l4=%d r4=%d t3=%d\n",
               i + 1, scored[i].r, scored[i].c, scored[i].score, fork,
               info.win_count, info.live_four, info.rush_four, info.three_count);
    }
}

void ai_selftest(void)
{
    printf("== AI selftest ==\n");
    init_pattern_stats();

    human_color = WHITE;

    // Case 1: immediate win.
    initBoard();
    test_reset_ai_state();
    test_place(7, 3, BLACK);
    test_place(7, 4, BLACK);
    test_place(7, 5, BLACK);
    test_place(7, 6, BLACK);
    debug_candidates(BLACK);
    g_nodes_minimax = 0;
    g_nodes_kill = 0;
    clock_t t0 = clock();
    int r = -1, c = -1;
    ai_move(BLACK, &r, &c);
    clock_t t1 = clock();
    printf("case1 move=(%d,%d) win=%d nodes(kill=%lld,minimax=%lld) time=%.2fms\n",
           r, c, five_check(r, c, BLACK), g_nodes_kill, g_nodes_minimax,
           1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC);

    // Case 2: block opponent rush four.
    initBoard();
    test_reset_ai_state();
    test_place(7, 3, WHITE);
    test_place(7, 4, WHITE);
    test_place(7, 5, WHITE);
    test_place(7, 6, WHITE);
    test_place(7, 7, BLACK);
    debug_candidates(BLACK);
    g_nodes_minimax = 0;
    g_nodes_kill = 0;
    t0 = clock();
    r = -1;
    c = -1;
    ai_move(BLACK, &r, &c);
    t1 = clock();
    printf("case2 block=(%d,%d) expected=(7,2) nodes(kill=%lld,minimax=%lld) time=%.2fms\n",
           r, c, g_nodes_kill, g_nodes_minimax, 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC);

    // Case 3: opponent double immediate wins (unsolvable in one move).
    initBoard();
    test_reset_ai_state();
    test_place(6, 3, WHITE);
    test_place(6, 4, WHITE);
    test_place(6, 5, WHITE);
    test_place(6, 6, WHITE);
    debug_candidates(BLACK);
    int wins[2][2];
    int win_cnt = collect_immediate_wins(WHITE, wins, 2);
    printf("case3 opponent immediate wins=%d (expect>=2)\n", win_cnt);
    g_nodes_minimax = 0;
    g_nodes_kill = 0;
    t0 = clock();
    r = -1;
    c = -1;
    ai_move(BLACK, &r, &c);
    t1 = clock();
    printf("case3 move=(%d,%d) nodes(kill=%lld,minimax=%lld) time=%.2fms\n",
           r, c, g_nodes_kill, g_nodes_minimax, 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC);

    // Case 4: shared blockpoint double threat.
    initBoard();
    test_reset_ai_state();
    test_place(7, 3, WHITE);
    test_place(7, 4, WHITE);
    test_place(7, 5, WHITE);
    test_place(7, 6, WHITE);
    test_place(3, 7, WHITE);
    test_place(4, 7, WHITE);
    test_place(5, 7, WHITE);
    test_place(6, 7, WHITE);
    test_place(7, 2, BLACK);
    test_place(2, 7, BLACK);
    debug_candidates(BLACK);
    win_cnt = collect_immediate_wins(WHITE, wins, 2);
    printf("case4 opponent immediate wins=%d (expect=1)\n", win_cnt);
    g_nodes_minimax = 0;
    g_nodes_kill = 0;
    t0 = clock();
    r = -1;
    c = -1;
    ai_move(BLACK, &r, &c);
    t1 = clock();
    printf("case4 block=(%d,%d) expected=(7,7) nodes(kill=%lld,minimax=%lld) time=%.2fms\n",
           r, c, g_nodes_kill, g_nodes_minimax, 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC);

    // Case 5: regression for 6g.
    initBoard();
    test_reset_ai_state();
    const char *seq_coords[] = {
        "8h", "7i", "9i", "7g", "9g", "7h", "7f", "7j", "7k", "8j",
        "9j", "9h", "8i", "6h", "9k", "8f", "9l", "9m", "9e", "5i",
        "4j", "5g", "4f", "5h", "5f", "6f"};
    const int seq_colors[] = {
        BLACK, WHITE, BLACK, WHITE, BLACK, WHITE, BLACK, WHITE, BLACK, WHITE,
        BLACK, WHITE, BLACK, WHITE, BLACK, WHITE, BLACK, WHITE, BLACK, WHITE,
        BLACK, WHITE, BLACK, WHITE, BLACK, WHITE};
    int seq_len = (int)(sizeof(seq_colors) / sizeof(seq_colors[0]));
    for (int i = 0; i < seq_len; i++)
        test_place_coord(seq_coords[i], seq_colors[i]);
    turn = BLACK;
    int last_r = -1, last_c = -1;
    get_last_move(&last_r, &last_c, NULL);
    int radius = compute_dynamic_radius(BLACK, last_r, last_c);
    int forced_pts[SIZE * SIZE][2];
    int forced_cnt = collect_forced_points(BLACK, radius, forced_pts, SIZE * SIZE);
    int normal_pts[SIZE * SIZE][2];
    int normal_cnt = collect_normal_points(BLACK, radius, forced_pts, forced_cnt, normal_pts, MAX_NORMAL_MOVES);
    int all_pts[SIZE * SIZE][2];
    int total = 0;
    for (int i = 0; i < forced_cnt; i++)
        add_unique_point(all_pts, &total, forced_pts[i][0], forced_pts[i][1], SIZE * SIZE);
    for (int i = 0; i < normal_cnt; i++)
        add_unique_point(all_pts, &total, normal_pts[i][0], normal_pts[i][1], SIZE * SIZE);
    int r6g = SIZE - 6;
    int c6g = 'g' - 'a';
    int r5j = SIZE - 5;
    int c5j = 'j' - 'a';
    int has_6g = point_in_list(all_pts, total, r6g, c6g);
    int danger_5j = danger_after_move(BLACK, r5j, c5j);
    printf("case5 has6g=%d danger_5j=%d candidates=%d\n", has_6g, danger_5j, total);
    g_nodes_minimax = 0;
    g_nodes_kill = 0;
    t0 = clock();
    r = -1;
    c = -1;
    ai_move(BLACK, &r, &c);
    t1 = clock();
    printf("case5 move=(%d,%d) expected=(%d,%d) nodes(kill=%lld,minimax=%lld) time=%.2fms\n",
           r, c, r6g, c6g, g_nodes_kill, g_nodes_minimax,
           1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC);
    if (r != r6g || c != c6g || !has_6g || danger_5j <= 0)
        printf("case5 FAIL\n");
}
#endif
