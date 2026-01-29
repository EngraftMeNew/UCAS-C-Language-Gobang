#include "head.h"
#include <stdlib.h>
#include <time.h>
#include <stdio.h>

typedef struct
{
    int r;
    int c;
    int score;
} ScoredMove;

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

static int negamax(int color, int depth, int alpha, int beta,
                   int last_r, int last_c, int last_color)
{
    if (last_color != EMPTY && five_check(last_r, last_c, last_color))
    {
        if (last_color == color)
            return INF_SCORE - depth;
        return -INF_SCORE + depth;
    }
    if (depth == 0)
        return evaluate_position(color);

    int radius = (move_count < 6) ? 1 : 2;
    ScoredMove moves[SIZE * SIZE];
    int cnt = generate_scored_moves(color, radius, moves, SIZE * SIZE);
    if (cnt == 0)
        return evaluate_position(color);

    int limit = width_for_depth(depth);
    if (cnt > limit)
        cnt = limit;

    int opp = opposite_color(color);
    for (int i = 0; i < cnt; i++)
    {
        int r = moves[i].r;
        int c = moves[i].c;
        board[r][c] = color;
        int val = -negamax(opp, depth - 1, -beta, -alpha, r, c, color);
        board[r][c] = EMPTY;

        if (val > alpha)
            alpha = val;
        if (alpha >= beta)
            break;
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
        board[r][c] = color;
        int win = five_check(r, c, color);
        board[r][c] = EMPTY;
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
            printf("[AI] time=%.2fms\n", ms);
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
            printf("[AI] time=%.2fms\n", ms);
            return 1;
        }
    }

    ScoredMove moves[SIZE * SIZE];
    int cnt = generate_scored_moves(color, 2, moves, SIZE * SIZE);
    if (cnt <= 0)
        return 0;

    int limit = width_for_depth(SEARCH_DEPTH);
    if (cnt > limit)
        cnt = limit;

    int best_r = moves[0].r;
    int best_c = moves[0].c;
    int best_score = -INF_SCORE;

    for (int i = 0; i < cnt; i++)
    {
        int rr = moves[i].r;
        int cc = moves[i].c;
        board[rr][cc] = color;
        int val = -negamax(opp, SEARCH_DEPTH - 1, -INF_SCORE, INF_SCORE, rr, cc, color);
        board[rr][cc] = EMPTY;
        if (val > best_score)
        {
            best_score = val;
            best_r = rr;
            best_c = cc;
        }
    }

    if (!place_move(best_r, best_c, color))
        return 0;

    if (out_row)
        *out_row = best_r;
    if (out_col)
        *out_col = best_c;
    clock_t t1 = clock();
    double ms = 1000.0 * (double)(t1 - t0) / (double)CLOCKS_PER_SEC;
    printf("[AI] time=%.2fms\n", ms);
    return 1;
}
