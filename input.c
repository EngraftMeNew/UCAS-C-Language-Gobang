#include "config.h"
#include "head.h"
#include <stdio.h>
#include <string.h>

int input_move(int turn)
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

        int row;
        char col_char;
        if (sscanf(p, "%d %c", &row, &col_char) != 2)
        {
            printf("Invalid input. Try again.\n");
            continue;
        }
        row = 16 - row;
        int col = col_char - 'a' + 1;
        if (!is_legal_move(row - 1, col - 1, turn))
        {
            printf("Illegal move. Try again.\n");
            continue;
        }
        board[row - 1][col - 1] = turn;
        if (turn == BLACK)
        {
            last_row_black = row - 1;
            last_col_black = col - 1;
        }
        else if (turn == WHITE)
        {
            last_row_white = row - 1;
            last_col_white = col - 1;
        }
        last_color = turn;
        record_move(row - 1, col - 1, turn);
        return 1;
    }
}
