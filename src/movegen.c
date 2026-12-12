#include <stdlib.h>
#include "ai_internal.h"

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

static int center_distance(const Move *move)
{
    return abs(move->row - GOBANG_CENTER) + abs(move->col - GOBANG_CENTER);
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

/* 维护有序的前 limit 手，无需对全部空点排序。同分时
 * 依次按中心距离和扫描顺序决定，置换表提示着始终排第一。 */
int collect_quiet(const Board *board, Cell side, Move preferred,
                  ScoredMove *out, int limit, int deep)
{
    Cell opponent = opposite_color(side);
    int count = 0;
    if (time_is_up())
        return 0;
    uint64_t mask[4];
    nearby_empty(board, mask);
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = mask[w]; bits; bits &= bits - 1)
        {
            int i = 64 * w + __builtin_ctzll(bits);
            int row = i / GOBANG_SIZE, col = i % GOBANG_SIZE;
            Move move = {row, col};
            int hint = row == preferred.row && col == preferred.col;
            int attack = deep ? point_score_deep(board, row, col, side)
                              : point_score(board, row, col, side);
            int defense = deep ? point_score_deep(board, row, col, opponent)
                               : point_score(board, row, col, opponent);
            int score = hint ? AI_INF : 2 * attack + defense;
            if (count == limit && score < out[count - 1].score)
                continue;
            if (side == CELL_BLACK &&
                rules_forbidden_type_rule(board, row, col, active_rules) != FORBIDDEN_NONE)
                continue;

            int pos = count;
            while (pos > 0)
            {
                ScoredMove prev = out[pos - 1];
                if (prev.score > score ||
                    (prev.score == score && center_distance(&prev.move) <= center_distance(&move)))
                    break;
                if (pos < limit)
                    out[pos] = prev;
                pos--;
            }
            if (pos < limit)
            {
                out[pos] = (ScoredMove){move, score};
                if (count < limit)
                    count++;
            }
        }
    return count;
}
