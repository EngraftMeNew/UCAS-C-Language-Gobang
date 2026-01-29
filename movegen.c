#include "movegen.h"
#include <string.h>

int collect_candidates(int out[][2], int max_out, int radius)
{
    if (max_out <= 0)
        return 0;

    int has_stone = 0;
    unsigned char mark[SIZE][SIZE];
    memset(mark, 0, sizeof(mark));

    int count = 0;
    for (int r = 0; r < SIZE; r++)
    {
        for (int c = 0; c < SIZE; c++)
        {
            if (board[r][c] == EMPTY)
                continue;
            has_stone = 1;
            for (int dr = -radius; dr <= radius; dr++)
            {
                for (int dc = -radius; dc <= radius; dc++)
                {
                    int rr = r + dr;
                    int cc = c + dc;
                    if (!is_in_board(rr, cc))
                        continue;
                    if (board[rr][cc] != EMPTY)
                        continue;
                    if (mark[rr][cc])
                        continue;
                    mark[rr][cc] = 1;
                    out[count][0] = rr;
                    out[count][1] = cc;
                    count++;
                    if (count >= max_out)
                        return count;
                }
            }
        }
    }

    if (!has_stone)
    {
        int center = SIZE / 2;
        out[0][0] = center;
        out[0][1] = center;
        return 1;
    }

    return count;
}
