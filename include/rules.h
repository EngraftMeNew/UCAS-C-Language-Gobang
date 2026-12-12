#ifndef GOBANG_RULES_H
#define GOBANG_RULES_H

#include "types.h"

typedef enum
{
    FORBIDDEN_NONE = 0,
    FORBIDDEN_DOUBLE_THREE,
    FORBIDDEN_DOUBLE_FOUR,
    FORBIDDEN_OVERLINE
} ForbiddenType;

/*
 * 判断经过 (row, col) 的落子是否为胜局：
 * RULE_RENJU：黑棋正好五连，白棋五连及以上；
 * RULE_FREESTYLE：双方五连及以上。
 */
int rules_is_win_rule(const Board *board, int row, int col, Cell color, RuleSet rules);
int rules_is_win(const Board *board, int row, int col, Cell color);

/*
 * 黑棋在空点落子会触发哪种禁手；freestyle 模式永远为无禁手。
 */
ForbiddenType rules_forbidden_type_rule(const Board *board, int row, int col, RuleSet rules);
ForbiddenType rules_forbidden_type(const Board *board, int row, int col);

int rules_first_legal(const Board *board, Cell side, RuleSet rules, Move *move);

/* Apply a checked, in-bounds move to an empty cell; forbidden moves are
 * kept on the board for display. Callers validate external coordinates. */
GameResult rules_play_move(Board *board, Move move, Cell color, RuleSet rules,
                           ForbiddenType *forbidden);

const char *rules_forbidden_name(ForbiddenType type);

#endif /* GOBANG_RULES_H */
