#include "ai_internal.h"
#include "threat.h"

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
