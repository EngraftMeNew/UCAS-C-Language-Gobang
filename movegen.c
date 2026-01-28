#include "movegen.h"
#include <stdlib.h>
#include <string.h>

int has_neighbor(int row, int col, int radius)
{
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
            if (board[r][c] != EMPTY)
                return 1;
        }
    }
    return 0;
}

// 全局扫描赢面
int collect_immediate_wins(int color, int out[][2], int limit)
{
    const int radius = 2;
    int max_out = (limit > 0) ? limit : (SIZE * SIZE);
    int count = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (board[r][c] != EMPTY)
                continue;
            if (!has_neighbor(r, c, radius))
                continue;
            if (!is_legal_move(r, c, color))
                continue;
            board[r][c] = color;
            int win = five_check(r, c, color);
            board[r][c] = EMPTY;
            if (!win)
                continue;
            if (out && count < max_out)
            {
                out[count][0] = r;
                out[count][1] = c;
            }
            count++;
            if (count >= max_out)
                return count;
        }
    }
    return count;
}

// 这里，收集马上就赢，仅限于刚才的落子
int collect_immediate_wins_local(int color, int base_r, int base_c, int radius, int out[][2], int limit)
{
    if (base_r < 0 || base_c < 0)
        return collect_immediate_wins(color, out, limit);

    int max_out = (limit > 0) ? limit : (SIZE * SIZE);
    int count = 0;
    for (int dr = -radius; dr <= radius; dr++)
    {
        for (int dc = -radius; dc <= radius; dc++)
        {
            int r = base_r + dr;
            int c = base_c + dc;
            if (!is_in_board(r, c))
                continue;
            if (board[r][c] != EMPTY)
                continue;
            if (!is_legal_move(r, c, color))
                continue;
            board[r][c] = color;
            int win = five_check(r, c, color);
            board[r][c] = EMPTY;
            if (!win)
                continue;
            if (out && count < max_out)
            {
                out[count][0] = r;
                out[count][1] = c;
            }
            count++;
            if (count >= max_out)
                return count;
        }
    }
    return count;
}

// 收集活四
int collect_immediate_live_four(int color, int out[][2], int limit)
{
    const int radius = 2;
    int max_out = (limit > 0) ? limit : (SIZE * SIZE);
    int count = 0;
    int cand[SIZE * SIZE][2];
    int cand_cnt = generate_candidates_radius(color, radius, cand);

    for (int i = 0; i < cand_cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (!is_legal_move(r, c, color))
            continue;
        board[r][c] = color;
        PatternStat stat;
        memset(&stat, 0, sizeof(PatternStat));
        analyze_point_shapes(r, c, color, &stat);
        board[r][c] = EMPTY;
        if (stat.live_four <= 0)
            continue;
        if (out && count < max_out)
        {
            out[count][0] = r;
            out[count][1] = c;
        }
        count++;
        if (count >= max_out)
            return count;
    }
    return count;
}

int collect_immediate_rush_four(int color, int out[][2], int limit)
{
    const int radius = 2;
    int max_out = (limit > 0) ? limit : (SIZE * SIZE);
    int count = 0;
    int cand[SIZE * SIZE][2];
    int cand_cnt = generate_candidates_radius(color, radius, cand);

    for (int i = 0; i < cand_cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (!is_legal_move(r, c, color))
            continue;
        board[r][c] = color;
        PatternStat stat;
        memset(&stat, 0, sizeof(PatternStat));
        analyze_point_shapes(r, c, color, &stat);
        board[r][c] = EMPTY;
        if (stat.rush_four <= 0)
            continue;
        if (out && count < max_out)
        {
            out[count][0] = r;
            out[count][1] = c;
        }
        count++;
        if (count >= max_out)
            return count;
    }
    return count;
}

int generate_candidates(int color, int out_list[SIZE * SIZE][2])
{
    return generate_candidates_radius(color, 2, out_list);
}

// 生成候选者，半径范围内
int generate_candidates_radius(int color, int radius, int out_list[SIZE * SIZE][2])
{
    memset(out_list, -1, sizeof(int) * SIZE * SIZE * 2);

    int count = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (board[r][c] != EMPTY)
                continue;
            if (!has_neighbor(r, c, radius))
                continue;
            if (!is_legal_move(r, c, color))
                continue;
            out_list[count][0] = r;
            out_list[count][1] = c;
            count++;
        }
    }
    return count;
}

static int move_cmp_desc(const void *a, const void *b)
{
    const Move *ma = (const Move *)a;
    const Move *mb = (const Move *)b;
    return mb->threat - ma->threat;
}

