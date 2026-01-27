#include "head.h"
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <math.h>

// 检测威胁
// 用于算杀
typedef struct
{
    int r;
    int c;
    int threat;
} Move;

static const int INF_SCORE = 1000000000;
static int pick_block_move(int color, int out_move[2]);
static int collect_immediate_fives(int color, int out[][2], int limit);
static int threat_type_at(int r, int c, int color, PatternStat *out_stat);
static int exists_immediate_five(int color, int pos[2]);
static int has_urgent_threat(void);

#define AI_DIR_STAG_LIMIT 3
#define AI_STALEMATE_WINDOW 6
#define AI_STALEMATE_EPS 12000

static int ai_last_row[3] = {-1, -1, -1};
static int ai_last_col[3] = {-1, -1, -1};
static int ai_last_dir[3] = {-1, -1, -1};
static int ai_stag_count[3] = {0, 0, 0};
static int ai_last_eval[3] = {0, 0, 0};
static int ai_eval_hist[3][AI_STALEMATE_WINDOW];
static int ai_eval_hist_count[3] = {0, 0, 0};
static int ai_stalemate_mode[3] = {0, 0, 0};
// History table for move ordering (color, r, c).
static int history_score[3][SIZE][SIZE];
// Avoid duplicate root kill-search (ai_move already checked).
static int root_kill_checked = 0;

// 检测某点周围radius范围内是否有棋子
static int has_neighbor(int row, int col, int radius)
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

// 把棋子真正落到棋盘上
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

static int get_ai_color(void)
{
    if (human_color == BLACK || human_color == WHITE)
        return opposite_color(human_color);
    return -1;
}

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
    if (color < BLACK || color > WHITE)
        return -1;
    if (ai_last_row[color] < 0 || ai_last_col[color] < 0)
        return -1;
    return dir_index_delta(r - ai_last_row[color], c - ai_last_col[color]);
}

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

static void push_eval_hist(int color, int v)
{
    if (color < BLACK || color > WHITE)
        return;
    int n = ai_eval_hist_count[color];
    if (n < AI_STALEMATE_WINDOW)
    {
        ai_eval_hist[color][n] = v;
        ai_eval_hist_count[color] = n + 1;
        return;
    }
    for (int i = 1; i < AI_STALEMATE_WINDOW; i++)
        ai_eval_hist[color][i - 1] = ai_eval_hist[color][i];
    ai_eval_hist[color][AI_STALEMATE_WINDOW - 1] = v;
}

static int compute_stalemate(int color)
{
    if (color < BLACK || color > WHITE)
        return 0;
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
    if (max_v - min_v > AI_STALEMATE_EPS)
        return 0;
    return ai_stag_count[color] >= AI_DIR_STAG_LIMIT;
}

static void update_ai_state_after_move(int color, int r, int c, int eval_before)
{
    int ai_color = get_ai_color();
    if (color != ai_color)
        return;
    int new_eval = evaluate_board(color);
    int dir = direction_from_last_ai(color, r, c);
    int improve = new_eval - eval_before;
    if (dir >= 0 && dir == ai_last_dir[color] && improve < 6000)
        ai_stag_count[color]++;
    else
        ai_stag_count[color] = 0;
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

int pattern_score(const PatternStat *ps)
{
    int s = 0;
    s += ps->live_four * 1000000;
    s += ps->rush_four * 200000;
    s += ps->live_three * 20000;
    return s;
}

// AI落子
// 先算杀，再minimax，最后随机
int ai_move(int color, int *out_row, int *out_col)
{
    int eval_before = evaluate_board(color);
    if (color == get_ai_color())
        ai_stalemate_mode[color] = compute_stalemate(color);
    // 开局处理
    if (move_count == 0 && color == BLACK)
    {
        int r = SIZE / 2;
        int c = SIZE / 2;
        return apply_move_ai(r, c, color, eval_before, out_row, out_col);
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
                int s = eval_move(r, c, color);
                if (s > best_s)
                {
                    best_s = s;
                    best_r = r;
                    best_c = c;
                }
            }
        }
        if (best_r != -1)
        {
            return apply_move_ai(best_r, best_c, color, eval_before, out_row, out_col);
        }
    }
    int win_now[2];
    if (exists_immediate_five(color, win_now))
    {
        return apply_move_ai(win_now[0], win_now[1], color, eval_before, out_row, out_col);
    }
    int opp = opposite_color(color);
    int opp_wins[2][2];
    int opp_cnt = collect_immediate_fives(opp, opp_wins, 2);
    if (opp_cnt > 0)
    {
        return apply_move_ai(opp_wins[0][0], opp_wins[0][1], color, eval_before, out_row, out_col);
    }

    int best[2];
    if (search_kill(color, AI_KILL_DEPTH, best))
    {
        if (is_legal_move(best[0], best[1], color))
        {
            return apply_move_ai(best[0], best[1], color, eval_before, out_row, out_col);
        }
    }
    int block[2];
    if (pick_block_move(color, block))
    {
        return apply_move_ai(block[0], block[1], color, eval_before, out_row, out_col);
    }
    // search_kill already checked at root, so skip duplicate inside minimax
    root_kill_checked = 1;
    int score = minimax(color, AI_SEARCH_DEPTH, -INF_SCORE, INF_SCORE, best);
    root_kill_checked = 0;
    if (score > -INF_SCORE / 2 && is_legal_move(best[0], best[1], color))
    {
        return apply_move_ai(best[0], best[1], color, eval_before, out_row, out_col);
    }
    int ok = ai_random_move(color, out_row, out_col);
    if (ok)
    {
        int r = (color == BLACK) ? last_row_black : last_row_white;
        int c = (color == BLACK) ? last_col_black : last_col_white;
        update_ai_state_after_move(color, r, c, eval_before);
    }
    return ok;
}

