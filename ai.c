#include "head.h"
#include <stdlib.h>
#include <time.h>
#include <stdio.h>
#include <string.h>

#define TT_MASK (TT_SIZE - 1)
#define ORDER_PV_BONUS 900000000
#define ORDER_TT_BONUS 800000000
#define ORDER_FORCE_WIN 700000000
#define ORDER_FORCE_BLOCK 600000000
#define ORDER_FORCE_LIVE_FOUR 500000000
#define ORDER_FORCE_RUSH_FOUR 400000000
#define ORDER_KILLER_1 200000
#define ORDER_KILLER_2 150000
#define MAX_PLY MAX_MOVES


static clock_t time_deadline = 0;
static int timeup = 0;
static long long nodes = 0;
typedef struct
{
    int r;
    int c;
    int score;
    int force;
    int is_pv;
    int is_tt;
} ScoredMove;


typedef struct
{
    uint64_t key;
    int depth;
    int flag;
    int score;
    int best_r;
    int best_c;
} TTEntry;

enum
{
    TT_EXACT = 0,
    TT_LOWER = 1,
    TT_UPPER = 2
};

static TTEntry tt[TT_SIZE];
static int tt_inited = 0;
static int killer_moves[MAX_PLY][2][2];
static int history_heur[3][SIZE][SIZE];
static int scored_move_cmp_desc(const void *a, const void *b);

static void tt_init(void)
{
    if (tt_inited)
        return;
    for (int i = 0; i < TT_SIZE; i++)
    {
        tt[i].key = 0;
        tt[i].depth = -1;
        tt[i].best_r = -1;
        tt[i].best_c = -1;
    }
    tt_inited = 1;
}

static void clear_heuristics(void)
{
    memset(history_heur, 0, sizeof(history_heur));
    for (int i = 0; i < MAX_PLY; i++)
    {
        killer_moves[i][0][0] = -1;
        killer_moves[i][0][1] = -1;
        killer_moves[i][1][0] = -1;
        killer_moves[i][1][1] = -1;
    }
}

static int same_move(int r1, int c1, int r2, int c2)
{
    return (r1 == r2 && c1 == c2);
}

static void add_killer(int ply, int r, int c)
{
    if (ply < 0 || ply >= MAX_PLY)
        return;
    if (same_move(killer_moves[ply][0][0], killer_moves[ply][0][1], r, c))
        return;
    killer_moves[ply][1][0] = killer_moves[ply][0][0];
    killer_moves[ply][1][1] = killer_moves[ply][0][1];
    killer_moves[ply][0][0] = r;
    killer_moves[ply][0][1] = c;
}

enum
{
    FORCE_NONE = 0,
    FORCE_WIN = 1,
    FORCE_BLOCK = 2,
    FORCE_LIVE_FOUR = 3,
    FORCE_RUSH_FOUR = 4
};

static int classify_force_move(int r, int c, int color)
{
    int opp = opposite_color(color);

    do_move_fast(r, c, color);
    if (five_check(r, c, color))
    {
        undo_move_fast(r, c, color);
        return FORCE_WIN;
    }
    PatternStat ps;
    analyze_point(r, c, color, &ps);
    int live_four = ps.live_four > 0;
    int rush_four = ps.rush_four > 0;
    undo_move_fast(r, c, color);
    if (live_four)
        return FORCE_LIVE_FOUR;
    if (rush_four)
        return FORCE_RUSH_FOUR;

    do_move_fast(r, c, opp);
    int opp_win = five_check(r, c, opp);
    undo_move_fast(r, c, opp);
    if (opp_win)
        return FORCE_BLOCK;

    return FORCE_NONE;
}

