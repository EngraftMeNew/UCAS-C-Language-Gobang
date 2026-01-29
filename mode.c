#include "head.h"
#include <stdio.h>

void pvp(void)
{
    turn = BLACK;
    int game_over = 0;
    while (1)
    {
        printf("Player %d's turn.\n", turn);
        printf("Please input your move (row,col): ");
        int before = move_count;
        int moved = input_move(turn);
        if (moved < 0)
            return;
        if (!moved)
        {
            display_board();
            if (game_over && move_count < before)
                game_over = 0;
            continue;
        }
        if (game_over)
            game_over = 0;
        display_board();
        int last_r = (last_color == BLACK) ? last_row_black : last_row_white;
        int last_c = (last_color == BLACK) ? last_col_black : last_col_white;
        if (!game_over && last_color != EMPTY && five_check(last_r, last_c, last_color))
        {
            for (int i = 0; i < 5; i++)
                printf("Player %d wins!\n", last_color);
            game_over = 1;
        }
        if (!game_over && move_count >= MAX_MOVES)
        {
            for (int i = 0; i < 5; i++)
                printf("Draw.\n");
            game_over = 1;
        }
        if (!game_over)
            turn = opposite_color(turn);
    }
}

void pve(void)
{
    int game_over = 0;
    while (1)
    {
        if (game_over || turn == human_color)
        {
            printf("Please input your move (row,col): ");
            int before = move_count;
            int input_color = game_over ? human_color : turn;
            int moved = input_move(input_color);
            if (moved < 0)
                return;
            if (!moved)
            {
                display_board();
                if (game_over && move_count < before)
                    game_over = 0;
                continue;
            }
            if (game_over)
                game_over = 0;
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
        if (!game_over && last_color != EMPTY && five_check(last_r, last_c, last_color))
        {
            for (int i = 0; i < 5; i++)
            {
                if (last_color == human_color)
                    printf("You win!\n");
                else
                    printf("AI wins.\n");
            }
            game_over = 1;
        }
        if (!game_over && move_count >= MAX_MOVES)
        {
            for (int i = 0; i < 5; i++)
                printf("Draw.\n");
            game_over = 1;
        }
        if (!game_over)
            turn = opposite_color(turn);
    }
}
