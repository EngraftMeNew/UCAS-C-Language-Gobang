#include <pthread.h>
#include "lines.h"
#include "board.h"

typedef struct
{
    int rows[GOBANG_SIZE], cols[GOBANG_SIZE];
    int length;
} EvalLine;

static EvalLine eval_lines[GOBANG_MAX_LINES];
static int cell_lines[GOBANG_CELLS][4];
static pthread_once_t lines_once = PTHREAD_ONCE_INIT;

/* 每个格子对应横、竖和两条对角线。每条线只从边界起点生成一次。 */
static void build_lines(void)
{
    int id = 0;
    for (int d = 0; d < 4; d++)
    {
        int dr = DIRECTIONS[d][0], dc = DIRECTIONS[d][1];
        for (int row = 0; row < GOBANG_SIZE; row++)
            for (int col = 0; col < GOBANG_SIZE; col++)
            {
                if (board_in_bounds(row - dr, col - dc))
                    continue;
                EvalLine *line = &eval_lines[id];
                for (int r = row, c = col; board_in_bounds(r, c); r += dr, c += dc)
                {
                    cell_lines[r * GOBANG_SIZE + c][d] = id;
                    line->rows[line->length] = r;
                    line->cols[line->length++] = c;
                }
                id++;
            }
    }
}

void lines_init(void)
{
    pthread_once(&lines_once, build_lines);
}

static int line_shape_score(int count, int open_ends)
{
    if (count >= 5)
    {
        return 100000000;
    }
    switch (count)
    {
    case 4:
        return open_ends == 2 ? 1000000 : open_ends == 1 ? 100000 : 0;
    case 3:
        return open_ends == 2 ? 10000 : open_ends == 1 ? 1000 : 0;
    case 2:
        return open_ends == 2 ? 100 : open_ends == 1 ? 10 : 0;
    case 1:
        return open_ends == 2 ? 2 : open_ends == 1 ? 1 : 0;
    default:
        return 0;
    }
}

static BoardLineStat eval_line_stats(const Board *board, int line_id, int color_index)
{
    BoardLineStat result = {0, 0, 0};
    const EvalLine *line = &eval_lines[line_id];
    Cell color = color_index == 0 ? CELL_BLACK : CELL_WHITE;
    int i = 0;

    while (i < line->length)
    {
        int row = line->rows[i];
        int col = line->cols[i];
        if (board->cells[row][col] != color)
        {
            i++;
            continue;
        }

        int count = 0;
        while (i < line->length &&
               board->cells[line->rows[i]][line->cols[i]] == color)
        {
            count++;
            i++;
        }

        int open_ends = 0;
        if (i - count - 1 >= 0)
        {
            int pr = line->rows[i - count - 1];
            int pc = line->cols[i - count - 1];
            if (board->cells[pr][pc] == CELL_EMPTY)
            {
                open_ends++;
            }
        }
        if (i < line->length &&
            board->cells[line->rows[i]][line->cols[i]] == CELL_EMPTY)
        {
            open_ends++;
        }

        result.score += line_shape_score(count, open_ends);
        if (count == 4 && open_ends == 2)
        {
            result.open_fours++;
        }
        else if (count == 3 && open_ends == 2)
        {
            result.open_threes++;
        }
    }

#ifdef GOBANG_ENABLE_LINE_PATTERNS
    Cell opponent = (color == CELL_BLACK) ? CELL_WHITE : CELL_BLACK;
    for (int start = 0; start + 6 <= line->length; start++)
    {
        int own = 0;
        int empty = 0;
        int bad = 0;
        int first = -1;
        int last = -1;
        int contiguous = 1;
        for (int k = 0; k < 6; k++)
        {
            int r = line->rows[start + k];
            int c = line->cols[start + k];
            Cell cell = board->cells[r][c];
            if (cell == color)
            {
                if (first < 0)
                {
                    first = k;
                }
                if (last >= 0 && k != last + 1)
                {
                    contiguous = 0;
                }
                last = k;
                own++;
            }
            else if (cell == opponent)
            {
                bad = 1;
                break;
            }
            else
            {
                empty++;
            }
        }
        if (bad)
        {
            continue;
        }
        if (!contiguous && own == 4 && empty == 2)
        {
            result.score += 300000;
        }
        else if (!contiguous && own == 3 && empty == 3)
        {
            result.score += 25000;
        }
    }
#endif
    return result;
}

static void update_line_stats(Board *board, int line_id)
{
    for (int color = 0; color < 2; color++)
    {
        BoardLineStat old = board->line_stats[color][line_id];
        BoardLineStat fresh = eval_line_stats(board, line_id, color);
        board->line_score[color] += fresh.score - old.score;
        board->line_open_fours[color] += (int)fresh.open_fours - (int)old.open_fours;
        board->line_open_threes[color] += (int)fresh.open_threes - (int)old.open_threes;
        board->line_stats[color][line_id] = fresh;
    }
}

void lines_update(Board *board, int index)
{
    for (int d = 0; d < 4; d++)
        update_line_stats(board, cell_lines[index][d]);
}