static void order_moves(ScoredMove *moves, int cnt, int color, int ply,
                        int pv_r, int pv_c, int tt_r, int tt_c)
{
    for (int i = 0; i < cnt; i++)
    {
        int r = moves[i].r;
        int c = moves[i].c;
        int order = moves[i].score;
        int force = classify_force_move(r, c, color);
        moves[i].force = (force != FORCE_NONE);
        moves[i].is_pv = (pv_r >= 0 && pv_c >= 0 && same_move(r, c, pv_r, pv_c));
        moves[i].is_tt = (!moves[i].is_pv && tt_r >= 0 && tt_c >= 0 &&
                          same_move(r, c, tt_r, tt_c));

        if (moves[i].is_pv)
            order += ORDER_PV_BONUS;
        else if (moves[i].is_tt)
            order += ORDER_TT_BONUS;

        switch (force)
        {
        case FORCE_WIN:
            order += ORDER_FORCE_WIN;
            break;
        case FORCE_BLOCK:
            order += ORDER_FORCE_BLOCK;
            break;
        case FORCE_LIVE_FOUR:
            order += ORDER_FORCE_LIVE_FOUR;
            break;
        case FORCE_RUSH_FOUR:
            order += ORDER_FORCE_RUSH_FOUR;
            break;
        default:
            break;
        }

        if (ply >= 0 && ply < MAX_PLY)
        {
            if (same_move(r, c, killer_moves[ply][0][0], killer_moves[ply][0][1]))
                order += ORDER_KILLER_1;
            else if (same_move(r, c, killer_moves[ply][1][0], killer_moves[ply][1][1]))
                order += ORDER_KILLER_2;
        }

        order += history_heur[color][r][c];
        moves[i].score = order;
    }

    ScoredMove tmp[cnt];
    int n = 0;
    int pv_end = 0;
    int tt_end = 0;
    int force_end = 0;

    for (int i = 0; i < cnt; i++)
        if (moves[i].is_pv)
            tmp[n++] = moves[i];
    pv_end = n;

    for (int i = 0; i < cnt; i++)
        if (!moves[i].is_pv && moves[i].is_tt)
            tmp[n++] = moves[i];
    tt_end = n;

    for (int i = 0; i < cnt; i++)
        if (!moves[i].is_pv && !moves[i].is_tt && moves[i].force)
            tmp[n++] = moves[i];
    force_end = n;

    for (int i = 0; i < cnt; i++)
        if (!moves[i].is_pv && !moves[i].is_tt && !moves[i].force)
            tmp[n++] = moves[i];

    if (pv_end > 1)
        qsort(tmp, pv_end, sizeof(ScoredMove), scored_move_cmp_desc);
    if (tt_end > pv_end + 1)
        qsort(tmp + pv_end, tt_end - pv_end, sizeof(ScoredMove), scored_move_cmp_desc);
    if (force_end > tt_end + 1)
        qsort(tmp + tt_end, force_end - tt_end, sizeof(ScoredMove), scored_move_cmp_desc);
    if (cnt > force_end + 1)
        qsort(tmp + force_end, cnt - force_end, sizeof(ScoredMove), scored_move_cmp_desc);

    for (int i = 0; i < cnt; i++)
        moves[i] = tmp[i];
}

static int scored_move_cmp_desc(const void *a, const void *b)
{
    const ScoredMove *ma = (const ScoredMove *)a;
    const ScoredMove *mb = (const ScoredMove *)b;
    return mb->score - ma->score;
}

static int center_bonus(int row, int col)
{
    int center = SIZE / 2;
    int dr = abs(row - center);
    int dc = abs(col - center);
    int dist = (dr > dc) ? dr : dc;
    return (SIZE - dist) * 10;
}

static int value_for_color(int row, int col, int color)
{
    if (!is_legal_move(row, col, color))
        return -INF_SCORE;

    PatternStat ps;
    board[row][col] = color;
    analyze_point(row, col, color, &ps);
    board[row][col] = EMPTY;

    if (ps.five > 0)
        return INF_SCORE;

    return score_patterns(&ps);
}

int score_move(int row, int col, int color)
{
    if (!is_legal_move(row, col, color))
        return -INF_SCORE;

    int opp = opposite_color(color);
    int attack = value_for_color(row, col, color);
    int defense = value_for_color(row, col, opp);

    if (attack >= INF_SCORE)
        return INF_SCORE;

    return attack * 10 + defense * 7 + center_bonus(row, col);
}

int evaluate_position(int color)
{
    int cand[SIZE * SIZE][2];
    int cnt = collect_candidates(cand, SIZE * SIZE, 2);
    if (cnt <= 0)
        return 0;

    int opp = opposite_color(color);
    int my1 = -INF_SCORE, my2 = -INF_SCORE;
    int op1 = -INF_SCORE, op2 = -INF_SCORE;

    for (int i = 0; i < cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];

        int s_my = score_move(r, c, color);
        if (s_my > -INF_SCORE / 2)
        {
            if (s_my > my1)
            {
                my2 = my1;
                my1 = s_my;
            }
            else if (s_my > my2)
            {
                my2 = s_my;
            }
        }

        int s_op = score_move(r, c, opp);
        if (s_op > -INF_SCORE / 2)
        {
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
    }

    int my = my1 + my2 / 2;
    int op = op1 + op2 / 2;
    return my - op;
}

