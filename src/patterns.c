#include <pthread.h>
#include <string.h>

#include "board.h"
#include "patterns.h"

/* 以空点为中心，两侧各四格，每格 2 位。第三种非空编码表示墙。 */
typedef struct
{
    uint8_t index, direction, shift;
} Link;

static int values[65536];
static uint32_t shapes[1 << 16];
static uint16_t walls[GOBANG_CELLS][4];
static Link affected[GOBANG_CELLS][32];
static int link_count[GOBANG_CELLS];
static pthread_once_t once = PTHREAD_ONCE_INIT;

/* 统计包含新子的五格窗口，按空点去重。两端开放的四格段
 * 还可区分活三、跳三和可发展成活三的二。 */
static unsigned classify(unsigned own, unsigned blocked)
{
    unsigned wins = 0, threes = 0, previous = 0, weak = 0;
    for (int start = 0; start < 5; start++)
    {
        unsigned window = 31u << start;
        if (blocked & window)
            continue;
        unsigned gaps = window & ~own;
        if (!gaps)
            return SHAPE_FIVE;
        if (!(gaps & (gaps - 1)))
            wins |= gaps;
        int n = __builtin_popcount(own & window);
        if (n >= 3)
            weak = 3;
        else if (n == 2 && weak == 0)
            weak = 1;
    }
    for (int start = 1; start <= 4; start++)
    {
        unsigned inside = 15u << start;
        unsigned ends = 33u << (start - 1);
        if ((blocked & inside) || ((own | blocked) & ends))
            continue;
        unsigned stones = own & inside;
        int n = __builtin_popcount(stones);
        if (n == 3 && previous != stones)
        {
            previous = stones;
            threes++;
        }
        if (n == 2 && weak < 2)
            weak = 2;
    }
    if (wins || threes)
        return SHAPE_FOUR * __builtin_popcount(wins) + SHAPE_THREE * threes;
    return weak;
}

static void build_patterns(void)
{
    for (unsigned code = 0; code < 65536; code++)
    {
        int weak = code % SHAPE_THREE;
        int threes = code % SHAPE_FOUR / SHAPE_THREE;
        int fours = code % SHAPE_FIVE / SHAPE_FOUR;
        values[code] = weak * (weak + 2) + threes * (85 + 10 * weak)
                     + (fours ? 500 : 0) + (fours >= 2 ? 2500 : 0)
                     + (fours && threes ? 900 : 0);

        unsigned black = 0, white = 0;
        for (int k = 0; k < 8; k++)
        {
            unsigned value = code >> (2 * k);
            unsigned bit = 1u << (k < 4 ? k : k + 1);
            if (value & 1) black |= bit;
            if (value & 2) white |= bit;
        }
        shapes[code] = classify(black | 16u, white)
                     | (classify(white | 16u, black) << 16);
    }

    for (int i = 0; i < GOBANG_CELLS; i++)
        for (int d = 0; d < 4; d++)
            for (int k = 0; k < 8; k++)
            {
                int step = k < 4 ? k - 4 : k - 3;
                int r = i / GOBANG_SIZE + step * DIRECTIONS[d][0];
                int c = i % GOBANG_SIZE + step * DIRECTIONS[d][1];
                if (!board_in_bounds(r, c))
                    walls[i][d] |= 3u << (2 * k);
                else
                {
                    int j = r * GOBANG_SIZE + c;
                    affected[j][link_count[j]++] = (Link){i, d, 2 * k};
                }
            }
}

void patterns_init(Board *board)
{
    pthread_once(&once, build_patterns);
    memcpy(board->windows, walls, sizeof walls);
}

static void update_masks(Board *board, int i, int color, uint16_t old, uint16_t next)
{
    uint64_t bit = 1ULL << (i % 64);
    int w = i / 64;
    if ((old >= SHAPE_FIVE) != (next >= SHAPE_FIVE))
    {
        board->win_mask[color][w] ^= bit;
        board->win_count[color] += next >= SHAPE_FIVE ? 1 : -1;
    }
    if ((old >= SHAPE_FOUR) != (next >= SHAPE_FOUR))
        board->four_mask[color][w] ^= bit;
    if ((old >= 2 * SHAPE_FOUR) != (next >= 2 * SHAPE_FOUR))
        board->fork_mask[color][w] ^= bit;
}

static void update_point(Board *board, int i, uint32_t before, uint32_t after)
{
    board->potential[0] += values[(uint16_t)after] - values[(uint16_t)before];
    board->potential[1] += values[after >> 16] - values[before >> 16];
    if ((before | after) & 0xff00ff00u)
    {
        update_masks(board, i, 0, before, after);
        update_masks(board, i, 1, before >> 16, after >> 16);
    }
}

void patterns_update(Board *board, int index, Cell old, Cell cell)
{
    uint32_t center = board->shapes[index];
    update_point(board, index, old == CELL_EMPTY ? center : 0,
                 cell == CELL_EMPTY ? center : 0);

    /* 已占据点也保留窗口，撤子即可恢复，不必重新扫描。 */
    for (int n = 0; n < link_count[index]; n++)
    {
        Link link = affected[index][n];
        int i = link.index;
        uint16_t *window = &board->windows[i][link.direction];
        unsigned previous = *window;
        *window ^= (old ^ cell) << link.shift;
        uint32_t delta = shapes[*window] - shapes[previous];
        if (!delta)
            continue;
        uint32_t before = board->shapes[i];
        board->shapes[i] += delta;
        if (board->cells[i / GOBANG_SIZE][i % GOBANG_SIZE] == CELL_EMPTY)
            update_point(board, i, before, board->shapes[i]);
    }
}
