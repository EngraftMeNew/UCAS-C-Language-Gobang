#ifndef GOBANG_BOOK_H
#define GOBANG_BOOK_H

#include "types.h"

/* 在当前棋盘上匹配开局库；命中时返回下一手。 */
int book_lookup(const Board *board, Cell color, RuleSet rules, Move *move);

#endif /* GOBANG_BOOK_H */
