#ifndef CONFIG_H
#define CONFIG_H

#define BOARD_SIZE 15
#define SIZE BOARD_SIZE
#define CHARSIZE 3

#define EMPTY 0
#define BLACK 1
#define WHITE 2

#define MAX_MOVES (SIZE * SIZE)

#define SEARCH_DEPTH 4
#define BASE_WIDTH 12
#define TT_SIZE (1 << 20)

#define VALUE_FIVE 50000
#define VALUE_LIVE_FOUR 4320
#define VALUE_RUSH_FOUR 720
#define VALUE_LIVE_THREE 720
#define VALUE_RUSH_THREE 100
#define VALUE_LIVE_TWO 120
#define VALUE_RUSH_TWO 20

#define INF_SCORE 100000000

#define AI_TIME_LIMIT_MS 15000

#define opposite_color(color) ((color) == BLACK ? WHITE : BLACK)

#endif
