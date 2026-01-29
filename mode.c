#include "head.h"
#include <stdio.h>

void pvp(void)
{
    turn = BLACK;
    while (1)
    {
        printf("Player %d's turn.\n", turn);
        printf("Please input your move (row,col): ");
        int moved = input_move(turn);
        if (moved < 0)
            return;
        if (!moved)
        {
            display_board();
            continue;
        }
        display_board();
        int last_r = (last_color == BLACK) ? last_row_black : last_row_white;
        int last_c = (last_color == BLACK) ? last_col_black : last_col_white;
        if (last_color != EMPTY && five_check(last_r, last_c, last_color))
        {
            printf("Player %d wins!\n", last_color);
            break;
        }
        if (move_count >= MAX_MOVES)
        {
            printf("Draw.\n");
            break;
        }
        turn = opposite_color(turn);
    }
}

void pve(void)
{
    while (1)
    {
        if (turn == human_color)
        {
            printf("Please input your move (row,col): ");
            int moved = input_move(turn);
            if (moved < 0)
                return;
            if (!moved)
            {
                display_board();
                continue;
            }
        }
        else
        {
            int r = -1, c = -1;
            if (!ai_move(turn, &r, &c))
            {
                printf("AI has no legal moves.\n");
                break;
            }
            printf("AI move: %d %c\n", SIZE - r, (char)('a' + c));
        }

        display_board();
        int last_r = (last_color == BLACK) ? last_row_black : last_row_white;
        int last_c = (last_color == BLACK) ? last_col_black : last_col_white;
        if (last_color != EMPTY && five_check(last_r, last_c, last_color))
        {
            if (last_color == human_color)
                printf("You win!\n");
            else
                printf("AI wins.\n");
            break;
        }
        if (move_count >= MAX_MOVES)
        {
            printf("Draw.\n");
            break;
        }
        turn = opposite_color(turn);
    }
}
