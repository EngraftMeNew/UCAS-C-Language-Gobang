#include <assert.h>
#include "ai_internal.h"
#include "policy_weights.h"
#ifdef GOBANG_CUDA
#include "preview.h"
_Static_assert(sizeof directions / sizeof directions[0] == PREVIEW_PATTERNS, "pattern count");
#endif

/* 单侧从中心向外读四格，遇到异色或边界停止。最高位的 1
 * 保留空格长度，余下各位标明己子。镜像方向共用编号。 */
static unsigned line_pattern(unsigned code, unsigned own)
{
    unsigned ray[2] = {1, 1};
    int span = 0;
    for (int d = 0; d < 2; d++)
        for (int k = 0; k < 4; k++)
        {
            int offset = d ? 4 + k : 3 - k;
            unsigned cell = (code >> (2 * offset)) & 3u;
            if (cell && cell != own)
                break;
            ray[d] = 2 * ray[d] + (cell == own);
            span++;
        }
    unsigned a = ray[0], b = ray[1];
    if (span < 4 || (!(a & (a - 1)) && !(b & (b - 1))))
        return 0;
    unsigned lo = a < b ? a : b, hi = a < b ? b : a;
    return (hi - 1) * hi / 2 + lo;
}

static uint16_t line_index[2][1 << 16];

void policy_init(void)
{
    /* 两侧各有 31 种编码，按无序对编号，另保留 0 表示无有效棋形。
     * 双方的棋形并非任意组合，参数表只存实际可达的 1277 组。 */
    enum { PATTERNS = 1 + 31 * 32 / 2 };
    static uint16_t pair[PATTERNS][PATTERNS];
    for (unsigned code = 0; code < 65536; code++)
    {
        unsigned b = line_pattern(code, CELL_BLACK);
        unsigned w = line_pattern(code, CELL_WHITE);
        line_index[0][code] = b;
        line_index[1][code] = w;
        pair[b][w] = 1;
    }
    unsigned count = 0;
    for (int a = 0; a < PATTERNS; a++)
        for (int b = 0; b < PATTERNS; b++)
            if (pair[a][b])
                pair[a][b] = count++;
    assert(count == sizeof directions / sizeof directions[0]);
    for (unsigned code = 0; code < 65536; code++)
    {
        unsigned b = line_index[0][code], w = line_index[1][code];
        line_index[0][code] = pair[b][w];
        line_index[1][code] = pair[w][b];
    }
}

static int clamp(int x, int lower, int upper)
{
    return x < lower ? lower : x > upper ? upper : x;
}

void policy_prepare(const Board *board, Cell side, MovePolicy *policy)
{
    int c = color_index(side);
    int advantage = clamp(board->potential[c], -1000, 1000);
    int phase = clamp(GOBANG_CELLS - board->empty_count - 30, -20, 30);
    policy->color = c;
    for (int j = 0; j < POLICY_CHANNELS; j++)
        policy->weight[j] = base_weight[c][j]
                          + context_weight[c][j] * advantage / 1000
                          + context_weight[c + 2][j] * phase / 30;
}

int policy_score(const Board *board, int index, const MovePolicy *policy)
{
    const uint16_t *map = line_index[policy->color], *win = board->windows[index];
    const int16_t *a = directions[map[win[0]]], *b = directions[map[win[1]]];
    const int16_t *c = directions[map[win[2]]], *d = directions[map[win[3]]];
    int sum = 0;
    /* 开启 LTO 时让 GCC 保留循环，以便将 16 个通道向量化。 */
#if defined(__GNUC__) && __GNUC__ >= 8
#pragma GCC unroll 1
#endif
    for (int j = 0; j < POLICY_CHANNELS; j++)
    {
        int16_t value = a[j] + b[j] + c[j] + d[j] + bias[policy->color][j];
        int16_t active = value > 0 ? value : 0;
        sum += active * policy->weight[j];
    }
    return sum / 512;
}

#ifdef GOBANG_CUDA
void preview_encode(const Board *board, Cell side, PreviewPosition *out)
{
    int c = color_index(side);
    out->side = c;
    out->stones = GOBANG_CELLS - board->empty_count;
    out->potential = board->potential[c];
    const uint16_t *map = line_index[c];
    for (int i = 0; i < GOBANG_CELLS; i++)
    {
        Cell cell = board->cells[i / GOBANG_SIZE][i % GOBANG_SIZE];
        if (cell == CELL_EMPTY && !board->shapes[i])
        {
            out->cells[i][0] = UINT16_MAX;
            continue;
        }
        for (int d = 0; d < 4; d++)
            out->cells[i][d] = cell == CELL_EMPTY ? map[board->windows[i][d]]
                                                  : PREVIEW_PATTERNS + (cell != side);
    }
}
#endif
