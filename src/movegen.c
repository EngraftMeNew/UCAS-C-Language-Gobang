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

/* 在双方均无直接胜点时调用。连珠黑棋必须实际试走，
 * 排除四四禁手和只能以长连完成的假活四。 */
int has_winning_fork(Board *board, Cell side, Move *move)
{
    const uint64_t *mask = board->fork_mask[color_index(side)];
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = mask[w]; bits; bits &= bits - 1)
        {
            int i = 64 * w + __builtin_ctzll(bits);
            int r = i / GOBANG_SIZE, c = i % GOBANG_SIZE;
            if (side == CELL_BLACK && active_rules == RULE_RENJU)
            {
                if (rules_forbidden_type_rule(board, r, c, active_rules))
                    continue;
                Move ignored;
                search_set(board, r, c, side);
                int wins = find_winning_points(board, side, &ignored);
                search_set(board, r, c, CELL_EMPTY);
                if (wins < 2)
                    continue;
            }
            *move = (Move){r, c};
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
    for (int row = 0; row < GOBANG_SIZE; row++)
        for (int col = 0; col < GOBANG_SIZE; col++)
        {
            if (!board_is_empty(board, row, col) || !board_has_neighbor(board, row, col))
                continue;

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