void pve()
{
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

// 候选元素
int get_candidates(int color, int out_list[SIZE * SIZE][2]) // 0 for row, 1 for col
{
    memset(out_list, -1, sizeof(int) * SIZE * SIZE * 2);

    const int radius = 2; // 半径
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

// 检测直接活五
static int collect_immediate_fives(int color, int out[][2], int limit)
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

static int threat_type_at(int r, int c, int color, PatternStat *out_stat)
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
        board[r][c] = EMPTY;
        if (out_stat)
            memset(out_stat, 0, sizeof(PatternStat));
        return 4;
    }

    PatternStat stat;
    memset(&stat, 0, sizeof(PatternStat));
    analyze_point_patterns(r, c, color, &stat);
    board[r][c] = EMPTY;

    if (out_stat)
        *out_stat = stat;
    if (stat.live_four > 0)
        return 3;
    if (stat.rush_four > 0)
        return 2;
    if (stat.live_three > 0)
        return 1;
    return 0;
}

static int exists_immediate_five(int color, int pos[2])
{
    int wins[2][2];
    int cnt = collect_immediate_fives(color, wins, 2);
    if (cnt <= 0)
        return 0;
    if (pos)
    {
        pos[0] = wins[0][0];
        pos[1] = wins[0][1];
    }
    return 1;
}

static int has_urgent_threat(void)
{
    if (collect_immediate_fives(BLACK, NULL, 1) > 0)
        return 1;
    if (collect_immediate_fives(WHITE, NULL, 1) > 0)
        return 1;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            PatternStat stat;
            int t_black = threat_type_at(r, c, BLACK, &stat);
            if (t_black >= 2)
                return 1;
            int t_white = threat_type_at(r, c, WHITE, &stat);
            if (t_white >= 2)
                return 1;
        }
    }
    return 0;
}

// 按威胁程度降序排列
static int move_cmp_desc(const void *a, const void *b)
{
    const Move *ma = (const Move *)a;
    const Move *mb = (const Move *)b;
    return mb->threat - ma->threat;
}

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

