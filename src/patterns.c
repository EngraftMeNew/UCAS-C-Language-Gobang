#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "board.h"
#include "patterns.h"
#include "policy.h"

/* 以空点为中心，两侧各四格，每格 2 位。第三种非空编码表示墙。 */
typedef struct
{
    uint8_t index, direction, shift;
} Link;

typedef struct
{
    int attack, defense;
} Value;

/* 低位是黑先分，高位是白先分。全盘单方分数不超过 225 × 1250，
 * 以 2^32 为基数做加减，最后统一处理低位为负时的借位。 */
#define SCORE_UNIT (INT64_C(1) << 32)
static int64_t values[2][65536];
static int priorities[65536];
static uint16_t move_order[GOBANG_CELLS];
static uint64_t neighbors[GOBANG_CELLS][4];
static uint32_t shapes[1 << 16];
static uint16_t completions[2][1 << 16];
static uint16_t walls[GOBANG_CELLS][4];
static Link affected[GOBANG_CELLS][MAX_AFFECTED];
static int link_count[GOBANG_CELLS];
static pthread_once_t once = PTHREAD_ONCE_INIT;

/* 统计包含新子的五格窗口，按空点去重。两端开放的四格段
 * 还可区分活三、跳三和可发展成活三的二。 */
static unsigned classify(unsigned own, unsigned blocked, uint16_t *points)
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
    *points = (uint16_t)wins;
    if (wins || threes)
        return SHAPE_FOUR * __builtin_popcount(wins) + SHAPE_THREE * threes;
    return weak;
}

unsigned line_completions(uint16_t window, Cell color)
{
    return completions[color == CELL_WHITE][window];
}

static int priority(unsigned shape)
{
    int weak = shape % SHAPE_THREE;
    int threes = shape % SHAPE_FOUR / SHAPE_THREE;
    int fours = shape / SHAPE_FOUR;
    int score = weak * weak * 30 + threes * 10000;
    if (fours >= 2)
        score += 2000000;
    else if (fours)
        score += threes ? 600000 : 50000;
    else if (threes >= 2)
        score += 150000;
    return score;
}

/* 两项分别表示此方先走时的进攻价值、对方先走时的防守价值。
 * 权重根据自对弈局面校准。双胜点在搜索里按实际合法性判定。 */
static Value potential(unsigned shape)
{
    static const int quiet[SHAPE_THREE] = {
        0, 1, 5, 22, 48, 94, 145, 175, 210, 250, 295, 340, 390, 435, 480, 525
    };
    int weak = shape % SHAPE_THREE;
    int threes = shape % SHAPE_FOUR / SHAPE_THREE;
    int fours = shape % SHAPE_FIVE / SHAPE_FOUR;
    if (fours >= 2)
        return (Value){0, 0};
    if (fours && threes)
        return (Value){1250, 700};
    if (fours)
        return weak >= 2 ? (Value){520, 370} : (Value){185, 145};
    if (threes >= 2)
        return (Value){680, 180};
    if (threes)
        return weak >= 2 ? (Value){350 + 20 * weak, 135 + 10 * weak} : (Value){105, 64};
    return (Value){quiet[weak], quiet[weak] * 3 / 4};
}

int pattern_priority(unsigned shape)
{
    return priorities[shape];
}

unsigned point_tiebreaker(int index)
{
    return move_order[index];
}

/* 只在生成候选时合并棋子周围两格的范围，试走无需更新邻居计数。 */
void nearby_empty(const Board *board, uint64_t mask[4])
{
    uint64_t all[4];
    for (int w = 0; w < 4; w++)
        all[w] = board->stones[0][w] | board->stones[1][w];
    memset(mask, 0, sizeof all);
    for (int w = 0; w < 4; w++)
        for (uint64_t bits = all[w]; bits; bits &= bits - 1)
        {
            int i = 64 * w + __builtin_ctzll(bits);
            for (int k = 0; k < 4; k++)
                mask[k] |= neighbors[i][k];
        }
    for (int w = 0; w < 4; w++)
        mask[w] &= ~all[w];
}

