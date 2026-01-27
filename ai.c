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
    s += ps->sleep_three * 2000;
    return s;
}

static int ai_move(int color, int *out_row, int *out_col)
{
    int best[2];
    if (search_kill(color, AI_MAX_DEPTH, best))
    {
        if (is_legal_move(best[0], best[1], color))
        {
            if (out_row)
                *out_row = best[0];
            if (out_col)
                *out_col = best[1];
            return apply_move(best[0], best[1], color);
        }
    }
    return ai_random_move(color, out_row, out_col);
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
static int exists_immediate_five(int color, int pos[2])
{
    int cand[SIZE * SIZE][2];
    int cnt = get_candidates(color, cand);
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
            if (pos)
            {
                pos[0] = r;
                pos[1] = c;
            }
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

// 生成进攻性落子列表，按威胁程度降序排列
static int gen_attack_moves(int atk_color, Move moves[], int max_moves)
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

// 防守方落子
static int gen_defense_moves(int atk_color, int def_color, int last_r, int last_c, Move moves[], int max_moves)
{
    int win_pts[SIZE * SIZE][2]; // 至多这么多赢法
    int win_cnt = 0;
    int atk_cand[SIZE * SIZE][2]; // 进攻方候选点
    int cand_cnt = get_candidates(atk_color, atk_cand);
    // 这里处理了活四，冲四的防守
    for (int i = 0; i < cand_cnt; i++)
    {
        int r = atk_cand[i][0];
        int c = atk_cand[i][1];
        if (!is_legal_move(r, c, atk_color))
            continue;
        board[r][c] = atk_color;
        if (five_check(r, c, atk_color))
        {
            win_pts[win_cnt][0] = r;
            win_pts[win_cnt][1] = c;
            win_cnt++;
        }
        board[r][c] = EMPTY;
        if (win_cnt >= 2)
            return 0;
    }

    if (win_cnt == 1)
    {
        moves[0].r = win_pts[0][0];
        moves[0].c = win_pts[0][1];
        moves[0].threat = 0;
        return 1;
    }

    /*当未出现一步成五且围绕 last 的活三匹配为空时，在 last 附近半径 3
    同行/同列/同斜线上筛选合法防守点，若仍无解则返回 -1。*/
    int count = 0;
    for (int dir = 0; dir < 4 && count < max_moves; dir++)
    {
        char line[LINE_LEN + 1];
        int center = 0;
        extract_line(last_r, last_c, dirs[dir][0], dirs[dir][1], atk_color, line, &center);
        const char *p = pattern_live_three;
        const char *seg = p;
        int line_len = (int)strlen(line);
        while (seg && *seg && count < max_moves)
        {
            const char *next = strchr(seg, '|');
            int seg_len = next ? (int)(next - seg) : (int)strlen(seg);
            for (int s = 0; s + seg_len <= line_len; s++)
            {
                // 中心点必须在当前匹配段内
                if (!(s <= center && center < s + seg_len))
                    continue;
                int ok = 1;
                for (int k = 0; k < seg_len; k++)
                {
                    if (line[s + k] != seg[k])
                    {
                        ok = 0;
                        break;
                    }
                }
                if (!ok)
                    continue;
                for (int k = 0; k < seg_len && count < max_moves; k++)
                {
                    if (seg[k] != '0')
                        continue;
                    int idx = s + k;
                    int offset = idx - center;
                    int rr = last_r + offset * dirs[dir][1];
                    int cc = last_c + offset * dirs[dir][0];
                    if (!is_in_board(rr, cc))
                        continue;
                    if (board[rr][cc] != EMPTY)
                        continue;
                    add_unique_move(moves, &count, rr, cc);
                }
            }
            seg = next ? next + 1 : NULL;
        }
    }

    if (count == 0)
    {
        int local_count = 0;
        const int radius = 3;
        for (int dr = -radius; dr <= radius; dr++)
        {
            for (int dc = -radius; dc <= radius; dc++)
            {
                int rr = last_r + dr;
                int cc = last_c + dc;
                if (!is_in_board(rr, cc))
                    continue;
                if (board[rr][cc] != EMPTY)
                    continue;
                if (rr != last_r && cc != last_c && (rr - last_r) != (cc - last_c) && (rr - last_r) != -(cc - last_c))
                    continue; // 只考虑横竖斜方向
                if (!is_legal_move(rr, cc, def_color))
                    continue;
                if (local_count < max_moves)
                    add_unique_move(moves, &local_count, rr, cc);
            }
        }
        if (local_count == 0)
            return -1;
        return local_count;
    }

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
