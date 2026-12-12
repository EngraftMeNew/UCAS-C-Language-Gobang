#include "rules.h"
#include "board.h"

int rules_is_win_rule(const Board *board, int row, int col, Cell color, RuleSet rules)
{
    if (!board_in_bounds(row, col) || board_get(board, row, col) != color)
    {
        return 0;
    }

    for (int i = 0; i < 4; i++)
    {
        int total = board_count_through(board, row, col,
                                        DIRECTIONS[i][0], DIRECTIONS[i][1], color);

        int exact = rules == RULE_RENJU && color == CELL_BLACK;
        if (exact ? total == 5 : total >= 5)
            return 1;
    }

    return 0;
}

int rules_is_win(const Board *board, int row, int col, Cell color)
{
    return rules_is_win_rule(board, row, col, color, RULE_RENJU);
}

GameResult rules_play_move(Board *board, Move move, Cell color, RuleSet rules,
                           ForbiddenType *forbidden)
{
    *forbidden = color == CELL_BLACK
        ? rules_forbidden_type_rule(board, move.row, move.col, rules) : FORBIDDEN_NONE;
    board_set(board, move.row, move.col, color);
    if (*forbidden != FORBIDDEN_NONE)
        return GAME_WHITE_WIN;
    if (rules_is_win_rule(board, move.row, move.col, color, rules))
        return color == CELL_BLACK ? GAME_BLACK_WIN : GAME_WHITE_WIN;
    return board_is_full(board) ? GAME_DRAW : GAME_ONGOING;
}

int rules_first_legal(const Board *board, Cell side, RuleSet rules, Move *move)
{
    for (int row = 0; row < GOBANG_SIZE; row++)
    {
        for (int col = 0; col < GOBANG_SIZE; col++)
        {
            if (!board_is_empty(board, row, col))
            {
                continue;
            }
            if (side == CELL_BLACK &&
                rules_forbidden_type_rule(board, row, col, rules) != FORBIDDEN_NONE)
            {
                continue;
            }
            move->row = row;
            move->col = col;
            return 1;
        }
    }
    return 0;
}