static int width_for_depth(int depth)
{
    if (depth >= 4)
        return BASE_WIDTH;
    if (depth == 3)
        return BASE_WIDTH + 2;
    if (depth == 2)
        return BASE_WIDTH + 4;
    return BASE_WIDTH + 6;
}

static int generate_scored_moves(int color, int radius, ScoredMove *out, int max_out)
{
    int cand[SIZE * SIZE][2];
    int cnt = collect_candidates(cand, SIZE * SIZE, radius);
    int out_cnt = 0;
    for (int i = 0; i < cnt && out_cnt < max_out; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        int s = score_move(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;
        out[out_cnt].r = r;
        out[out_cnt].c = c;
        out[out_cnt].score = s;
        out[out_cnt].force = 0;
        out[out_cnt].is_pv = 0;
        out[out_cnt].is_tt = 0;
        out_cnt++;
    }
    return out_cnt;
}

static int minimax(int color, int depth, int alpha, int beta,
                   int last_r, int last_c, int last_color, int ply)
{
    nodes++;
    if (timeup)
        return evaluate_position(color);
    if (clock() >= time_deadline)
    {
        timeup = 1;
        return evaluate_position(color);
    }

    if (last_color != EMPTY && five_check(last_r, last_c, last_color))
    {
        if (last_color == color)
            return INF_SCORE - ply;
        return -INF_SCORE + ply;
    }
    if (depth == 0)
        return evaluate_position(color);

    int alpha_orig = alpha;
    int beta_orig = beta;
    int tt_best_r = -1;
    int tt_best_c = -1;
    TTEntry *entry = &tt[zkey & TT_MASK];
    if (entry->depth >= 0 && entry->key == zkey)
    {
        tt_best_r = entry->best_r;
        tt_best_c = entry->best_c;
        if (entry->depth >= depth)
        {
            if (entry->flag == TT_EXACT)
                return entry->score;
            if (entry->flag == TT_LOWER && entry->score > alpha)
                alpha = entry->score;
            else if (entry->flag == TT_UPPER && entry->score < beta)
                beta = entry->score;
            if (alpha >= beta)
                return entry->score;
        }
    }

    int radius = (move_count < 6) ? 1 : 2;
    ScoredMove moves[SIZE * SIZE];
    int cnt = generate_scored_moves(color, radius, moves, SIZE * SIZE);
    if (cnt == 0)
        return evaluate_position(color);

    int limit = width_for_depth(depth);
    order_moves(moves, cnt, color, ply, -1, -1, tt_best_r, tt_best_c);
    if (cnt > limit)
        cnt = limit;

    int opp = opposite_color(color);
    int best_val = -INF_SCORE;
    int best_r = -1;
    int best_c = -1;

    for (int i = 0; i < cnt; i++)
    {
        int r = moves[i].r;
        int c = moves[i].c;
        do_move_fast(r, c, color);
        int val;
        if (i == 0)
        {
            val = -minimax(opp, depth - 1, -beta, -alpha, r, c, color, ply + 1);
        }
        else
        {
            val = -minimax(opp, depth - 1, -alpha - 1, -alpha, r, c, color, ply + 1);
            if (!timeup && val > alpha && val < beta)
                val = -minimax(opp, depth - 1, -beta, -alpha, r, c, color, ply + 1);
        }
        undo_move_fast(r, c, color);

        if (timeup)
            break;

        if (val > best_val)
        {
            best_val = val;
            best_r = r;
            best_c = c;
        }
        if (val > alpha)
            alpha = val;
        if (alpha >= beta)
        {
            if (!moves[i].force && !moves[i].is_tt && !moves[i].is_pv)
            {
                add_killer(ply, r, c);
                history_heur[color][r][c] += depth * depth;
            }
            break;
        }
    }

    if (!timeup)
    {
        int flag = TT_EXACT;
        if (alpha <= alpha_orig)
            flag = TT_UPPER;
        else if (alpha >= beta_orig)
            flag = TT_LOWER;
        if (entry->key != zkey || depth >= entry->depth)
        {
            entry->key = zkey;
            entry->depth = depth;
            entry->flag = flag;
            entry->score = alpha;
            entry->best_r = best_r;
            entry->best_c = best_c;
        }
    }

    return alpha;
}


static int find_immediate_win(int color, int *out_r, int *out_c)
{
    int cand[SIZE * SIZE][2];
    int cnt = collect_candidates(cand, SIZE * SIZE, 2);
    for (int i = 0; i < cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (!is_legal_move(r, c, color))
            continue;
        do_move_fast(r, c, color);
        int win = five_check(r, c, color);
        undo_move_fast(r, c, color);
        if (win)
        {
            if (out_r)
                *out_r = r;
            if (out_c)
                *out_c = c;
            return 1;
        }
    }
    return 0;
}

int ai_move(int color, int *out_row, int *out_col)
{
    clock_t t0 = clock();
    tt_init();
    clear_heuristics();
    timeup = 0;
    nodes = 0;
    time_deadline = t0 + (clock_t)((double)AI_TIME_LIMIT_MS * CLOCKS_PER_SEC / 1000.0);

    int r = -1, c = -1;
    int opp = opposite_color(color);

    if (find_immediate_win(color, &r, &c))
    {
        if (place_move(r, c, color))
        {
            if (out_row)
                *out_row = r;
            if (out_col)
                *out_col = c;
            clock_t t1 = clock();
            double ms = 1000.0 * (double)(t1 - t0) / (double)CLOCKS_PER_SEC;
            printf("[AI] time=%.2fms nodes=%lld\n", ms, nodes);
            return 1;
        }
    }

    if (find_immediate_win(opp, &r, &c))
    {
        if (place_move(r, c, color))
        {
            if (out_row)
                *out_row = r;
            if (out_col)
                *out_col = c;
            clock_t t1 = clock();
            double ms = 1000.0 * (double)(t1 - t0) / (double)CLOCKS_PER_SEC;
            printf("[AI] time=%.2fms nodes=%lld\n", ms, nodes);
            return 1;
        }
    }

    ScoredMove moves[SIZE * SIZE];
    int cnt = generate_scored_moves(color, 2, moves, SIZE * SIZE);
    if (cnt <= 0)
        return 0;

    int best_r = moves[0].r;
    int best_c = moves[0].c;
    int best_score = -INF_SCORE;

    int pv_r = -1;
    int pv_c = -1;
    int max_depth = SEARCH_DEPTH;

    int tt_root_r = -1;
    int tt_root_c = -1;
    TTEntry *root_entry = &tt[zkey & TT_MASK];
    if (root_entry->depth >= 0 && root_entry->key == zkey)
    {
        tt_root_r = root_entry->best_r;
        tt_root_c = root_entry->best_c;
    }

    for (int depth = 1; depth <= max_depth; depth++)
    {
        int limit = width_for_depth(depth);
        int search_cnt = cnt;
        if (search_cnt < limit)
            limit = search_cnt;
        order_moves(moves, search_cnt, color, 0, pv_r, pv_c, tt_root_r, tt_root_c);
        if (search_cnt > limit)
            search_cnt = limit;

        int depth_best_r = moves[0].r;
        int depth_best_c = moves[0].c;
        int depth_best_score = -INF_SCORE;

        for (int i = 0; i < search_cnt; i++)
        {
            int rr = moves[i].r;
            int cc = moves[i].c;
            do_move_fast(rr, cc, color);
            int val = -minimax(opp, depth - 1, -INF_SCORE, INF_SCORE, rr, cc, color, 1);
            undo_move_fast(rr, cc, color);

            if (timeup)
                break;

            if (val > depth_best_score)
            {
                depth_best_score = val;
                depth_best_r = rr;
                depth_best_c = cc;
            }
        }

        if (timeup)
            break;

        best_r = depth_best_r;
        best_c = depth_best_c;
        best_score = depth_best_score;
        pv_r = best_r;
        pv_c = best_c;
    }

    if (!place_move(best_r, best_c, color))
        return 0;

    if (out_row)
        *out_row = best_r;
    if (out_col)
        *out_col = best_c;
    clock_t t1 = clock();
    double ms = 1000.0 * (double)(t1 - t0) / (double)CLOCKS_PER_SEC;
    printf("[AI] time=%.2fms nodes=%lld\n", ms, nodes);
    (void)best_score;
    return 1;
}