// 生成进攻性落子列表，按威胁程度降序排列
int gen_attack_moves(int atk_color, Move moves[], int max_moves)
{
    int cand[SIZE * SIZE][2];
    int cnt = get_candidates(atk_color, cand);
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
            analyze_point_patterns(r, c, atk_color, &stat);
            if (stat.live_four > 0)
                threat = 2;
            else if (stat.rush_four > 0)
                threat = 1;
            else if (stat.live_three > 0)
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

// 添加不重复落子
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

void collect_pattern_blocks(const char *line, int center, const char *pattern,
                            int last_r, int last_c, int dx, int dy, int def_color,
                            Move moves[], int *count, int max_moves)
{
    int n = (int)strlen(line);
    char norm[LINE_LEN + 1];
    for (int i = 0; i < n; i++)
        norm[i] = (line[i] == '3') ? '2' : line[i];
    norm[n] = '\0';

    const char *seg = pattern;
    while (seg && *seg && *count < max_moves)
    {
        const char *next = strchr(seg, '|');
        int seg_len = next ? (int)(next - seg) : (int)strlen(seg);
        for (int s0 = 0; s0 + seg_len <= n && *count < max_moves; s0++)
        {
            if (!(s0 <= center && center < s0 + seg_len))
                continue;
            int ok = 1;
            for (int k = 0; k < seg_len; k++)
            {
                if (norm[s0 + k] != seg[k])
                {
                    ok = 0;
                    break;
                }
            }
            if (!ok)
                continue;
            for (int k = 0; k < seg_len && *count < max_moves; k++)
            {
                if (seg[k] != '0')
                    continue;
                int idx = s0 + k;
                int offset = idx - center;
                int rr = last_r + offset * dy;
                int cc = last_c + offset * dx;
                if (!is_in_board(rr, cc))
                    continue;
                if (board[rr][cc] != EMPTY)
                    continue;
                if (!is_legal_move(rr, cc, def_color))
                    continue;
                add_unique_move(moves, count, rr, cc);
            }
        }
        seg = next ? next + 1 : NULL;
    }
}

// 防守方落子
int gen_defense_moves(int atk_color, int def_color, int last_r, int last_c, Move moves[], int max_moves)
{
    int win_pts[SIZE * SIZE][2];
    int win_cnt = collect_immediate_fives(atk_color, win_pts, 2);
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
        extract_line(last_r, last_c, dirs[dir][0], dirs[dir][1], atk_color, line, &center);
        const char *p = pattern_live_three;
        collect_pattern_blocks(line, center, p, last_r, last_c, dirs[dir][0], dirs[dir][1], def_color, moves, &count, max_moves);
    }

    if (count == 0)
        return -1;

    return count;
}

/*return:
    1 if found winning move
    0 otherwise
    best_move: output parameter, [row, col]
 */
