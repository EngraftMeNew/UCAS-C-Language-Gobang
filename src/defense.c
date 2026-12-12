#include "ai_internal.h"
#include "threat.h"

/* 对方可在 p 同时制造两个胜点。除反冲外，只能占 p 或占其中一个
 * 胜点。若有多个这样的 p，防点必须同时拦住它们。 */
static int fork_blocks(const Board *board, Cell attacker, uint64_t blocks[4])
{
    const uint64_t *forks = board->fork_mask[color_index(attacker)];
    int found = 0;
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = forks[w]; bits; bits &= bits - 1)
        {
            int p = 64 * w + __builtin_ctzll(bits);
            /* 远处白子也可能改变假活三的合法延伸，使原本合法的
             * 黑棋变成三三。此类威胁不用于收窄防守范围。 */
            if (attacker == CELL_BLACK && active_rules == RULE_RENJU &&
                shape_at(board, p, attacker) % SHAPE_FOUR >= 2 * SHAPE_THREE)
                continue;

            int targets[2];
            if (!fork_targets(board, p, attacker, targets))
                continue;
            uint64_t cover[4] = {0};
            cover[w] = 1ULL << (p % 64);
            for (int j = 0; j < 2; j++)
                cover[targets[j] / 64] |= 1ULL << (targets[j] % 64);
            for (int k = 0; k < 4; k++)
                blocks[k] = found ? blocks[k] & cover[k] : cover[k];
            found = 1;
            if (!(blocks[0] | blocks[1] | blocks[2] | blocks[3]))
                return 1;
        }
    return found;
}

int collect_evasions(const Board *board, Cell side, Move preferred, ScoredMove moves[GOBANG_CELLS])
{
    uint64_t blocks[4] = {0};
    Cell attacker = opposite_color(side);
    if (!fork_blocks(board, attacker, blocks))
        return -1;

    int count = 0;
    for (int w = 0; w < 4; w++)
    {
        uint64_t bits = blocks[w] | board->four_mask[color_index(side)][w];
        for (; bits; bits &= bits - 1)
        {
            int i = 64 * w + __builtin_ctzll(bits);
            int r = i / GOBANG_SIZE, c = i % GOBANG_SIZE;
            if (side == CELL_BLACK && rules_forbidden_type_rule(board, r, c, active_rules))
                continue;

            int score = 2 * point_score(board, r, c, side) + point_score(board, r, c, attacker);
            if (preferred.row == r && preferred.col == c)
                score = AI_INF;
            int j = count++;
            while (j && moves[j - 1].score < score)
            {
                moves[j] = moves[j - 1];
                j--;
            }
            moves[j] = (ScoredMove){{r, c}, score};
        }
    }
    return count;
}

/* 可选的快速防守。双三先按窗口筛选，再检查真实棋形与合法性。 */
static int find_double_three(const Board *board, Cell side, Move *move)
{
    for (int i = 0; i < GOBANG_CELLS; i++)
    {
        int r = i / GOBANG_SIZE, c = i % GOBANG_SIZE;
        if (!board_is_empty(board, r, c) ||
            shape_at(board, i, side) % SHAPE_FOUR < 2 * SHAPE_THREE)
            continue;
        if (threat_analyze(board, r, c, side, active_rules).open_three >= 2)
        {
            *move = (Move){r, c};
            return 1;
        }
    }
    return 0;
}

static int find_threat(Board *board, Cell side, int four, Move *move)
{
    return four ? has_winning_fork(board, side, move) : find_double_three(board, side, move);
}

int try_extended_defense(Board *board, Cell side, Move *defense)
{
    Cell opponent = opposite_color(side);
    for (int four = 1; four >= 0 && !time_is_up(); four--)
    {
        Move threat, ignored;
        if (!find_threat(board, opponent, four, &threat))
            continue;
        if (side == CELL_BLACK &&
            rules_forbidden_type_rule(board, threat.row, threat.col, active_rules))
            continue;

        search_set(board, threat.row, threat.col, side);
        int remaining = find_threat(board, opponent, four, &ignored);
        search_set(board, threat.row, threat.col, CELL_EMPTY);
        if (!remaining)
        {
            *defense = threat;
            return 1;
        }
    }
    return 0;
}