int generate_attack_moves(int atk_color, Move moves[], int max_moves)
{
    int cand[SIZE * SIZE][2];
    int cnt = generate_candidates(atk_color, cand);
    int m = 0;
    for (int i = 0; i < cnt && m < max_moves; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        if (!is_legal_move(r, c, atk_color))
            continue;
        board[r][c] = atk_color;
        int threat = -1;
        if (five_check(r, c, atk_color))
            threat = 3;
        else
        {
            PatternStat stat;
            memset(&stat, 0, sizeof(PatternStat));
            analyze_point_shapes(r, c, atk_color, &stat);
            if (stat.live_four > 0)
                threat = 2;
            else if (stat.rush_four > 0)
                threat = 1;
            else if (stat.live_three > 0 || stat.jump_three > 0)
                threat = 0;
        }
        board[r][c] = EMPTY;
        if (threat >= 0)
        {
            moves[m].r = r;
            moves[m].c = c;
            moves[m].threat = threat;
            m++;
        }
    }
    qsort(moves, m, sizeof(Move), move_cmp_desc);
    return m;
}

static void add_unique_move(Move *list, int *count, int r, int c)
{
    for (int i = 0; i < *count; i++)
        if (list[i].r == r && list[i].c == c)
            return;
    list[*count].r = r;
    list[*count].c = c;
    list[*count].threat = 0;
    (*count)++;
}

// 对于一个给定的棋形，分析阻塞点
static void collect_pattern_blocks(const char *line, int center, const char *pattern,
                                   int base_r, int base_c, int dx, int dy, int def_color,
                                   Move *moves, int *count, int max_moves)
{
    int n = (int)strlen(line);
    const char *p = pattern;
    while (*p)
    {
        const char *q = p;
        while (*q && *q != '|')
            q++;
        int m = (int)(q - p);
        if (m > 0)
        {
            for (int s = 0; s + m <= n; s++)
            {
                if (!(s <= center && center < s + m))
                    continue;
                int ok = 1;
                for (int k = 0; k < m; k++)
                {
                    if (line[s + k] != p[k])
                    {
                        ok = 0;
                        break;
                    }
                }
                if (ok)
                {
                    for (int k = 0; k < m; k++)
                    {
                        if (p[k] != '0')
                            continue;
                        int off = s + k - center;
                        int rr = base_r + off * dy;
                        int cc = base_c + off * dx;
                        if (!is_in_board(rr, cc))
                            continue;
                        if (!is_legal_move(rr, cc, def_color))
                            continue;
                        if (*count < max_moves)
                            add_unique_move(moves, count, rr, cc);
                    }
                }
            }
        }
        p = (*q == '|') ? (q + 1) : q;
    }
}

int generate_forced_defenses(int atk_color, int def_color, int last_r, int last_c, Move moves[], int max_moves)
{
    int win_pts[SIZE * SIZE][2];
    int win_cnt = collect_immediate_wins(atk_color, win_pts, 2);
    if (win_cnt >= 2)
        return 0;

    if (win_cnt == 1)
    {
        moves[0].r = win_pts[0][0];
        moves[0].c = win_pts[0][1];
        moves[0].threat = 0;
        return 1;
    }

    int count = 0;
    for (int dir = 0; dir < 4 && count < max_moves; dir++)
    {
        char line[LINE_LEN + 1];
        int center = 0;
        extract_line_segment(last_r, last_c, dirs[dir][0], dirs[dir][1], atk_color, line, &center);
        collect_pattern_blocks(line, center, pattern_rush_four, last_r, last_c, dirs[dir][0], dirs[dir][1],
                               def_color, moves, &count, max_moves);
        collect_pattern_blocks(line, center, pattern_live_three, last_r, last_c, dirs[dir][0], dirs[dir][1],
                               def_color, moves, &count, max_moves);
        collect_pattern_blocks(line, center, pattern_jump_three, last_r, last_c, dirs[dir][0], dirs[dir][1],
                               def_color, moves, &count, max_moves);
    }

    if (count == 0)
    {
        // Fallback: add top global threats for atk_color as defense points.
        int cand[SIZE * SIZE][2];
        int cand_cnt = generate_candidates_radius(atk_color, 3, cand);
        int best_r[2] = {-1, -1};
        int best_c[2] = {-1, -1};
        int best_score[2] = {-1, -1};
        for (int i = 0; i < cand_cnt; i++)
        {
            int r = cand[i][0];
            int c = cand[i][1];
            if (!is_legal_move(r, c, def_color))
                continue;
            board[r][c] = atk_color;
            PatternStat stat;
            memset(&stat, 0, sizeof(PatternStat));
            analyze_point_shapes(r, c, atk_color, &stat);
            int threat = stat.live_four + stat.rush_four + stat.live_three + stat.jump_three;
            int score = score_patterns(&stat);
            if (five_check(r, c, atk_color))
                score += 1000000;
            board[r][c] = EMPTY;
            if (threat <= 0)
                continue;
            if (score > best_score[0])
            {
                best_score[1] = best_score[0];
                best_r[1] = best_r[0];
                best_c[1] = best_c[0];
                best_score[0] = score;
                best_r[0] = r;
                best_c[0] = c;
            }
            else if (score > best_score[1])
            {
                best_score[1] = score;
                best_r[1] = r;
                best_c[1] = c;
            }
        }
        for (int i = 0; i < 2; i++)
        {
            if (best_r[i] >= 0 && count < max_moves)
                add_unique_move(moves, &count, best_r[i], best_c[i]);
        }
        if (count == 0)
            return -1;
    }
    return count;
}
