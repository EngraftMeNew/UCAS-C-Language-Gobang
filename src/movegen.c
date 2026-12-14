#include <stddef.h>
#include "ai_internal.h"
#include "policy.h"

static int move_wins(const Board *board, int row, int col, Cell color)
{
    /* win_mask 已经保证有五连。连珠黑棋仍需排除只有长连的情况。 */
    if (active_rules == RULE_FREESTYLE || color == CELL_WHITE)
        return 1;
    for (int d = 0; d < 4; d++)
        if (board_count_through(board, row, col, DIRECTIONS[d][0], DIRECTIONS[d][1], color) == 5)
            return 1;
    return 0;
}

/* 成五掩码包含长连。黑棋恰五优先，满足此条件的胜点必定合法。 */
int find_winning_points(const Board *board, Cell color, Move *first)
{
    const uint64_t *mask = board_win_mask(board, color);
    int count = 0;
    *first = (Move){-1, -1};
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = mask[w]; bits; bits &= bits - 1)
        {
            int i = 64 * w + __builtin_ctzll(bits);
            Move move = {i / GOBANG_SIZE, i % GOBANG_SIZE};
            if (!move_wins(board, move.row, move.col, color))
                continue;
            if (count++ == 0)
                *first = move;
        }
    return count;
}

void scan_threats(const Board *board, Cell side, ThreatInfo *info)
{
    Cell opponent = opposite_color(side);
    *info = (ThreatInfo){0};
    if (board_win_count(board, side))
    {
        info->own_wins = find_winning_points(board, side, &info->own_win_move);
        if (info->own_wins)
            return;
    }
    if (!board_win_count(board, opponent))
        return;

    Move block;
    info->opp_wins = find_winning_points(board, opponent, &block);
    if (info->opp_wins && (side != CELL_BLACK ||
        !rules_forbidden_type_rule(board, block.row, block.col, active_rules)))
    {
        info->legal_blocks = 1;
        info->block_move = block;
    }
}

static int black_at(const Board *board, int row, int col)
{
    return board_in_bounds(row, col) && board_get(board, row, col) == CELL_BLACK;
}

/* 调用前已排除直接成五。黑棋合法的双胜点必属同一组活四，故两端
 * 相距五格。两端再向外一格可能超出九格窗口，要另查长连。 */
int fork_targets(const Board *board, int index, Cell side, int targets[2])
{
    int exact = side == CELL_BLACK && active_rules == RULE_RENJU;
    unsigned shape = shape_at(board, index, side);
    if (shape >= SHAPE_FIVE)
        return 0;
    int n = 0;
    for (int d = 0; d < 4; d++)
    {
        unsigned wins = line_completions(board->windows[index][d], side);
        if (!wins)
            continue;
        int dr = DIRECTIONS[d][0], dc = DIRECTIONS[d][1];
        if (exact)
        {
            unsigned open = wins & (wins >> 5);
            if (!open)
                continue;
            int r = index / GOBANG_SIZE, c = index % GOBANG_SIZE;
            int start = __builtin_ctz(open) - 4;
            if (black_at(board, r + (start-1)*dr, c + (start-1)*dc) ||
                black_at(board, r + (start+6)*dr, c + (start+6)*dc))
                continue;
            if ((shape >= 3 * SHAPE_FOUR || shape % SHAPE_FOUR >= 2 * SHAPE_THREE) &&
                rules_forbidden_type(board, r, c))
                return 0;
            wins = open | (open << 5);
        }
        for (; wins; wins &= wins - 1)
        {
            int offset = __builtin_ctz(wins) - 4;
            targets[n++] = index + offset * (dr * GOBANG_SIZE + dc);
            if (n == 2)
                return 1;
        }
    }
    return 0;
}

int has_winning_fork(const Board *board, Cell side, Move *move)
{
    const uint64_t *mask = board->fork_mask[color_index(side)];
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = mask[w]; bits; bits &= bits - 1)
        {
            int i = 64 * w + __builtin_ctzll(bits);
            int targets[2];
            if (side == CELL_BLACK && active_rules == RULE_RENJU &&
                !fork_targets(board, i, side, targets))
                continue;
            *move = (Move){i / GOBANG_SIZE, i % GOBANG_SIZE};
            return 1;
        }
    return 0;
}

/* 排序分只用于选择搜索次序。保留主动做三、冲四及拦截复合威胁的加分，
 * 平移后可用无符号键排序，仍低于置换表提示着的 AI_INF。 */
static int renju_priority(const Board *board, int i, Cell side, int score)
{
    unsigned attack = shape_at(board, i, side);
    unsigned defense = shape_at(board, i, opposite_color(side));
    score += 1000000;
    score += attack >= SHAPE_FOUR ? 4300 : attack >= SHAPE_THREE ? 2600 : 0;
    score += defense >= SHAPE_FOUR + SHAPE_THREE ? 3900 : defense >= SHAPE_THREE ? 950 : 0;
    return score;
}

/* 每个键按分数、中心距离、扫描顺序排序。低 8 位保存取反的格号，
 * 只为入选的前 limit 手展开坐标和分数。 */
int collect_quiet(const Board *board, Cell side, Move preferred,
                  ScoredMove *out, int limit, int deep)
{
    if (limit <= 0 || time_is_up())
        return 0;
    Cell opponent = opposite_color(side);
    int hint = board_in_bounds(preferred.row, preferred.col)
             ? preferred.row * GOBANG_SIZE + preferred.col : -1;
    int renju = active_rules == RULE_RENJU;
    int check_black = side == CELL_BLACK && renju;
    const int *prior = NULL;
#ifdef GOBANG_CUDA
    if (ctx.hints)
        prior = preview_policy(board, side);
#endif
    MovePolicy policy = {0};
    if (renju && !prior)
        policy_prepare(board, side, &policy);
    uint64_t mask[4], top[GOBANG_CELLS];
    nearby_empty(board, mask);
    int count = 0;
    uint64_t cutoff = 0;
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = mask[w]; bits; bits &= bits - 1)
        {
            int i = 64 * w + __builtin_ctzll(bits);
            int row = i / GOBANG_SIZE, col = i % GOBANG_SIZE;
            int score;
            if (hint == i)
                score = AI_INF;
            else if (renju)
                score = renju_priority(board, i, side, prior ? prior[i] : policy_score(board, i, &policy));
            else if (deep)
                score = 2 * point_score_deep(board, row, col, side)
                      + point_score_deep(board, row, col, opponent);
            else
                score = 2 * pattern_priority(shape_at(board, i, side))
                      + pattern_priority(shape_at(board, i, opponent));
            uint64_t key = ((uint64_t)score << 16) | point_tiebreaker(i);
            if (key <= cutoff)
                continue;
            if (check_black && shape_at(board, i, CELL_BLACK) >= 2 * SHAPE_THREE &&
                rules_forbidden_type(board, row, col) != FORBIDDEN_NONE)
                continue;

            if (count < limit)
                count++;
            int j = count - 1;
            while (j && top[j - 1] < key)
            {
                top[j] = top[j - 1];
                j--;
            }
            top[j] = key;
            if (count == limit)
                cutoff = top[count - 1];
        }
    for (int j = 0; j < count; j++)
    {
        int i = UINT8_MAX - (uint8_t)top[j];
        out[j] = (ScoredMove){{i / GOBANG_SIZE, i % GOBANG_SIZE}, (int)(top[j] >> 16)};
    }
    return count;
}
