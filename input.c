#include "head.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// 提取行列
static int parse_row_col(const char *p, int *out_row, int *out_col)
{
    int row = -1;
    char col = 0;

    const char *s = p;
    while (*s)
    {
        if (isdigit((unsigned char)*s))
        {
            row = (int)strtol(s, (char **)&s, 10);
            break;
        }
        s++;
    }

    s = p;
    while (*s)
    {
        if (isalpha((unsigned char)*s))
        {
            char ch = (char)tolower((unsigned char)*s);
            if (ch >= 'a' && ch <= 'o')
            {
                col = ch;
                break;
            }
        }
        s++;
    }

    if (row < 1 || row > SIZE || col == 0)
        return 0;

    *out_row = SIZE - row;
    *out_col = col - 'a';
    return 1;
}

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

        char word[16] = {0};
        int wi = 0;
        const char *s = p;
        while (*s && isalpha((unsigned char)*s) && wi < (int)sizeof(word) - 1)
        {
            word[wi++] = (char)tolower((unsigned char)*s);
            s++;
        }
        word[wi] = '\0';

        if (strcmp(word, "u") == 0 || strcmp(word, "undo") == 0)
        {
            int steps = (human_color == BLACK || human_color == WHITE) ? 2 : 1;
            if (undo_moves(steps) == 0)
                printf("Nothing to undo.\n");
            return 0;
        }
        if (strcmp(word, "q") == 0 || strcmp(word, "quit") == 0)
            return -1;

        int r = -1;
        int c = -1;
        if (!parse_row_col(p, &r, &c))
        {
            printf("Invalid input. Use: row col (e.g., 8 h).\n");
            continue;
        }
        if (!is_in_board(r, c))
        {
            printf("Out of range.\n");
            continue;
        }
        if (!place_move(r, c, color))
        {
            printf("Illegal move.\n");
            printf("Please re-input your move (row,col):");
            continue;
        }
        return 1;
    }
}
