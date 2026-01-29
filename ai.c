#include "head.h"
#include <stdlib.h>
#include <time.h>
#include <stdio.h>

#define TT_MASK (TT_SIZE - 1)


static clock_t time_deadline = 0;
static int timeup = 0;
static long long nodes = 0;
typedef struct
{
    int r;
    int c;
    int score;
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
        out_cnt++;
    }
    qsort(out, out_cnt, sizeof(ScoredMove), scored_move_cmp_desc);
    return out_cnt;
}

static int minimax(int color, int depth, int alpha, int beta,
                   int last_r, int last_c, int last_color)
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
            return INF_SCORE - depth;
        return -INF_SCORE + depth;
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
    if (cnt > limit)
        cnt = limit;

    if (tt_best_r >= 0 && tt_best_c >= 0)
    {
        for (int i = 0; i < cnt; i++)
        {
            if (moves[i].r == tt_best_r && moves[i].c == tt_best_c)
            {
                ScoredMove tmp = moves[0];
                moves[0] = moves[i];
                moves[i] = tmp;
                break;
            }
        }
    }

    int opp = opposite_color(color);
    int best_val = -INF_SCORE;
    int best_r = -1;
    int best_c = -1;

    for (int i = 0; i < cnt; i++)
    {
        int r = moves[i].r;
        int c = moves[i].c;
        do_move_fast(r, c, color);
        int val = -minimax(opp, depth - 1, -beta, -alpha, r, c, color);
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
            break;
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

    for (int depth = 1; depth <= max_depth; depth++)
    {
        int limit = width_for_depth(depth);
        if (cnt < limit)
            limit = cnt;

        if (pv_r >= 0 && pv_c >= 0)
        {
            for (int i = 0; i < limit; i++)
            {
                if (moves[i].r == pv_r && moves[i].c == pv_c)
                {
                    ScoredMove tmp = moves[0];
                    moves[0] = moves[i];
                    moves[i] = tmp;
                    break;
                }
            }
        }

        int depth_best_r = moves[0].r;
        int depth_best_c = moves[0].c;
        int depth_best_score = -INF_SCORE;

        for (int i = 0; i < limit; i++)
        {
            int rr = moves[i].r;
            int cc = moves[i].c;
            do_move_fast(rr, cc, color);
            int val = -minimax(opp, depth - 1, -INF_SCORE, INF_SCORE, rr, cc, color);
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