int search_kill(int color, int depth, int *best_move)
{
    int opp_color = opposite_color(color);
    if (depth <= 0)
        return 0;

    int win_pos[2];
    if (exists_immediate_five(color, win_pos))
    {
        if (best_move)
        {
            best_move[0] = win_pos[0];
            best_move[1] = win_pos[1];
        }
        return 1;
    }

    Move atk_moves[SIZE * SIZE];
    int atk_cnt = gen_attack_moves(color, atk_moves, SIZE * SIZE);
    if (atk_cnt == 0 && depth >= 2)
    {
        int cand[SIZE * SIZE][2];
        int cnt = get_candidates(color, cand);
        ScoredPoint scored[SIZE * SIZE];
        int scnt = 0;
        for (int i = 0; i < cnt; i++)
        {
            int r = cand[i][0];
            int c = cand[i][1];
            int s = eval_move(r, c, color);
            if (s <= -INF_SCORE / 2)
                continue;
            scored[scnt].r = r;
            scored[scnt].c = c;
            scored[scnt].score = s;
            scnt++;
        }
        qsort(scored, scnt, sizeof(ScoredPoint), scored_point_cmp_desc);
        const int RELAX_KILL_MOVES = 8;
        int limit = scnt < RELAX_KILL_MOVES ? scnt : RELAX_KILL_MOVES;
        for (int i = 0; i < limit; i++)
        {
            atk_moves[i].r = scored[i].r;
            atk_moves[i].c = scored[i].c;
            atk_moves[i].threat = -1;
        }
        atk_cnt = limit;
    }

    for (int i = 0; i < atk_cnt; i++)
    {
        int r = atk_moves[i].r;
        int c = atk_moves[i].c;
        board[r][c] = color;

        if (exists_immediate_five(opp_color, NULL))
        {
            board[r][c] = EMPTY;
            continue;
        }

        Move def_moves[SIZE * SIZE];
        int def_cnt = gen_defense_moves(color, opp_color, r, c, def_moves, SIZE * SIZE);
        if (def_cnt == 0)
        {
            board[r][c] = EMPTY;
            if (best_move)
            {
                best_move[0] = r;
                best_move[1] = c;
            }
            return 1;
        }
        if (def_cnt < 0)
        {
            board[r][c] = EMPTY;
            continue;
        }
        if (def_cnt > 1)
        {
            int placed_r[SIZE * SIZE];
            int placed_c[SIZE * SIZE];
            int placed = 0;
            for (int j = 0; j < def_cnt; j++)
            {
                int dr = def_moves[j].r;
                int dc = def_moves[j].c;
                if (!is_in_board(dr, dc))
                    continue;
                if (board[dr][dc] != EMPTY)
                    continue;
                if (!is_legal_move(dr, dc, opp_color))
                    continue;
                board[dr][dc] = opp_color;
                placed_r[placed] = dr;
                placed_c[placed] = dc;
                placed++;
            }
            int res = search_kill(color, depth - 1, NULL);
            for (int j = 0; j < placed; j++)
                board[placed_r[j]][placed_c[j]] = EMPTY;
            board[r][c] = EMPTY;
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
            int dr = def_moves[j].r;
            int dc = def_moves[j].c;
            if (!is_legal_move(dr, dc, opp_color))
                continue;
            board[dr][dc] = opp_color;
            int res = search_kill(color, depth - 1, NULL);
            board[dr][dc] = EMPTY;
            if (!res)
            {
                all_fail = 0;
                break;
            }
        }
        board[r][c] = EMPTY;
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

// TODO:
// 这里的复杂度太高了，需要优化
// 限制评分在合理范围内
static int clamp_score(long long v)
{
    if (v > INF_SCORE)
        return INF_SCORE;
    if (v < -INF_SCORE)
        return -INF_SCORE;
    return (int)v;
}

// 更新前两高分数
static void update_top2(int v, int *a, int *b)
{
    if (v > *a)
    {
        *b = *a;
        *a = v;
    }
    else if (v > *b)
    {
        *b = v;
    }
}

// 对于落子在(r,c) color方的估值
// 用于走法排序+局面评估
int eval_move(int r, int c, int color)
{
    if (!is_legal_move(r, c, color))
        return -INF_SCORE / 2;

    int ai_color = get_ai_color();
    int local_own = count_neighbors_radius(r, c, color, 3);
    int local_all = count_neighbors_radius(r, c, BLACK, 3) + count_neighbors_radius(r, c, WHITE, 3);
    int local_bonus = local_own * 1500 + local_all * 200;
    if (local_all <= 1)
        local_bonus -= 4000;
    int dir_penalty = 0;
    if (color == ai_color && ai_stag_count[color] >= AI_DIR_STAG_LIMIT)
    {
        int dir = direction_from_last_ai(color, r, c);
        if (dir >= 0 && dir == ai_last_dir[color])
            dir_penalty = 6000 + ai_stag_count[color] * 1000;
    }
    int diversity = 0;
    if (color == ai_color && ai_stalemate_mode[color])
    {
        diversity = (rand() % 4001) - 2000;
        if (local_all >= 4 && local_own >= 2)
            diversity += 2000;
    }

    board[r][c] = color;
    // 直接成五
    if (five_check(r, c, color))
    {
        board[r][c] = EMPTY;
        return INF_SCORE;
    }

    // 这一点对周围产生的影响
    PatternStat stat;
    memset(&stat, 0, sizeof(PatternStat));
    analyze_point_patterns(r, c, color, &stat);
    // 进攻分
    int attack = pattern_score(&stat);
    board[r][c] = EMPTY;

    // 对手的防守分
    int opp = opposite_color(color);
    int defense = 0;
    if (is_legal_move(r, c, opp))
    {
        board[r][c] = opp;
        if (five_check(r, c, opp))
        {
            defense = INF_SCORE - 1;
        }
        else
        {
            PatternStat stat2;
            memset(&stat2, 0, sizeof(PatternStat));
            analyze_point_patterns(r, c, opp, &stat2);
            defense = pattern_score(&stat2);
        }
        board[r][c] = EMPTY;
    }

    long long total = (long long)attack + ((long long)defense * 4) / 5;
    total += local_bonus;
    total += diversity;
    total -= dir_penalty;
    if (total >= INF_SCORE)
        total = INF_SCORE - 1;
    return (int)total;
}

// 对当前棋盘进行评估
int evaluate_board(int color)
{
    int opp = opposite_color(color);

    // 存在五连
    // 不过我觉得这里没有必要，有五连会直接判赢了
    // 如果放在minimax里，倒是也可以
    // TODO：修改
    // Fast terminal check: only last move can create a new five.
    int last_r = -1, last_c = -1;
    if (last_color == BLACK)
    {
        last_r = last_row_black;
        last_c = last_col_black;
    }
    else if (last_color == WHITE)
    {
        last_r = last_row_white;
        last_c = last_col_white;
    }
    if (last_r >= 0 && last_c >= 0 && five_check(last_r, last_c, last_color))
        return (last_color == color) ? INF_SCORE : -INF_SCORE;

    // 对方立即成五，那么我需要把它堵住
    int my_wins[2][2];
    int my_win_cnt = collect_immediate_fives(color, my_wins, 2);
    if (my_win_cnt > 0)
        return INF_SCORE - 1;

    int opp_wins[2][2];
    int opp_win_cnt = collect_immediate_fives(opp, opp_wins, 2);
    if (opp_win_cnt >= 2)
        return -INF_SCORE / 2;
    if (opp_win_cnt == 1)
    {
        if (!is_legal_move(opp_wins[0][0], opp_wins[0][1], color))
            return -INF_SCORE / 2;
        long long block = eval_move(opp_wins[0][0], opp_wins[0][1], color);
        return clamp_score(block - INF_SCORE / 4);
    }

    int my1 = 0, my2 = 0;
    int op1 = 0, op2 = 0;

    // 己方候选点
    int cand_my[SIZE * SIZE][2];
    int cnt_my = get_candidates(color, cand_my);
    for (int i = 0; i < cnt_my; i++)
    {
        int r = cand_my[i][0];
        int c = cand_my[i][1];
        int s = eval_move(r, c, color);
        update_top2(s, &my1, &my2);
    }

    // 敌方候选点
    int cand_op[SIZE * SIZE][2];
    int cnt_op = get_candidates(opp, cand_op);
    for (int i = 0; i < cnt_op; i++)
    {
        int r = cand_op[i][0];
        int c = cand_op[i][1];
        int s = eval_move(r, c, opp);
        update_top2(s, &op1, &op2);
    }

    long long my = (long long)my1 + my2 / 2;
    long long op = (long long)op1 + op2 / 2;
    return clamp_score(my - op);
}

// Minimax算法主体
typedef struct
{
    int r;
    int c;
    int score;
} ScoredMove;

// Keep only top K moves with insertion ordering to avoid full sort cost.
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

// Minimax
static int minimax_impl(int color, int depth, int alpha, int beta, int root_color, int root_depth, int last_r, int last_c, int pv_r, int pv_c, int allow_ext, int *best_move)
{
    if (last_r >= 0 && last_c >= 0)
    {
        int last_player = opposite_color(color);
        if (five_check(last_r, last_c, last_player))
            return (last_player == root_color) ? (INF_SCORE - depth) : (-INF_SCORE + depth);
    }

    if (depth <= 0)
    {
        if (allow_ext && has_urgent_threat())
            return minimax_impl(color, 1, alpha, beta, root_color, root_depth, last_r, last_c, -1, -1, 0, best_move);
        return evaluate_board(root_color);
    }

    if (depth != root_depth)
    {
        pv_r = -1;
        pv_c = -1;
    }

    // 根节点时尝试算杀
    // Skip duplicate kill-search if already checked in ai_move.
    if (depth == root_depth && color == root_color && !root_kill_checked)
    {
        int kill_move[2];
        if (search_kill(color, AI_KILL_DEPTH, kill_move))
        {
            if (best_move)
            {
                best_move[0] = kill_move[0];
                best_move[1] = kill_move[1];
            }
            return INF_SCORE - depth;
        }
    }

    int cand[SIZE * SIZE][2];
    int cnt = get_candidates(color, cand);
    if (cnt == 0)
        return evaluate_board(root_color);

    // 当前走子方的走法评分+排序（用于 move ordering）
    ScoredMove scored[SIZE * SIZE];
    int scnt = 0;
    for (int i = 0; i < cnt; i++)
    {
        int r = cand[i][0];
        int c = cand[i][1];
        int s = eval_move(r, c, color);
        if (s <= -INF_SCORE / 2)
            continue;
        s += history_score[color][r][c];
        if (pv_r >= 0 && pv_c >= 0 && r == pv_r && c == pv_c)
            s += INF_SCORE / 8;
        scored[scnt].r = r;
        scored[scnt].c = c;
        scored[scnt].score = s;
        scnt++;
    }
    if (scnt == 0)
        return evaluate_board(root_color);



    // 限制分支数目，避免爆炸
    const int MAX_BRANCH = 16;
    ScoredMove top_moves[MAX_BRANCH];
    int limit = select_top_moves(scored, scnt, top_moves, MAX_BRANCH);

    int maximizing = (color == root_color);
    int best = maximizing ? -INF_SCORE : INF_SCORE;

    for (int i = 0; i < limit; i++)
    {
        int r = top_moves[i].r;
        int c = top_moves[i].c;

        int prev_turn = turn;
        int prev_last_row_black = last_row_black;
        int prev_last_col_black = last_col_black;
        int prev_last_row_white = last_row_white;
        int prev_last_col_white = last_col_white;
        int prev_last_color = last_color;

        board[r][c] = color;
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

        int val;
        int opp = opposite_color(color);
        int opp_wins[2][2];
        int opp_win_cnt = collect_immediate_fives(opp, opp_wins, 2);
        if (opp_win_cnt > 0)
        {
            val = (opp == root_color) ? (INF_SCORE - depth) : (-INF_SCORE + depth);
        }
        else if (five_check(r, c, color))
        {
            val = (color == root_color) ? (INF_SCORE - depth) : (-INF_SCORE + depth);
        }
        else
        {
            val = minimax_impl(opp, depth - 1, alpha, beta, root_color, root_depth, r, c, -1, -1, allow_ext, NULL);
        }

        board[r][c] = EMPTY;
        turn = prev_turn;
        last_row_black = prev_last_row_black;
        last_col_black = prev_last_col_black;
        last_row_white = prev_last_row_white;
        last_col_white = prev_last_col_white;
        last_color = prev_last_color;

        if (maximizing)
        {
            if (val > best)
            {
                best = val;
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
            }
            if (best < beta)
                beta = best;
        }

        // If we already have a decisive score, stop exploring this layer.
        if ((maximizing && best >= INF_SCORE - depth) ||
            (!maximizing && best <= -INF_SCORE + depth))
        {
            history_score[color][r][c] += depth * depth;
            break;
        }

        if (alpha >= beta)
        {
            // History heuristic: reward moves that cause cutoffs.
            history_score[color][r][c] += depth * depth;
            break;
        }
    }

    return best;
}

int minimax(int color, int depth, int alpha, int beta, int *best_move)
{
    int last_r = -1, last_c = -1;
    if (last_color == BLACK && last_row_black >= 0)
    {
        last_r = last_row_black;
        last_c = last_col_black;
    }
    else if (last_color == WHITE && last_row_white >= 0)
    {
        last_r = last_row_white;
        last_c = last_col_white;
    }

    int pv_r = -1, pv_c = -1;
    int best_score = evaluate_board(color);
    int best_local[2] = {-1, -1};

    for (int d = 1; d <= depth; d++)
    {
        int iter_best[2] = {-1, -1};
        int score = minimax_impl(color, d, alpha, beta, color, d, last_r, last_c, pv_r, pv_c, 1, iter_best);
        best_score = score;
        if (iter_best[0] >= 0)
        {
            best_local[0] = iter_best[0];
            best_local[1] = iter_best[1];
            pv_r = iter_best[0];
            pv_c = iter_best[1];
        }
        if (best_score >= INF_SCORE - d)
            break;
    }

    if (best_move && best_local[0] >= 0)
    {
        best_move[0] = best_local[0];
        best_move[1] = best_local[1];
    }
    return best_score;
}

// pick a must-block point if opponent has a strong threat (live three or better)
static int pick_block_move(int color, int out_move[2])
{
    int opp = opposite_color(color);

    int wins[2][2];
    int win_cnt = collect_immediate_fives(opp, wins, 2);
    if (win_cnt > 0)
    {
        if (out_move)
        {
            out_move[0] = wins[0][0];
            out_move[1] = wins[0][1];
        }
        return 1;
    }

    int best_r = -1, best_c = -1;
    int best_score = -INF_SCORE;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            PatternStat stat;
            int threat = threat_type_at(r, c, opp, &stat);
            if (threat <= 0)
                continue;

            int four_cnt = stat.live_four + stat.rush_four;
            int score = pattern_score(&stat);
            if (four_cnt >= 2)
                score = INF_SCORE - 2;
            else if (threat == 3)
                score = INF_SCORE / 2;
            else if (threat == 2)
                score += 50000;

            if (score > best_score)
            {
                best_score = score;
                best_r = r;
                best_c = c;
            }
        }
    }

    if (best_r >= 0 && best_score >= 20000)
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