static void build_patterns(void)
{
    policy_init();
    for (unsigned code = 0; code < 65536; code++)
    {
        priorities[code] = priority(code);
        Value v = potential(code);
        values[0][code] = v.attack - v.defense * SCORE_UNIT;
        values[1][code] = v.attack * SCORE_UNIT - v.defense;

        unsigned black = 0, white = 0;
        for (int k = 0; k < 8; k++)
        {
            unsigned value = code >> (2 * k);
            unsigned bit = 1u << (k < 4 ? k : k + 1);
            if (value & 1) black |= bit;
            if (value & 2) white |= bit;
        }
        shapes[code] = classify(black | 16u, white, &completions[0][code])
                     | (classify(white | 16u, black, &completions[1][code]) << 16);
    }

    for (int i = 0; i < GOBANG_CELLS; i++)
    {
        int distance = abs(i / GOBANG_SIZE - GOBANG_CENTER) + abs(i % GOBANG_SIZE - GOBANG_CENTER);
        move_order[i] = ((GOBANG_SIZE - distance) << 8) | (UINT8_MAX - i);
        for (int dr = -2; dr <= 2; dr++)
            for (int dc = -2; dc <= 2; dc++)
            {
                int r = i / GOBANG_SIZE + dr, c = i % GOBANG_SIZE + dc;
                int j = r * GOBANG_SIZE + c;
                if (board_in_bounds(r, c))
                    neighbors[i][j / 64] |= 1ULL << (j % 64);
            }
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

static inline int64_t point_value(uint32_t shape)
{
    return values[0][(uint16_t)shape] + values[1][shape >> 16];
}

static inline int64_t update_point(Board *board, int i, uint32_t before, uint32_t after)
{
    if ((before ^ after) & 0xff00ff00u)
    {
        update_masks(board, i, 0, before, after);
        update_masks(board, i, 1, before >> 16, after >> 16);
    }
    return point_value(after) - point_value(before);
}

static inline void update(Board *board, int index, Cell old, Cell cell, SearchUndo *undo)
{
    uint32_t center = board->shapes[index];
    int64_t diff = update_point(board, index, old == CELL_EMPTY ? center : 0,
                               cell == CELL_EMPTY ? center : 0);

    /* 已占据点也保留窗口，撤子即可恢复，不必重新扫描。 */
    for (int n = 0; n < link_count[index]; n++)
    {
        Link link = affected[index][n];
        int i = link.index;
        uint16_t *window = &board->windows[i][link.direction];
        unsigned previous = *window;
        if (undo)
        {
            undo->windows[n] = previous;
            undo->shapes[n] = board->shapes[i];
        }
        *window ^= (old ^ cell) << link.shift;
        uint32_t delta = shapes[*window] - shapes[previous];
        if (!delta)
            continue;
        uint32_t before = board->shapes[i];
        board->shapes[i] += delta;
        if (board->cells[i / GOBANG_SIZE][i % GOBANG_SIZE] == CELL_EMPTY)
            diff += update_point(board, i, before, board->shapes[i]);
    }
    int32_t black = (int32_t)diff;
    board->potential[0] += black;
    board->potential[1] += (int)((diff - black) / SCORE_UNIT);
}

void patterns_update(Board *board, int index, Cell old, Cell cell)
{
    update(board, index, old, cell, NULL);
}

void search_play(Board *board, Move move, Cell side, SearchUndo *undo)
{
    int index = move.row * GOBANG_SIZE + move.col;
    memcpy(undo->win_mask, board->win_mask, sizeof undo->win_mask);
    memcpy(undo->win_count, board->win_count, sizeof undo->win_count);
    memcpy(undo->four_mask, board->four_mask, sizeof undo->four_mask);
    memcpy(undo->fork_mask, board->fork_mask, sizeof undo->fork_mask);
    memcpy(undo->potential, board->potential, sizeof undo->potential);
    board->cells[move.row][move.col] = side;
    board->empty_count--;
    board->stones[side == CELL_WHITE][index / 64] |= 1ULL << (index % 64);
    update(board, index, CELL_EMPTY, side, undo);
}

void search_undo(Board *board, Move move, const SearchUndo *undo)
{
    int index = move.row * GOBANG_SIZE + move.col;
    int color = board->cells[move.row][move.col] == CELL_WHITE;
    board->cells[move.row][move.col] = CELL_EMPTY;
    board->empty_count++;
    board->stones[color][index / 64] &= ~(1ULL << (index % 64));
    memcpy(board->win_mask, undo->win_mask, sizeof undo->win_mask);
    memcpy(board->win_count, undo->win_count, sizeof undo->win_count);
    memcpy(board->four_mask, undo->four_mask, sizeof undo->four_mask);
    memcpy(board->fork_mask, undo->fork_mask, sizeof undo->fork_mask);
    memcpy(board->potential, undo->potential, sizeof undo->potential);
    for (int n = 0; n < link_count[index]; n++)
    {
        Link link = affected[index][n];
        board->windows[link.index][link.direction] = undo->windows[n];
        board->shapes[link.index] = undo->shapes[n];
    }
}
