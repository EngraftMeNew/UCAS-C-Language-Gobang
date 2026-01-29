#include "head.h"
#include <stdio.h>
#include <string.h>

int input_move(int color)
{
    char buf[64];
    while (1)
    {
        if (!fgets(buf, sizeof(buf), stdin))
            return 0;
        char *p = buf;
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '\0' || *p == '\n')
            continue;
        if (p[0] == 'u' || p[0] == 'U')
        {
            int steps = (human_color == BLACK || human_color == WHITE) ? 2 : 1;
            if (undo_moves(steps) == 0)
                printf("Nothing to undo.\n");
            return 0;
        }
        if (p[0] == 'q' || p[0] == 'Q')
            return -1;

        int row = 0;
        char col_char = 0;
        if (sscanf(p, "%d %c", &row, &col_char) != 2)
        {
            printf("Invalid input. Use: row col (e.g., 8 h).\n");
            continue;
        }
        int r = SIZE - row;
        int c = col_char - 'a';
        if (!is_in_board(r, c))
        {
            printf("Out of range.\n");
            continue;
        }
        if (!place_move(r, c, color))
        {
            printf("Illegal move.\n");
            continue;
        }
        return 1;
    }
}
