#include <string.h>
#include "ai_internal.h"

#define AI_VCF_MAX_DEPTH 12
#define VCT_PROBE_DEPTH 7
#define AI_VCF_NODE_LIMIT 120000
#define AI_VCF_TIME_MS 1500
static _Thread_local double vcf_deadline_ms = 0.0;
static _Thread_local unsigned long long vcf_nodes = 0;

static int vcf_time_is_up(void)
{
    vcf_nodes++;
    if (vcf_nodes > AI_VCF_NODE_LIMIT)
    {
        return 1;
    }
    return now_ms() >= vcf_deadline_ms;
}

/*
 * VCF：只搜索连续冲四。返回 1 时 best 为当前方应走的强制成四手。
 */
static int vcf_node(Board *board, Cell side, int depth, Move *best)
{
    if (vcf_time_is_up())
        return -1; /* Budget exhausted: the result is unknown. */
    if (depth < 0)
    {
        return 0;
    }

    Cell opponent = opposite_color(side);
    Move first;
    int count = find_winning_points(board, side, &first);
    if (count > 0)
    {
        *best = first;
        return 1;
    }

    count = find_winning_points(board, opponent, &first);
    if (count > 1)
        return 0;
    Move forced_block = count == 1 ? first : (Move){-1,-1};

    /* 先尝试同时产生两个成五点的着法，再检查其他冲四。 */
    int color = color_index(side);
    for (int pass = 0; pass < 2; pass++)
    {
        for (int w = 0; w < 4; w++)
        {
            uint64_t forks = board->fork_mask[color][w];
            uint64_t bits = pass == 0 ? forks : board->four_mask[color][w] & ~forks;
            while (bits)
            {
                int index = 64 * w + __builtin_ctzll(bits);
                bits &= bits - 1;
                int row = index / GOBANG_SIZE, col = index % GOBANG_SIZE;
                if (forced_block.row >= 0 &&
                    (forced_block.row != row || forced_block.col != col))
                    continue;

                if (vcf_time_is_up())
                    return -1;
                if (side == CELL_BLACK &&
                    rules_forbidden_type_rule(board, row, col, active_rules) != FORBIDDEN_NONE)
                    continue;

                Move attack = {row, col};
                SearchUndo attack_undo;
                search_play(board, attack, side, &attack_undo);
                Move block;
                int wins = find_winning_points(board, side, &block);
                int result = wins >= 2;
                if (wins == 1)
                {
                    if (opponent == CELL_BLACK &&
                        rules_forbidden_type_rule(board, block.row, block.col, active_rules))
                        result = 1;
                    else
                    {
                        Move ignored;
                        SearchUndo block_undo;
                        search_play(board, block, opponent, &block_undo);
                        result = vcf_node(board, side, depth - 1, &ignored);
                        search_undo(board, block, &block_undo);
                    }
                }
                search_undo(board, attack, &attack_undo);
                if (result == 1)
                    *best = attack;
                if (result != 0)
                    return result;
            }
        }
    }
    return 0;
}

/* 弱棋形在每个方向最多计 3 分。合计至少 6 分的点可能同时
 * 激活多条线，保留这些间接进攻和防守手，不挤掉原有的高分候选。 */
static int multi_line(unsigned shape)
{
    return shape >= 6 && shape < SHAPE_THREE;
}

static int quiet_roots(const Board *board, Cell side, Move preferred,
                       ScoredMove moves[GOBANG_CELLS], int limit, int *total)
{
    int n = collect_quiet(board, side, preferred, moves, GOBANG_CELLS, AI_ROOT_DEEP);
    *total = n;
    if (n <= limit)
        return n;
    int count = limit;
    for (int i = limit; i < n; i++)
    {
        Move move = moves[i].move;
        int index = move.row * GOBANG_SIZE + move.col;
        if (multi_line(shape_at(board, index, side)) ||
            multi_line(shape_at(board, index, opposite_color(side))))
        {
            /* 保留未入选的点，第一批防点不足时再检查它们。 */
            ScoredMove extra = moves[i];
            moves[i] = moves[count];
            moves[count++] = extra;
        }
    }
    return count;
}

/* Give the main search the legal replies that survive the opponent's VCF.
 * An unfinished proof leaves the move in contention. */
int collect_root_moves(Board *board, Cell side, int soft_ms, ScoredMove moves[GOBANG_CELLS])
{
    Cell opponent = opposite_color(side);
    Move attack = {-1, -1};
    int threatened = 0;
    /* 挡住连续冲四后，仍须排除混入活三的强制杀。 */
    int use_vct = soft_ms >= 500;
    double start = now_ms();
    double deadline = start + soft_ms / 6.0;
    if (deadline > ctx.deadline_ms)
        deadline = ctx.deadline_ms;
    if (AI_USE_DEFENSE && soft_ms > 0)
    {
        vcf_deadline_ms = start + (deadline - start) / 4;
        vcf_nodes = 0;
        threatened = vcf_node(board, opponent, 8, &attack) == 1;
        if (!threatened && use_vct)
            threatened = vct_search(board, opponent, VCT_PROBE_DEPTH, vcf_deadline_ms, &attack) == 1;
    }

    /* Include a direct block even when it ranks below the normal cutoff. */
    Move preferred = threatened ? attack : (Move){-1, -1};
    int count = collect_evasions(board, side, preferred, moves);
    int total = count;
    if (count <= 0)
    {
        /* 很多高分手会被证伪，先多取一批可能的间接防点。 */
        int limit = threatened ? AI_DEFENSE_CANDIDATES : AI_ROOT_CANDIDATES;
        count = quiet_roots(board, side, preferred, moves, limit, &total);
    }
    if (!threatened || count < 2)
        return count;

    ScoredMove replies[GOBANG_CELLS];
    int kept = 0;
    int end = count;
    for (int i = 0; i < end; i++)
    {
        double now = now_ms();
        if (now >= deadline)
        {
            memcpy(replies + kept, moves + i, (end - i) * sizeof(*moves));
            kept += end - i;
            break;
        }
        vcf_deadline_ms = now + (deadline - now) / (end - i);
        vcf_nodes = 0;
        Move move = moves[i].move;
        Move ignored;
        SearchUndo undo;
        search_play(board, move, side, &undo);
        int losing = vcf_node(board, opponent, 8, &ignored);
        /* 已确认对方有杀棋。试走防点后，在这手分到的时间内继续
         * 加深，避免把只能挡住短杀的应手当作安全防守。 */
        if (losing == 0 && use_vct)
            losing = vct_search(board, opponent, AI_VCT_MAX_DEPTH, vcf_deadline_ms, &ignored);
        search_undo(board, move, &undo);
        if (losing != 1)
            replies[kept++] = moves[i];
        /* 不能把初筛幸存的唯一一手当作必走点。在同一防守预算内
         * 补查间接防点。双胜点防守的候选已穷尽，无需扩展。 */
        if (i + 1 == count && kept <= 3)
            end = total;
    }
    if (!kept)
        return count;
    memcpy(moves, replies, kept * sizeof(*moves));
    return kept;
}

int vcf_search(Board *board, Cell side, int budget, Move *move)
{
    int slice = budget < 3000 ? budget / 3 : AI_VCF_TIME_MS;
    vcf_deadline_ms = now_ms() + slice;
    if (vcf_deadline_ms > ctx.deadline_ms)
        vcf_deadline_ms = ctx.deadline_ms;
    vcf_nodes = 0;
    int result = vcf_node(board, side, AI_VCF_MAX_DEPTH, move);
    ctx.nodes += vcf_nodes;
    return result;
}
